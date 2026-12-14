"""Prepare the concentric regional samples from the MASE and INGV surveys."""
from pathlib import Path
import struct
import zlib

# Each band starts at the previous perimeter. Each edge spans an integral
# number of cells. Shared sides use the vertices of the preceding ring.
CORE_RADIUS = 300
BANDS = ((360, 1), (620, 2), (960, 4), (1440, 6), (2160, 10), (3600, 30), (9000, 90))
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


def regional_samples():
    raw = zlib.decompress(REGION.read_bytes())
    if len(raw) != sum(8 * radius // step for radius, step in rings()) * 4:
        raise ValueError("Regenerate the regional sample file for the current bands")
    return (value for value, in struct.iter_unpack("<f", raw))


def prepare(archive, regional):
    import hashlib
    import zipfile
    from contextlib import ExitStack
    import numpy as np
    import rasterio
    from rasterio.merge import merge
    from rasterio.warp import reproject, Resampling

    # MASE Area Dolomitica (Contratto 145), TINITALY 1.1. See assets/terrain/LICENSE.txt.
    # Limit the offline recipe to the exact inputs used for this landscape.
    for path, digest in [(archive, "4a70716e73d0fcd2433a108bf4270ed4ed4f544bf3c5882057d3e34ce60e53b9"), (regional, "7d3217a4888aeb5c65b21c1072d03733041d34c9615d753cd07e78e36821c724")]:
        if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f"Restore the original survey input for {path}")
    with ExitStack() as stack:
        with zipfile.ZipFile(archive) as source_archive:
            names = [name for name in source_archive.namelist() if name.endswith(".tiff")]
        tiles = [stack.enter_context(rasterio.open(f"zip://{archive.resolve()}!{name}")) for name in names]
        mosaic, transform = merge(tiles, nodata=-9999)
        radius = 1440
        target = rasterio.transform.from_origin(730725 - radius - 0.5, 5157085 + radius + 0.5, 1, 1)
        field = np.empty((2 * radius + 1, 2 * radius + 1), dtype="float32")
        reproject(mosaic[0], field, src_transform=transform, src_crs=tiles[0].crs,
                  dst_transform=target, dst_crs="EPSG:32632", src_nodata=-9999,
                  dst_nodata=-9999, resampling=Resampling.bilinear, ERROR_THRESHOLD=0)
        with rasterio.open(regional) as source:
            assert source.crs.to_epsg() == 32632 and source.xy(0, 0) == (721725, 5166085)
            coarse = source.read(1, masked=True)
            assert coarse.shape == (1801, 1801) and not np.ma.getmaskarray(coarse).any()
            coarse = coarse.data

    # Fade only where the LiDAR actually ends. Repeated erosion gives the
    # Chebyshev distance to a missing sample without another GIS dependency.
    covered = field != -9999
    print("LiDAR grid coverage in square metres", int(covered.sum()))
    depth = np.zeros_like(field)
    margin = 64
    for _ in range(margin):
        covered[1:-1, 1:-1] = np.logical_and.reduce(
            [covered[i:i+len(field)-2, j:j+len(field)-2] for i in range(3) for j in range(3)])
        depth += covered
    weight = depth / margin
    weight *= weight * (3 - 2 * weight)
    # Keep the acquired playable samples byte-for-byte and taper the margin
    # near the small southern coverage gap just outside that footprint.
    axis = np.abs(np.arange(-radius, radius + 1))
    distance = np.maximum(axis[:, None], axis[None, :]) - CORE_RADIUS
    weight = np.maximum(weight, np.clip(1 - distance / 12, 0, 1))
    weight[field == -9999] = 0

    samples = []
    for ring, step in rings():
        x, z = np.array(list(perimeter(ring, step))).T
        u, v = x / 10 + 900, z / 10 + 900
        i, j = np.minimum(u.astype(int), 1799), np.minimum(v.astype(int), 1799)
        u, v = u - i, v - j
        heights = ((1-u)*(1-v)*coarse[j, i] + u*(1-v)*coarse[j, i+1] +
                   (1-u)*v*coarse[j+1, i] + u*v*coarse[j+1, i+1])
        if ring <= radius:
            blend = weight[z + radius, x + radius]
            heights += blend * (field[z + radius, x + radius] - heights)
        samples.append(heights)
    values = np.concatenate(samples).astype("<f4")
    assert np.isfinite(values).all() and values.min() > 0
    REGION.write_bytes(zlib.compress(values.tobytes(), 9))
    print("Regional samples", len(values))


if __name__ == "__main__":
    import sys
    prepare(Path(sys.argv[1]), Path(sys.argv[2]))
