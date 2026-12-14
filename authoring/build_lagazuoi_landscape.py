#!/usr/bin/env python3
"""Bake winter albedo and sparse trail-side dressing onto the Lagazuoi DEM mesh."""
import json
import math
from pathlib import Path
import random
import struct
import zlib

from lagazuoi_region import (CORE_RADIUS, RADIUS, SIZE, SPACING, SURVEY_RADIUS, interpolate,
                             load_surveys, perimeter, rings, sample_surveys)
from lagazuoi_vegetation import add_vegetation, is_clear

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets/terrain"
HALF_PATCH = CORE_RADIUS
GRID_SPACING = 1
SEAM_BLEND = 60
DATUM = 2282
IMAGE_EDGE = 2048

DETAIL_SWATCH_WIDTH = 8


def read_document(stream):
    size, = struct.unpack_from("<I", stream.read(20), 12)
    return json.loads(stream.read(size))


def read_albedo(path):
    data = path.read_bytes()
    width, height, depth, kind = struct.unpack_from(">IIBB", data, 16)
    assert (depth, kind) == (8, 6), "Export the editor terrain albedo as an RGBA8 PNG"
    chunks = []
    offset = 8
    while offset < len(data):
        length, tag = struct.unpack_from(">I4s", data, offset)
        if tag == b"IDAT":
            chunks.append(data[offset + 8:offset + 8 + length])
        offset += length + 12
    filtered = zlib.decompress(b"".join(chunks))
    stride = width * 4
    rows = []
    previous = bytearray(stride)
    for row_index in range(height):
        offset = row_index * (stride + 1)
        filter_type = filtered[offset]
        row = bytearray(filtered[offset + 1:offset + 1 + stride])
        for index, code in enumerate(row):
            left = row[index - 4] if index >= 4 else 0
            above = previous[index]
            diagonal = previous[index - 4] if index >= 4 else 0
            if filter_type == 4:
                estimate = left + above - diagonal
                predictor = min((left, above, diagonal), key=lambda value: abs(value - estimate))
            else:
                predictor = (0, left, above, (left + above) // 2)[filter_type]
            row[index] = (code + predictor) & 255
        rows.append(row)
        previous = row
    return width, height, rows


def clamp(value, lower=0, upper=1):
    return max(lower, min(value, upper))


def smooth(value):
    fraction = clamp(value)
    return fraction * fraction * (3 - 2 * fraction)


def normalize(vector):
    length = math.sqrt(sum(value * value for value in vector))
    return tuple(value / length for value in vector)


def landscape_origin():
    world = json.loads((ROOT / "authoring/trail.world.json").read_text())
    bindings = json.loads((ROOT / "authoring/trail.runtime.json").read_text())
    scenes = {entry["id"]: entry["scene"] for entry in world["entities"] if "scene" in entry}
    terrain = scenes[bindings["playable_terrain"]]
    dressing = scenes[bindings["landscape_details"]]
    origin = terrain["position"]
    if (dressing["parent"] != bindings["playable_terrain"] or dressing["position"] != [0, 0, 0] or
            any(layer["scale"] != [1, 1, 1] or layer["rotation"] != [0, 0, 0] for layer in (terrain, dressing))):
        raise ValueError("Parent the dressing to the terrain at local zero and reset rotations and scales")
    east, up, south = origin
    if not float(east).is_integer() or not float(south).is_integer() or max(abs(east), abs(south)) > HALF_PATCH - 70:
        raise ValueError("Keep the full trail on the summit and align the X and Z offsets to whole metres")
    return int(east), up, int(south)


def read_patch():
    # Row-major MASE elevations, starting at the north-west sample centre.
    edge = 2 * HALF_PATCH // GRID_SPACING + 1
    data = zlib.decompress((ASSETS / "lagazuoi-1m.f32le.zlib").read_bytes())
    if len(data) != edge * edge * 4:
        raise ValueError(f"Restore the {edge} by {edge} Lagazuoi elevation raster")
    rows = [[value - DATUM for value in row] for row in struct.iter_unpack(f"<{edge}f", data)]
    if not all(0 <= height <= 485 for row in rows for height in row):
        raise ValueError("Restore valid Lagazuoi survey heights without missing samples")

    # Cut and fill only the two deck footprints, with one cell of clearance
    # for interpolation and an eased shoulder back to unmodified rock.
    east, up, south = landscape_origin()
    decks = [(-7, 11, -14, 4), (-4, 4, 3, 10), (-7, 7, -21, -13), (-14, 14, -56, -21)]
    clearance = GRID_SPACING
    shoulder = 8
    reach = clearance + shoulder
    west, east_edge, north, south_edge = zip(*decks)
    for z in range(min(north) - reach, max(south_edge) + reach + 1):
        for x in range(min(west) - reach, max(east_edge) + reach + 1):
            distance = min(math.hypot(max(left - x, x - right, 0), max(front - z, z - back, 0))
                           for left, right, front, back in decks)
            if distance >= reach:
                continue
            row = rows[HALF_PATCH + z - south]
            column = HALF_PATCH + x - east
            deck = 0.6 * clamp((-z - 2) / 12)
            grade = deck - 0.18 - up
            row[column] = grade + (row[column] - grade) * smooth((distance - clearance) / shoulder)
    return rows


def patch_mesh(heights):
    vertices, indices = [], []
    edge = len(heights)
    for row, values in enumerate(heights):
        for column, height in enumerate(values):
            x = column * GRID_SPACING - HALF_PATCH
            z = row * GRID_SPACING - HALF_PATCH
            vertices.append((x, height, z))
            if row + 1 < edge and column + 1 < edge:
                corner = row * edge + column
                indices.extend((corner, corner + edge, corner + 1, corner + 1, corner + edge, corner + edge + 1))
    return vertices, indices


def connect_rings(indices, inner, outer):
    # Walk both perimeters in order. Advancing whichever edge midpoint is
    # next keeps the connecting triangles short even when spacing changes.
    i = j = 0
    a, b = len(inner), len(outer)
    while i < a or j < b:
        if (2 * i + 1) * b < (2 * j + 1) * a:
            indices.extend((inner[i % a], inner[(i + 1) % a], outer[j % b]))
            i += 1
        else:
            indices.extend((inner[i % a], outer[(j + 1) % b], outer[j % b]))
            j += 1


def regional_mesh(heights, surveys):
    import numpy as np
    from lagazuoi_relief import build_relief

    vertices, indices = patch_mesh(heights)
    side = len(heights)
    inner = [(z + HALF_PATCH) * side + x + HALF_PATCH for x, z in perimeter(HALF_PATCH, 1)]
    for radius, step in rings():
        first = len(vertices)
        x, z = np.array(list(perimeter(radius, step))).T
        altitude = sample_surveys(surveys, x, z)
        vertices.extend(zip(x.tolist(), (altitude - DATUM).tolist(), z.tolist()))
        outer = range(first, len(vertices))
        connect_rings(indices, inner, outer)
        inner = outer

    # Reuse every vertex on the final 10 m ring. The outer surface samples
    # the same grid directly, refining preferentially in high relief.
    grid = surveys[0]
    faces = build_relief(grid, tolerance=3.5)
    lookup = np.full(grid.size, -1, dtype=np.int32)
    rim = (z // SPACING + SIZE // 2) * SIZE + x // SPACING + SIZE // 2
    lookup[rim] = inner
    used = np.unique(faces)
    fresh = used[lookup[used] < 0]
    lookup[fresh] = np.arange(len(vertices), len(vertices) + len(fresh))
    x = (fresh % SIZE - SIZE // 2) * SPACING
    z = (fresh // SIZE - SIZE // 2) * SPACING
    vertices.extend(zip(x.tolist(), (grid.ravel()[fresh] - DATUM).tolist(), z.tolist()))
    indices.extend(lookup[faces].ravel().tolist())

    # One normal per shared vertex, including the former summit boundary.
    positions = np.asarray(vertices, dtype="<f4")
    normals = np.zeros_like(positions, dtype=np.float64)
    triangles = np.asarray(indices, dtype="<u4").reshape(-1, 3)
    for batch in np.array_split(triangles, 32):
        a, b, c = positions[batch].transpose(1, 0, 2)
        face = np.cross(b - a, c - a)
        assert (face[:, 1] > 0).all()
        for corner in batch.T:
            np.add.at(normals, corner, face)
    normals /= np.linalg.norm(normals, axis=1)[:, None]
    return vertices, list(struct.iter_unpack("<3f", normals.astype("<f4").tobytes())), indices


# Smoothly concentrate texels near the ridge while reserving at least
# one texel per 14 m for the skyline. There is no hard density change.
FOCUS_METRES = 240
FOCUS_PIXELS = 222
OUTER_DENSITY = (IMAGE_EDGE / 2 - FOCUS_PIXELS * math.atan(RADIUS / FOCUS_METRES)) / RADIUS


def atlas_coordinate(metres):
    pixel = OUTER_DENSITY * metres + FOCUS_PIXELS * math.atan(metres / FOCUS_METRES)
    return 0.5 + pixel / IMAGE_EDGE


def surface_features(height, axis):
    import numpy as np
    edge = len(axis)
    dz, dx = np.gradient(height, axis, axis)
    up = 1 / np.sqrt(1 + dx * dx + dz * dz)
    nx, nz = -dx * up, -dz * up

    # Estimate concavity across narrow gullies and broad folds. Scale by
    # the actual sample spacing so the same slope has consistent contrast.
    recess = np.zeros_like(height)
    for reach in (2, 6):
        before = np.maximum(np.arange(edge) - reach, 0)
        after = np.minimum(np.arange(edge) + reach, edge - 1)
        span = axis[after] - axis[before]
        t = (axis - axis[before]) / span
        across = height[:, before] * (1-t) + height[:, after] * t
        along = height[before] * (1-t[:, None]) + height[after] * t[:, None]
        recess += ((across - height) / span + (along - height) / span[:, None]) * up

    return up, nx, nz, recess


def bake_atlas(surveys, patch_image):
    """Resolve slope and local relief from measured heights, before mesh simplification."""
    import numpy as np

    def fade(t):
        t = np.clip(t, 0, 1)
        return t * t * (3 - 2 * t)

    def blend(a, b, amount):
        return a + (b - a) * amount[..., None]

    # Invert the smooth UV mapping for each texel centre.
    metres = np.arange(-RADIUS, RADIUS + 1)
    axis = np.interp((np.arange(IMAGE_EDGE) + 0.5) / IMAGE_EDGE,
                     [atlas_coordinate(d) for d in metres], metres)
    bands = np.array_split(np.arange(IMAGE_EDGE), 16)
    height = np.empty((IMAGE_EDGE, IMAGE_EDGE))
    for rows in bands:
        x, z = np.meshgrid(axis, axis[rows])
        height[rows] = sample_surveys(surveys, x, z)
    features = surface_features(height, axis)
    # A derivative of an oversampled linear ramp would reveal each 10 m grid line.
    # Compute the outer slopes and curvature on the original grid instead.
    regional = surface_features(surveys[0], np.arange(SIZE) * SPACING)
    for rows in bands:
        x, z = np.meshgrid(axis, axis[rows])
        weight = interpolate(surveys[2], x + SURVEY_RADIUS, z + SURVEY_RADIUS)
        weight[np.maximum(abs(x), abs(z)) > SURVEY_RADIUS] = 0
        for detail, original in zip(features, regional):
            base = interpolate(original, x / SPACING + SIZE // 2, z / SPACING + SIZE // 2)
            detail[rows] = base + weight * (detail[rows] - base)
    up, nx, nz, recess = features

    width, depth, pixels = patch_image
    patch = np.frombuffer(b"".join(pixels), dtype=np.uint8).reshape(depth, width, 4)
    output = np.empty((IMAGE_EDGE, IMAGE_EDGE, 4), dtype=np.uint8)
    output[:, :, 3] = 255
    # Authored mineral variation. Break up the streaks of a top-down
    # projection on cliffs without displacing any measured elevation.
    grain = np.random.default_rng(2717).standard_normal((512, 512))
    def limestone(u, v):
        return interpolate(grain, u % 511, v % 511)

    for rows in bands:
        x, z = np.meshgrid(axis, axis[rows])
        altitude, vertical = height[rows], up[rows]
        hollow = np.tanh(2.5 * recess[rows])
        variation = np.sin(x * 0.009 + z * 0.004) * np.cos(z * 0.018 - x * 0.003)
        stone = 1 - fade((vertical - 0.47) / 0.32)
        trees = fade((2150 - altitude) / 400) * fade((vertical - 0.57) / 0.31)
        rock = blend(np.array([121, 109, 92]), np.array([157, 147, 126]), 0.5 + variation * 0.32)
        exposed = blend(np.array([111, 105, 76]), rock, stone)
        exposed = blend(exposed, np.array([49, 68, 52]), trees * (0.66 + variation * 0.25))
        # The same winter palette applies on both sides of the LiDAR extent.
        aspect = nx[rows] * 0.5 + nz[rows] * 0.87
        snow_line = 2410 + np.maximum(0, aspect) * 270 + variation * 105 - 65 * hollow
        snow = fade((altitude - snow_line) / 220) * fade((vertical - 0.60) / 0.31)
        color = blend(exposed, np.array([221, 227, 229]), snow)
        transition = fade((np.maximum(abs(x), abs(z)) - HALF_PATCH) / SEAM_BLEND)
        near = transition < 1
        if near.any():
            u = (x[near] / (2 * HALF_PATCH) + 0.5) * width - 0.5
            v = (z[near] / (2 * HALF_PATCH) + 0.5) * depth - 0.5
            original = np.column_stack([interpolate(patch[:, :, i], u, v) for i in range(3)])
            color[near] = blend(original, color[near], transition[near])
        # Darken recessed gullies and leave directional lighting to the runtime.
        bedding = altitude + 0.17 * x - 0.09 * z + 6 * variation
        veins = limestone((x + 0.6 * z) / 35, bedding / 12)
        flecks = limestone((z - 0.7 * x) / 12, (bedding + 0.5 * x) / 7)
        tint = (0.055 * veins + 0.075 * flecks) * (0.32 + stone) * (1 - snow)
        light = np.clip(0.95 - 0.37 * hollow - 0.10 * (1 - vertical) + tint, 0.50, 1.17)
        output[rows, :, :3] = np.clip(np.rint(color * light[..., None]), 0, 255)
    return encode_png(output.tobytes(), IMAGE_EDGE, IMAGE_EDGE)


def encode_png(pixels, width, height):
    def chunk(name, body):
        return struct.pack(">I", len(body)) + name + body + struct.pack(">I", zlib.crc32(name + body))

    rows = []
    stride = width * 4
    for offset in range(0, len(pixels), stride):
        row = pixels[offset:offset + stride]
        predicted = bytes((value - (row[index - 4] if index >= 4 else 0)) & 255
                          for index, value in enumerate(row))
        rows.append(b"\x01" + predicted)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b""))


def sample_height(heights, x, z):
    column = (x + HALF_PATCH) / GRID_SPACING
    row = (z + HALF_PATCH) / GRID_SPACING
    i, j = int(column), int(row)
    u, v = column - i, row - j
    nw, ne = heights[j][i:i + 2]
    sw, se = heights[j + 1][i:i + 2]
    return nw + (ne - nw) * u + (sw - nw) * v if u + v <= 1 else se + (sw - se) * (1 - u) + (ne - se) * (1 - v)


def place_details(heights):
    vertices, normals, indices, uvs = [], [], [], []
    rng = random.Random(29812)
    swatches = [(122, 111, 96), (97, 88, 77), (147, 134, 115), (92, 88, 56), (128, 110, 69)]

    def triangle(points, swatch):
        first = len(vertices)
        a, b, c = points
        edge = [b[i] - a[i] for i in range(3)]
        diagonal = [c[i] - a[i] for i in range(3)]
        normal = normalize(tuple(edge[(i + 1) % 3] * diagonal[(i + 2) % 3] -
                                 edge[(i + 2) % 3] * diagonal[(i + 1) % 3] for i in range(3)))
        vertices.extend(points)
        normals.extend([normal] * 3)
        indices.extend(range(first, first + 3))
        uvs.extend([((swatch + 0.5) / len(swatches), 0.5)] * 3)

    east, _, south = landscape_origin()
    for side in (-1, 1):
        for group in range(18):
            x = side * rng.uniform(13, 28) - east
            z = rng.uniform(-36, 12) - south
            if not is_clear(x + east, z + south, 2):
                continue
            height = sample_height(heights, x, z)
            radius = rng.uniform(0.36, 1.66)
            corners = []
            for corner in range(6):
                angle = corner * math.tau / 6
                dx = math.cos(angle) * radius * rng.uniform(0.65, 1.0)
                dz = math.sin(angle) * radius * rng.uniform(0.62, 1.0)
                corners.append((x + dx, sample_height(heights, x + dx, z + dz) - 0.16, z + dz))
            peak = (x + 0.22 * radius, height + radius * rng.uniform(0.48, 0.95), z - 0.13 * radius)
            for corner in range(6):
                triangle((corners[(corner + 1) % 6], corners[corner], peak), corner % 3)
            for _ in range(5):
                base_x, base_z = x + rng.uniform(-2, 2), z + rng.uniform(-2, 2)
                if not is_clear(base_x + east, base_z + south, 1):
                    continue
                base_y = sample_height(heights, base_x, base_z) - 0.025
                for blade in range(5):
                    angle = rng.random() * math.tau
                    dx, dz = math.cos(angle), math.sin(angle)
                    width = rng.uniform(0.035, 0.07)
                    tip = (base_x + dx * 0.19, base_y + rng.uniform(0.17, 0.36), base_z + dz * 0.19)
                    triangle(((base_x - dz * width, base_y, base_z + dx * width),
                              (base_x + dz * width, base_y, base_z - dx * width), tip), 3 + blade % 2)
    return (vertices, normals, indices, uvs), swatches


def write_glb(copyright_text, terrain, details, atlas, swatches):
    import numpy as np
    binary = bytearray()
    views, accessors, nodes, outputs = [], [], [], []

    def append_view(data):
        binary.extend(b"\0" * (-len(binary) % 4))
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)})
        binary.extend(data)
        return len(views) - 1

    def append_accessor(values, kind, code, with_bounds=False):
        array = np.asarray(values, dtype="<f4" if code == 5126 else "<u4")
        value = {"bufferView": append_view(array.tobytes()), "componentType": code,
                 "count": len(values), "type": kind}
        if with_bounds:
            value.update(min=array.min(axis=0).tolist(), max=array.max(axis=0).tolist())
        accessors.append(value)
        return len(accessors) - 1

    ground_uvs = [(atlas_coordinate(x), atlas_coordinate(z)) for x, _, z in terrain[0]]
    for name, positions, normals, indices, uvs, material in [
            ("Lagazuoi terrain", *terrain, ground_uvs, 0),
            ("Trail-side limestone and alpine tussocks", *details, 1)]:
        attributes = {"POSITION": append_accessor(positions, "VEC3", 5126, True),
                      "NORMAL": append_accessor(normals, "VEC3", 5126),
                      "TEXCOORD_0": append_accessor(uvs, "VEC2", 5126)}
        primitive = {"attributes": attributes, "material": material,
                     "indices": append_accessor(indices, "SCALAR", 5125)}
        nodes.append({"name": name, "mesh": len(outputs)})
        outputs.append({"name": name, "primitives": [primitive]})
    palette_row = b"".join(bytes((*color, 255)) * DETAIL_SWATCH_WIDTH for color in swatches)
    palette = encode_png(palette_row * DETAIL_SWATCH_WIDTH, len(swatches) * DETAIL_SWATCH_WIDTH, DETAIL_SWATCH_WIDTH)
    images = [append_view(png) for png in (atlas, palette)]
    document = {
        "asset": {"version": "2.0", "copyright": copyright_text},
        "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes, "meshes": outputs,
        "bufferViews": views, "accessors": accessors, "buffers": [{"byteLength": len(binary)}],
        "images": [{"bufferView": image, "mimeType": "image/png"} for image in images],
        "textures": [{"source": index, "sampler": 0} for index in range(len(images))],
        "samplers": [{"wrapS": 33071, "wrapT": 33071}],
        "materials": [
            {"name": name, "doubleSided": double_sided, "pbrMetallicRoughness": {
                "baseColorTexture": {"index": index}, "metallicFactor": 0, "roughnessFactor": roughness}}
            for index, name, double_sided, roughness in [
                (0, "Lagazuoi winter surface", False, 0.96), (1, "Limestone and alpine grasses", True, 0.87),
]],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    binary.extend(b"\0" * (-len(binary) % 4))
    header = struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary))
    return header + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(binary), b"BIN\0") + binary


def main():
    with (ASSETS / "lagazuoi-surroundings-18km.glb").open("rb") as reference:
        copyright_text = read_document(reference)["asset"]["copyright"]
    heights = read_patch()
    surveys = load_surveys()
    centre = slice(SURVEY_RADIUS - HALF_PATCH, SURVEY_RADIUS + HALF_PATCH + 1)
    surveys[1][centre, centre] = heights
    surveys[1][centre, centre] += DATUM
    terrain = regional_mesh(heights, surveys)
    image = read_albedo(ASSETS / "lagazuoi-patch-albedo.png")
    details, swatches = place_details(heights)
    placement = landscape_origin()
    copyright_text += " Summit adapted from MASE DTM 1x1 Area Dolomitica, CC BY 4.0. See assets/terrain/LICENSE.txt."
    vegetation = add_vegetation([terrain], heights, details, swatches, sample_height, placement)
    (ASSETS / "lagazuoi-vegetation.json").write_text(json.dumps(vegetation, indent=2) + "\n")
    atlas = bake_atlas(surveys, image)
    result = write_glb(copyright_text, terrain, details, atlas, swatches)
    (ASSETS / "lagazuoi-winter-environment.glb").write_bytes(result)
    print(f"Baked {IMAGE_EDGE}×{IMAGE_EDGE} winter albedo, {len(terrain[0])} shared ground vertices, and added {len(details[2]) // 3} detail triangles")


if __name__ == "__main__":
    main()
