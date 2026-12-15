"""Prepare the TINITALY elevation grid for the entire Lagazuoi landscape."""
from pathlib import Path
import zlib

# Each band starts at the previous perimeter. Each edge spans an integral
# number of cells. Shared sides use the vertices of the preceding ring.
CORE_RADIUS = 120
RADIUS = 9000
SPACING = 10
TILE_CELLS = 200
JOIN = TILE_CELLS * SPACING // 2
SIZE = 2 * RADIUS // SPACING + 1
BANDS = ((140, 2), (160, 5), (JOIN, SPACING))
REGION = Path(__file__).resolve().parents[1] / "assets/terrain/lagazuoi-region.f32le.zlib"


def rings():
    previous = CORE_RADIUS
    for limit, step in BANDS:
        assert previous % step == limit % step == 0
        for radius in range(previous + step, limit + 1, step):
            yield radius, step
        previous = limit


def perimeter(radius, step):
    # Clockwise as viewed on the map, starting in the northwest.
    for x in range(-radius, radius, step):
        yield x, -radius
    for z in range(-radius, radius, step):
        yield radius, z
    for x in range(radius, -radius, -step):
        yield x, radius
    for z in range(radius, -radius, -step):
        yield -radius, z


def prepare(regional):
    import hashlib
    import rasterio

    # TINITALY 1.1, INGV. See assets/terrain/LICENSE.txt.
    if hashlib.sha256(regional.read_bytes()).hexdigest() != "7d3217a4888aeb5c65b21c1072d03733041d34c9615d753cd07e78e36821c724":
        raise ValueError("Use the original 18 km TINITALY crop described in Lagazuoi terrain.md")
    with rasterio.open(regional) as source:
        grid = source.read(1, masked=True)
        if (source.crs.to_epsg() != 32632 or source.xy(0, 0) != (721725, 5166085)
                or grid.shape != (SIZE, SIZE) or grid.mask.any()):
            raise ValueError("Restore the complete UTM 32N crop with no missing elevations")
        REGION.write_bytes(zlib.compress(grid.data.astype("<f4").tobytes(), 9))


def load_region():
    data = zlib.decompress(REGION.read_bytes())
    if len(data) != SIZE * SIZE * 4:
        raise ValueError(f"Restore the single {SIZE} × {SIZE} TINITALY elevation grid")
    return data


def interpolate(image, u, v):
    import numpy as np
    u = np.clip(u, 0, image.shape[1] - 1)
    v = np.clip(v, 0, image.shape[0] - 1)
    i = np.minimum(u.astype(int), image.shape[1] - 2)
    j = np.minimum(v.astype(int), image.shape[0] - 2)
    u, v = u - i, v - j
    return ((1-u)*(1-v)*image[j, i] + u*(1-v)*image[j, i+1] +
            (1-u)*v*image[j+1, i] + u*v*image[j+1, i+1])


if __name__ == "__main__":
    import sys
    prepare(Path(sys.argv[1]))
