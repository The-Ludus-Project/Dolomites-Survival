"""Triangulate the TINITALY grid while retaining the steep sides of ridges."""
import numpy as np

from lagazuoi_region import JOIN, SIZE, SPACING

ROOT_CELLS = 8


def build_relief(grid, tolerance):
    """Return upward triangles of raster indices. Neighbours share every split."""
    # Tile the square annulus with right triangles. Each bisection splits
    # a hypotenuse. Its midpoint uniquely identifies both adjacent triangles.
    assert grid.shape == (SIZE, SIZE)
    stride = ROOT_CELLS
    rows, columns = np.mgrid[0:SIZE-1:stride, 0:SIZE-1:stride].astype(np.int32)
    distance = np.maximum(abs(rows + stride // 2 - SIZE // 2), abs(columns + stride // 2 - SIZE // 2))
    corner = (rows * SIZE + columns)[distance >= JOIN // SPACING]
    opposite = corner + stride * (SIZE + 1)
    a = np.concatenate((corner, opposite))
    b = np.concatenate((opposite, corner))
    c = np.concatenate((corner + stride, corner + stride * SIZE))
    levels = []
    for level in range(2 * (ROOT_CELLS.bit_length() - 1)):
        middle = (a + b) // 2
        levels.append((a, b, c, middle))
        a, b, c = np.concatenate((c, b)), np.concatenate((a, c)), np.tile(middle, 2)

    # Propagate refinement back up both sides of an edge. This preserves
    # local peaks even when the endpoints of a long edge happen to agree.
    heights = grid.ravel()
    split = np.zeros(heights.size, dtype=bool)
    child = None
    for left, right, _, middle in reversed(levels):
        error = abs(heights[middle] - (heights[left] + heights[right]) * 0.5)
        radius = np.maximum(abs(middle // SIZE - SIZE // 2), abs(middle % SIZE - SIZE // 2)) * SPACING
        threshold = tolerance * np.clip(radius / 4000, 0.4, 1.5)
        refine = (error > threshold) | (radius <= JOIN + SPACING)
        if child is not None:
            refine |= split[child].reshape(2, -1).any(axis=0)
        split[middle[refine]] = True
        child = middle

    active = np.ones(len(levels[0][0]), dtype=bool)
    faces = []
    for left, right, apex, middle in levels:
        leaves = active & ~split[middle]
        faces.append(np.column_stack((left[leaves], right[leaves], apex[leaves])))
        active = np.tile(active & split[middle], 2)
    faces.append(np.column_stack((a[active], b[active], c[active])))
    return np.concatenate(faces)
