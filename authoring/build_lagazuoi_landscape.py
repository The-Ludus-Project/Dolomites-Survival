#!/usr/bin/env python3
"""Bake winter albedo and sparse trail-side dressing onto the Lagazuoi DEM mesh."""
import json
import math
from pathlib import Path
import random
import struct
import zlib

from lagazuoi_region import CORE_RADIUS, SIZE, SPACING, TILE_CELLS, interpolate, load_region, perimeter, rings
from lagazuoi_vegetation import add_vegetation, is_clear

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets/terrain"
HALF_PATCH = CORE_RADIUS
GRID_SPACING = 1
DATUM = 2282
IMAGE_EDGE = SIZE

DETAIL_SWATCH_WIDTH = 8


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


def read_patch(region):
    # Subdivide the same 10 m cells only to grade the trail and place dressing.
    # This path also runs in the standard-library-only placement test.
    def elevation(x, z):
        column, u = divmod(x, SPACING)
        row, v = divmod(z, SPACING)
        offset = ((row + SIZE // 2) * SIZE + column + SIZE // 2) * 4
        nw, ne = struct.unpack_from("<2f", region, offset)
        sw, se = struct.unpack_from("<2f", region, offset + SIZE * 4)
        north = nw + (ne - nw) * (u / SPACING)
        south = sw + (se - sw) * (u / SPACING)
        return north + (south - north) * (v / SPACING) - DATUM

    axis = range(-HALF_PATCH, HALF_PATCH + 1, GRID_SPACING)
    rows = [[elevation(x, z) for x in axis] for z in axis]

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


def regional_mesh(heights, grid):
    import numpy as np
    vertices, indices = patch_mesh(heights)
    side = len(heights)
    inner = [(z + HALF_PATCH) * side + x + HALF_PATCH for x, z in perimeter(HALF_PATCH, 1)]
    for radius, step in rings():
        first = len(vertices)
        x, z = np.array(list(perimeter(radius, step))).T
        altitude = interpolate(grid, x / SPACING + SIZE // 2, z / SPACING + SIZE // 2)
        vertices.extend(zip(x.tolist(), (altitude - DATUM).tolist(), z.tolist()))
        outer = range(first, len(vertices))
        connect_rings(indices, inner, outer)
        inner = outer

    # Grade only the summit tile. Use the full survey for every other tile,
    # with a shared normal field on the borders (including the summit rim).
    dz, dx = np.gradient(grid.astype(np.float64), SPACING)
    normals = np.stack((-dx, np.ones_like(dx), -dz), axis=-1)
    normals /= np.linalg.norm(normals, axis=2, keepdims=True)
    normals = normals.astype("<f4")
    positions = np.asarray(vertices, dtype="<f4")
    triangles = np.asarray(indices, dtype="<u4").reshape(-1, 3)
    summit_normals = np.zeros_like(positions, dtype=np.float64)
    a, b, c = positions[triangles].transpose(1, 0, 2)
    face = np.cross(b - a, c - a)
    assert (face[:, 1] > 0).all()
    for corner in triangles.T:
        np.add.at(summit_normals, corner, face)
    summit_normals /= np.linalg.norm(summit_normals, axis=1, keepdims=True)
    summit_normals[inner] = normals[z // SPACING + SIZE // 2, x // SPACING + SIZE // 2]
    yield "Lagazuoi terrain", positions, summit_normals.astype("<f4"), triangles.ravel()

    assert (SIZE - 1) % TILE_CELLS == 0
    edge = TILE_CELLS + 1
    row, column = np.mgrid[:TILE_CELLS, :TILE_CELLS]
    corner = row * edge + column
    pattern = np.stack((corner, corner + edge, corner + 1, corner + 1,
                        corner + edge, corner + edge + 1), axis=-1).astype("<u4").ravel()
    for j in range(0, SIZE - 1, TILE_CELLS):
        for i in range(0, SIZE - 1, TILE_CELLS):
            if i == j == (SIZE - edge) // 2:
                continue
            region = np.s_[j:j + edge, i:i + edge]
            z, x = (np.mgrid[region] - SIZE // 2) * SPACING
            points = np.stack((x, grid[region] - DATUM, z), axis=-1).astype("<f4").reshape(-1, 3)
            yield f"Lagazuoi tile {j // TILE_CELLS}-{i // TILE_CELLS}", points, normals[region].reshape(-1, 3), pattern


def atlas_coordinate(metres):
    # Map every survey sample, including the summit, to its texel centre.
    return 0.5 + metres / (SPACING * IMAGE_EDGE)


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


def bake_atlas(height):
    """Resolve slope and local relief on the full survey grid."""
    import numpy as np

    def fade(t):
        t = np.clip(t, 0, 1)
        return t * t * (3 - 2 * t)

    def blend(a, b, amount):
        return a + (b - a) * amount[..., None]

    axis = (np.arange(SIZE) - SIZE // 2) * SPACING
    bands = np.array_split(np.arange(SIZE), 16)
    up, nx, nz, recess = surface_features(height, axis)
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
        aspect = nx[rows] * 0.5 + nz[rows] * 0.87
        snow_line = 2410 + np.maximum(0, aspect) * 270 + variation * 105 - 65 * hollow
        snow = fade((altitude - snow_line) / 220) * fade((vertical - 0.60) / 0.31)
        color = blend(exposed, np.array([221, 227, 229]), snow)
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


def write_landscape(copyright_text, terrain, details, atlas, swatches):
    import numpy as np
    buffers = [bytearray()]
    views, accessors, nodes, outputs = [], [], [], []

    def append_view(data):
        # Keep each external glTF buffer below the Git hosting file limit.
        if len(buffers[-1]) + len(data) > 48 * 1024 * 1024:
            buffers.append(bytearray())
        binary = buffers[-1]
        binary.extend(b"\0" * (-len(binary) % 4))
        views.append({"buffer": len(buffers) - 1, "byteOffset": len(binary), "byteLength": len(data)})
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

    def meshes():
        for name, points, normals, indices in terrain:
            uvs = 0.5 + points[:, (0, 2)].astype(np.float64) / (SPACING * IMAGE_EDGE)
            yield name, points, normals, indices, uvs, 0
        yield "Trail-side limestone and alpine tussocks", *details, 1

    for name, positions, normals, indices, uvs, material in meshes():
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
        "bufferViews": views, "accessors": accessors, "buffers": [],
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
    # SceneCook groups primitives by material. Separate bindings keep tiles
    # independently drawable. Bind the summit material to all tiles in the
    # World so SceneCook doesn't allocate and downsample 81 atlas copies.
    ground, detail = document["materials"]
    document["materials"] = [dict(ground, name=mesh["name"]) for mesh in outputs[:-1]] + [detail]
    for material in document["materials"][1:-1]:
        material["pbrMetallicRoughness"] = {"metallicFactor": 0, "roughnessFactor": 0.96}
    for index, mesh in enumerate(outputs):
        mesh["primitives"][0]["material"] = index
    for index, binary in enumerate(buffers):
        name = f"lagazuoi-winter-{index}.bin"
        (ASSETS / name).write_bytes(binary)
        document["buffers"].append({"uri": name, "byteLength": len(binary)})
    (ASSETS / "lagazuoi-winter-environment.gltf").write_text(json.dumps(document, indent=2) + "\n")


def main():
    import numpy as np

    copyright_text = ("Terrain data: Tarquini et al. (2023), INGV TINITALY 1.1, CC BY 4.0, "
                      "doi:10.13127/tinitaly/1.1. Cropped and meshed.")
    region = load_region()
    grid = np.frombuffer(region, dtype="<f4").reshape(SIZE, SIZE)
    heights = read_patch(region)
    terrain = list(regional_mesh(heights, grid))
    details, swatches = place_details(heights)
    placement = landscape_origin()
    vegetation = add_vegetation((tile[1:] for tile in terrain), heights, details, swatches, sample_height, placement)
    (ASSETS / "lagazuoi-vegetation.json").write_text(json.dumps(vegetation, indent=2) + "\n")
    atlas = bake_atlas(grid)
    write_landscape(copyright_text, terrain, details, atlas, swatches)
    print(f"Baked {len(terrain)} tiles with {sum(len(t[3]) for t in terrain) // 3} ground triangles")


if __name__ == "__main__":
    main()
