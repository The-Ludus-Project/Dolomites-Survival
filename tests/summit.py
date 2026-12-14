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
    raw = (TERRAIN / "lagazuoi-winter-environment.glb").read_bytes()
    size, = struct.unpack_from("<I", raw, 12)
    document = json.loads(raw[20:20 + size])
    summit, = (mesh for mesh in document["meshes"] if mesh["name"] == "Lagazuoi terrain")
    positions = document["accessors"][summit["primitives"][0]["attributes"]["POSITION"]]
    view = document["bufferViews"][positions["bufferView"]]
    start = 28 + size + view.get("byteOffset", 0) + positions.get("byteOffset", 0)
    # Oppositely directed edges cancel everywhere except on the 18 km rim.
    # Test the actual GLB so a split seam, hole or flipped triangle fails here.
    indices = document["accessors"][summit["primitives"][0]["indices"]]
    assert indices["componentType"] == 5125
    offset = 28 + size + document["bufferViews"][indices["bufferView"]].get("byteOffset", 0)
    offset += indices.get("byteOffset", 0)
    triangles = memoryview(raw)[offset:offset + indices["count"] * 4]
    boundary = set()
    # Pin the complete 10 m crop independently of the generator. Reject a second raster.
    data = (TERRAIN / "lagazuoi-region.f32le.zlib").read_bytes()
    regional = zlib.decompress(data)
    assert len(regional) == 1801 * 1801 * 4
    assert hashlib.sha256(regional).hexdigest() == "865cb5ebf15343f3d35df10192fb2fd54e2ab876bd5994ab0a80480cd52301cc"
    checked_midpoints = 0
    area = 0
    count = positions["count"]

    def point(index):
        assert index < count
        return struct.unpack_from("<f4xf", raw, start + index * 12)

    for a, b, c in struct.iter_unpack("<III", triangles):
        x, z = point(a)
        u, v = point(b)
        m, n = point(c)
        doubled = (v - z) * (m - x) - (u - x) * (n - z)
        assert doubled > 0, (a, b, c)
        area += doubled
        # In the adaptive mesh the first edge is the hypotenuse. Check
        # every midpoint where the survey supplies an independent value.
        if max(abs(x), abs(z)) > 1480 and (x + u) % 20 == (z + v) % 20 == 0:
            column = 900 + int((x + u) / 20)
            row = 900 + int((z + v) / 20)
            reference, = struct.unpack_from("<f", regional, 4 * (row * 1801 + column))
            left, = struct.unpack_from("<f", raw, start + a * 12 + 4)
            right, = struct.unpack_from("<f", raw, start + b * 12 + 4)
            assert abs((left + right) / 2 + 2282 - reference) <= 5.251
            checked_midpoints += 1
        for first, second in ((a, b), (b, c), (c, a)):
            if (second, first) in boundary:
                boundary.remove((second, first))
            else:
                assert (first, second) not in boundary
                boundary.add((first, second))
    assert checked_midpoints > 100000
    assert area == 2 * 18000 ** 2
    assert len(boundary) == 2 * count - 2 - indices["count"] // 3
    perimeter = 0
    for a, b in boundary:
        x, z = point(a)
        u, v = point(b)
        assert (x == u and abs(x) == 9000) or (z == v and abs(z) == 9000)
        length = abs(x - u) + abs(z - v)
        assert length in (10, 20, 40, 80)
        perimeter += length
    assert perimeter == 4 * 18000
    # All vertices outside the authored beds must follow the same elevation
    # grid. Check the UVs too so the summit cannot have a denser texture.
    primitive = summit["primitives"][0]
    uv = document["accessors"][primitive["attributes"]["TEXCOORD_0"]]
    assert uv["count"] == count
    uv_start = 28 + size + document["bufferViews"][uv["bufferView"]].get("byteOffset", 0)
    uv_start += uv.get("byteOffset", 0)
    edge = 241
    assert count > edge * edge
    for index in range(count):
        x, y, z = struct.unpack_from("<3f", raw, start + index * 12)
        if index < edge * edge:
            row, column = divmod(index, edge)
            assert (x, z) == (column - 120, row - 120)
        u, v = struct.unpack_from("<2f", raw, uv_start + index * 8)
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
