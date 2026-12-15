"""Verify the saved survey, deck clearances and native collision after a World edit."""
import hashlib
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
TERRAIN = ROOT / "assets/terrain"


def check_survey(origin):
    document = json.loads((TERRAIN / "lagazuoi-winter-environment.gltf").read_text())
    buffers = [memoryview((TERRAIN / item["uri"]).read_bytes()) for item in document["buffers"]]

    def data(index):
        accessor = document["accessors"][index]
        view = document["bufferViews"][accessor["bufferView"]]
        offset = view["byteOffset"]
        return buffers[view["buffer"]][offset:offset + view["byteLength"]]

    summit, *tiles, dressing = document["meshes"]
    assert summit["name"] == "Lagazuoi terrain" and len(tiles) == 80
    primitive = summit["primitives"][0]
    raw = data(primitive["attributes"]["POSITION"])
    positions = document["accessors"][primitive["attributes"]["POSITION"]]
    indices = document["accessors"][primitive["indices"]]
    triangles = data(primitive["indices"])
    boundary = set()
    # Pin the complete 10 m crop independently of the generator. Reject a second raster.
    compressed = (TERRAIN / "lagazuoi-region.f32le.zlib").read_bytes()
    regional = zlib.decompress(compressed)
    assert len(regional) == 1801 * 1801 * 4
    assert hashlib.sha256(regional).hexdigest() == "865cb5ebf15343f3d35df10192fb2fd54e2ab876bd5994ab0a80480cd52301cc"
    # Every regular tile has the full 200² cells. Compare all samples and
    # both copies of each shared boundary, including the graded tile's rim.
    edge = 201
    pattern = b"".join(struct.pack("<6I", i, i + edge, i + 1, i + 1, i + edge, i + edge + 1)
                       for i in range(edge * 200) if i % edge < 200)
    boundaries = {}

    def check_rim(x, z, y, normal):
        key = (x, z)
        assert boundaries.setdefault(key, (y, normal)) == (y, normal)

    pending = {(x, z) for x in range(9) for z in range(9)} - {(4,4)}
    for tile in tiles:
        part = tile["primitives"][0]
        assert data(part["indices"]) == pattern
        xyz = data(part["attributes"]["POSITION"])
        normals = data(part["attributes"]["NORMAL"])
        uv = data(part["attributes"]["TEXCOORD_0"])
        x0, _, z0 = struct.unpack_from("<3f", xyz)
        pending.remove(((x0 + 9000) / 2000, (z0 + 9000) / 2000))
        assert len(xyz) == edge * edge * 12
        for i, (x, y, z) in enumerate(struct.iter_unpack("<3f", xyz)):
            row, column = divmod(i, edge)
            assert (x, z) == (x0 + 10 * column, z0 + 10 * row)
            sample = int((z + 9000) / 10) * 1801 + int((x + 9000) / 10)
            assert abs(y + 2282 - struct.unpack_from("<f", regional, sample * 4)[0]) < 0.001
            u, v = struct.unpack_from("<2f", uv, i * 8)
            assert abs((u - 0.5) * 18010 - x) < 0.001 and abs((v - 0.5) * 18010 - z) < 0.001
            if row in (0, 200) or column in (0, 200):
                check_rim(x, z, y, normals[i * 12:i * 12 + 12])
    assert not pending
    summit_normals = data(primitive["attributes"]["NORMAL"])
    area = 0
    count = positions["count"]

    def point(index):
        assert index < count
        return struct.unpack_from("<f4xf", raw, index * 12)

    for a, b, c in struct.iter_unpack("<III", triangles):
        x, z = point(a)
        u, v = point(b)
        m, n = point(c)
        doubled = (v - z) * (m - x) - (u - x) * (n - z)
        assert doubled > 0, (a, b, c)
        area += doubled
        for first, second in ((a, b), (b, c), (c, a)):
            if (second, first) in boundary:
                boundary.remove((second, first))
            else:
                assert (first, second) not in boundary
                boundary.add((first, second))
    assert area == 2 * 2000 ** 2
    assert len(boundary) == 2 * count - 2 - indices["count"] // 3
    perimeter = 0
    for a, b in boundary:
        x, z = point(a)
        u, v = point(b)
        assert (x == u and abs(x) == 1000) or (z == v and abs(z) == 1000)
        length = abs(x - u) + abs(z - v)
        assert length == 10
        perimeter += length
    assert perimeter == 4 * 2000
    # All vertices outside the authored beds must follow the same elevation
    # grid. Check the UVs too so the summit cannot have a denser texture.
    primitive = summit["primitives"][0]
    uv = document["accessors"][primitive["attributes"]["TEXCOORD_0"]]
    assert uv["count"] == count
    summit_uv = data(primitive["attributes"]["TEXCOORD_0"])
    measured = set()
    edge = 241
    assert count > edge * edge
    for index in range(count):
        x, y, z = struct.unpack_from("<3f", raw, index * 12)
        if x % 10 == z % 10 == 0:
            measured.add((x, z))
        if max(abs(x), abs(z)) == 1000:
            assert (x, z) in boundaries
            check_rim(x, z, y, summit_normals[index * 12:index * 12 + 12])
        if index < edge * edge:
            row, column = divmod(index, edge)
            assert (x, z) == (column - 120, row - 120)
        u, v = struct.unpack_from("<2f", summit_uv, index * 8)
        assert abs((u - 0.5) * 18010 - x) < 0.001 and abs((v - 0.5) * 18010 - z) < 0.001
        column, dx = divmod(int(x) + 9000, 10)
        row, dz = divmod(int(z) + 9000, 10)
        east = min(column + 1, 1800)
        south = min(row + 1, 1800)
        reference = sum(struct.unpack_from("<f", regional, 4 * (r * 1801 + c))[0] * weight
                        for r, c, weight in ((row, column, (10 - dx) * (10 - dz)), (row, east, dx * (10 - dz)),
                                             (south, column, (10 - dx) * dz), (south, east, dx * dz))) / 100
        x, y, z = x + origin[0], y + origin[1], z + origin[2]
        if not (-23 <= x <= 23 and -65 <= z <= 19):
            assert abs(y - (reference - 2746)) < 0.001, (x, z, y, reference)
        if (-6 <= x <= 10 and -14 <= z <= 3) or (abs(x) <= 3 and 3 <= z <= 10):
            assert -0.2 <= y <= 0.6 * max(0, -z - 2) / 12 - 0.15, (x, z, y)
        if (abs(x) <= 6 and -21 <= z <= -14) or (abs(x) <= 14 and -55 <= z <= -21):
            assert 0.4 <= y <= 0.45, (x, z, y)

    assert len(measured) == 201 * 201


def main(executable):
    world = json.loads((ROOT / "authoring/trail.world.json").read_text())
    bindings = json.loads((ROOT / "authoring/trail.runtime.json").read_text())
    entities = {entity["id"]: entity for entity in world["entities"]}
    summit = entities[bindings["playable_terrain"]]
    assert "staticCollider" in summit["components"]
    assert all("terrain" not in entity["components"] for entity in entities.values())
    assert "surroundings" not in bindings
    dressing = entities[bindings["landscape_details"]]
    assert dressing["scene"]["parent"] == summit["id"] and dressing["scene"]["position"] == [0, 0, 0]
    assert "staticCollider" not in dressing["components"]
    assert len(set(bindings["terrain_tiles"])) == 80
    for identity in bindings["terrain_tiles"]:
        tile = entities[identity]
        assert tile["scene"]["parent"] == summit["id"] and tile["scene"]["position"] == [0, 0, 0]
        assert tile["scene"]["material"] == summit["scene"]["material"]
        assert "staticCollider" in tile["components"]
    check_survey(summit["scene"]["position"])

    with tempfile.TemporaryDirectory(dir=Path.cwd()) as directory:
        fixture = Path(directory)
        (fixture / "authoring").mkdir()
        shutil.copy(ROOT / "authoring/trail.runtime.json", fixture / "authoring")
        shutil.copytree(ROOT / "assets/objects", fixture / "assets/objects")
        shutil.copy(ROOT / "assets/catalog.json", fixture / "assets")
        document = fixture / "authoring/trail.world.json"
        summit["scene"]["position"][1] -= 2
        document.write_text(json.dumps(world))
        command = [executable, "--lowered-summit", fixture]
        subprocess.run(command, check=True)
        del summit["components"]["staticCollider"]
        document.write_text(json.dumps(world))
        rejected = subprocess.run(command, capture_output=True, text=True)
        assert rejected.returncode == 1 and "Static Collider" in rejected.stderr, rejected.stderr


if __name__ == "__main__":
    main(sys.argv[1])
