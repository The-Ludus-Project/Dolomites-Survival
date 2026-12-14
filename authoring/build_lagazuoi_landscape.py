#!/usr/bin/env python3
"""Bake winter albedo and sparse trail-side dressing onto the Lagazuoi DEM mesh."""
import json
import math
from pathlib import Path
import random
import struct
import zlib

from lagazuoi_vegetation import add_vegetation, is_clear

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "assets/terrain"
RADIUS = 9000
HALF_PATCH = 300
GRID_SPACING = 1
SEAM_BLEND = 60
DATUM = 2282
IMAGE_EDGE = 2048
METRES_PER_TEXEL = 2 * RADIUS / IMAGE_EDGE
DETAIL_SWATCH_WIDTH = 8


def read_glb(path):
    data = path.read_bytes()
    size, = struct.unpack_from("<I", data, 12)
    document = json.loads(data[20:20 + size])
    binary = memoryview(data)[28 + size:]

    def read_accessor(index, layout):
        accessor = document["accessors"][index]
        view = document["bufferViews"][accessor["bufferView"]]
        offset = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        end = offset + accessor["count"] * struct.calcsize(layout)
        return list(struct.iter_unpack(layout, binary[offset:end]))

    primitives = [mesh["primitives"][0] for mesh in document["meshes"]]
    return document["asset"]["copyright"], [
        [read_accessor(primitive["attributes"]["POSITION"], "<3f"),
         read_accessor(primitive["attributes"]["NORMAL"], "<3f"),
         [index for index, in read_accessor(primitive["indices"], "<I")]]
        for primitive in primitives
    ]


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


def mix(first, second, fraction):
    return tuple(a + (b - a) * fraction for a, b in zip(first, second))


def normalize(vector):
    length = math.sqrt(sum(value * value for value in vector))
    return tuple(value / length for value in vector)


def landscape_origin():
    world = json.loads((ROOT / "authoring/trail.world.json").read_text())
    bindings = json.loads((ROOT / "authoring/trail.runtime.json").read_text())
    scenes = {entry["id"]: entry["scene"] for entry in world["entities"] if "scene" in entry}
    layers = [scenes[bindings[key]] for key in ("playable_terrain", "surroundings", "landscape_details")]
    origin = layers[0]["position"]
    if any(layer["position"] != origin or layer["scale"] != [1, 1, 1] or
           layer["rotation"] != [0, 0, 0] for layer in layers):
        raise ValueError("Align the three Lagazuoi meshes at unit scale and zero rotation before baking")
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
    vertices, normals, indices = [], [], []
    edge = len(heights)
    for row, values in enumerate(heights):
        for column, height in enumerate(values):
            x = column * GRID_SPACING - HALF_PATCH
            z = row * GRID_SPACING - HALF_PATCH
            vertices.append((x, height, z))
            left, right = max(column - 1, 0), min(column + 1, edge - 1)
            north, south = max(row - 1, 0), min(row + 1, edge - 1)
            dx = (values[right] - values[left]) / ((right - left) * GRID_SPACING)
            dz = (heights[south][column] - heights[north][column]) / ((south - north) * GRID_SPACING)
            normals.append(normalize((-dx, 1, -dz)))
            if row + 1 < edge and column + 1 < edge:
                corner = row * edge + column
                indices.extend((corner, corner + edge, corner + 1, corner + 1, corner + edge, corner + edge + 1))
    return vertices, normals, indices


def stitch_perimeter(meshes, patch):
    # Replace each coarse inner edge with a fan sharing every survey sample.
    # Preserve winding and the opposite vertex so there are no T-junctions.
    positions, normals, _ = patch
    edge = 2 * HALF_PATCH + 1
    matched = set()
    for vertices, outer_normals, indices in meshes:
        boundary = {}
        for index, (x, _, z) in enumerate(vertices):
            if max(abs(x), abs(z)) == HALF_PATCH:
                sample = int(z + HALF_PATCH) * edge + int(x + HALF_PATCH)
                vertices[index] = positions[sample]
                outer_normals[index] = normals[sample]
                boundary[index] = sample
                matched.add(sample)
        if not boundary:
            continue
        triangles = []
        for offset in range(0, len(indices), 3):
            triangle = indices[offset:offset + 3]
            for corner in range(3):
                first, last, opposite = triangle[corner:] + triangle[:corner]
                if first not in boundary or last not in boundary:
                    continue
                delta = boundary[last] - boundary[first]
                step = (edge if abs(delta) >= edge else 1) * (1 if delta > 0 else -1)
                for sample in range(boundary[first] + step, boundary[last], step):
                    matched.add(sample)
                    middle = len(vertices)
                    vertices.append(positions[sample])
                    outer_normals.append(normals[sample])
                    triangles.extend((first, middle, opposite))
                    first = middle
                triangles.extend((first, last, opposite))
                break
            else:
                triangles.extend(triangle)
        indices[:] = triangles
    assert len(matched) == 4 * (edge - 1)


def sample_patch_image(image, x, z):
    width, height, rows = image
    u = clamp(((x + HALF_PATCH) / (2 * HALF_PATCH)) * width - 0.5, 0, width - 1)
    v = clamp(((z + HALF_PATCH) / (2 * HALF_PATCH)) * height - 0.5, 0, height - 1)
    x0, z0 = int(u), int(v)
    x1, z1 = min(x0 + 1, width - 1), min(z0 + 1, height - 1)
    north, south = rows[z0], rows[z1]
    return mix(mix(north[x0*4:x0*4+3], north[x1*4:x1*4+3], u - x0),
               mix(south[x0*4:x0*4+3], south[x1*4:x1*4+3], u - x0), v - z0)


def ground_color(x, height, z, normal, patch_image):
    nx, up, nz = normal
    altitude = height + DATUM
    variation = math.sin(x * 0.009 + z * 0.004) * math.cos(z * 0.018 - x * 0.003)
    slope_rock = 1 - smooth((up - 0.47) / 0.32)
    tree_cover = smooth((2150 - altitude) / 400) * smooth((up - 0.57) / 0.31)
    rock = mix((121, 109, 92), (157, 147, 126), 0.5 + variation * 0.32)
    exposed = mix((111, 105, 76), rock, slope_rock)
    exposed = mix(exposed, (49, 68, 52), tree_cover * (0.66 + variation * 0.25))
    # Sunward slopes and steep faces carry less snow than lee slopes and benches.
    snow_line = 2410 + max(0, nx * 0.5 + nz * 0.87) * 270 + variation * 105
    snow = smooth((altitude - snow_line) / 220) * smooth((up - 0.60) / 0.31)
    color = mix(exposed, (221, 227, 229), snow)
    transition = smooth((max(abs(x), abs(z)) - HALF_PATCH) / SEAM_BLEND)
    if transition < 1:
        color = mix(sample_patch_image(patch_image, x, z), color, transition)
    light = 0.67 + 0.33 * clamp(0.31 * nx + 0.85 * up + 0.43 * nz)
    return bytes(round(clamp(channel * light, 0, 255)) for channel in color)


def bake_atlas(meshes, patch_image):
    pixels = bytearray(bytes((119, 110, 95, 255)) * IMAGE_EDGE * IMAGE_EDGE)
    for vertices, normals, indices in meshes:
        screen = [((x + RADIUS) / METRES_PER_TEXEL - 0.5, (z + RADIUS) / METRES_PER_TEXEL - 0.5)
                  for x, _, z in vertices]
        for index in range(0, len(indices), 3):
            ia, ib, ic = indices[index:index + 3]
            ax, az = screen[ia]
            bx, bz = screen[ib]
            cx, cz = screen[ic]
            determinant = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz)
            for row in range(max(0, math.ceil(min(az, bz, cz))), min(IMAGE_EDGE, math.floor(max(az, bz, cz)) + 1)):
                for column in range(max(0, math.ceil(min(ax, bx, cx))),
                                    min(IMAGE_EDGE, math.floor(max(ax, bx, cx)) + 1)):
                    a = ((bz - cz) * (column - cx) + (cx - bx) * (row - cz)) / determinant
                    b = ((cz - az) * (column - cx) + (ax - cx) * (row - cz)) / determinant
                    c = 1 - a - b
                    if min(a, b, c) < -1e-8:
                        continue
                    position = (column + 0.5) * METRES_PER_TEXEL - RADIUS
                    depth = (row + 0.5) * METRES_PER_TEXEL - RADIUS
                    height = a * vertices[ia][1] + b * vertices[ib][1] + c * vertices[ic][1]
                    normal = normalize(tuple(a * x + b * y + c * z
                                             for x, y, z in zip(normals[ia], normals[ib], normals[ic])))
                    offset = (row * IMAGE_EDGE + column) * 4
                    pixels[offset:offset + 3] = ground_color(position, height, depth, normal, patch_image)
    return encode_png(pixels, IMAGE_EDGE, IMAGE_EDGE)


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


def write_glb(copyright_text, meshes, patch, details, atlas, swatches):
    binary = bytearray()
    views, accessors, nodes, outputs = [], [], [], []

    def append_view(data):
        binary.extend(b"\0" * (-len(binary) % 4))
        views.append({"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)})
        binary.extend(data)
        return len(views) - 1

    def append_accessor(values, kind, code, layout, with_bounds=False):
        value = {"bufferView": append_view(b"".join(struct.pack(layout, *point) for point in values)),
                 "componentType": code, "count": len(values), "type": kind}
        if with_bounds:
            coordinates = list(zip(*values))
            value.update(min=[min(axis) for axis in coordinates], max=[max(axis) for axis in coordinates])
        accessors.append(value)
        return len(accessors) - 1

    for name, positions, normals, indices, uvs, material in [
            (name, positions, normals, indices,
             [((x + RADIUS) / (2 * RADIUS), (z + RADIUS) / (2 * RADIUS)) for x, _, z in positions], material)
            for name, (positions, normals, indices), material in [
                *(("Lagazuoi surrounding landscape", mesh, 0) for mesh in meshes), ("Lagazuoi 1 m summit", patch, 2)]
    ] + [("Trail-side limestone and alpine tussocks", *details, 1)]:
        attributes = {"POSITION": append_accessor(positions, "VEC3", 5126, "<3f", True),
                      "NORMAL": append_accessor(normals, "VEC3", 5126, "<3f"),
                      "TEXCOORD_0": append_accessor(uvs, "VEC2", 5126, "<2f")}
        primitive = {"attributes": attributes, "material": material,
                     "indices": append_accessor([(index,) for index in indices], "SCALAR", 5125, "<I")}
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
                # SceneCook batches by material. Keep the collidable summit independent.
                (0, "Lagazuoi 1 m summit", False, 0.95)]],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    binary.extend(b"\0" * (-len(binary) % 4))
    header = struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(binary))
    return header + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(binary), b"BIN\0") + binary


def main():
    copyright_text, scenery = read_glb(ASSETS / "lagazuoi-surroundings-18km.glb")
    heights = read_patch()
    patch = patch_mesh(heights)
    image = read_albedo(ASSETS / "lagazuoi-patch-albedo.png")
    details, swatches = place_details(heights)
    placement = landscape_origin()
    stitch_perimeter(scenery, patch)
    copyright_text += " Summit adapted from MASE DTM 1x1 Area Dolomitica, CC BY 4.0. See assets/terrain/LICENSE.txt."
    vegetation = add_vegetation(scenery, heights, details, swatches, sample_height, placement)
    (ASSETS / "lagazuoi-vegetation.json").write_text(json.dumps(vegetation, indent=2) + "\n")
    atlas = bake_atlas([patch, *scenery], image)
    result = write_glb(copyright_text, scenery, patch, details, atlas, swatches)
    (ASSETS / "lagazuoi-winter-environment.glb").write_bytes(result)
    print(f"Baked {IMAGE_EDGE}×{IMAGE_EDGE} winter albedo, matched 2400 seam normals, and added {len(details[2]) // 3} detail triangles")


if __name__ == "__main__":
    main()
