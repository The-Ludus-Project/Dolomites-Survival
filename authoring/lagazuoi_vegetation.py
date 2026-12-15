"""Original winter vegetation geometry and authored DEM placement for Lagazuoi.

References: Lagazuoi cableways, 'Nature', https://lagazuoi.it/EN/Discover-Elements-of-the-landscape-page2-Nature
(no forest trees on the summit); European Commission JRC, European Atlas of Forest Tree
Species, 'Larix decidua', https://ies-ows.jrc.ec.europa.eu/efdac/download/Atlas/pdf/Larix_decidua.pdf
(larch mixed with spruce and stone pine, deciduous needles). These inform the species
silhouettes and elevation zoning; the patch density/positions are authored, not surveyed.
"""
import bisect
import math
import random

SEED = 20261117
DATUM_METRES = 2282
FOREST_ALTITUDE_MIN = 1780
FOREST_ALTITUDE_MAX = 2160
FOREST_NORMAL_UP_MIN = 0.76
TREE_COUNT = 1500
TREE_SPACING_METRES = 7
# Grid east/grid south from the shared UTM 32N origin. Authored patches on the
# lower western slopes toward Scotoni/Armentarola, separated by open scree gaps.
FOREST_PATCHES = ((-2000, -1800, 300), (-2280, -1350, 300),
                  (-1800, -950, 260), (-2600, -2200, 320))
# World-space rectangles encompass first-leg decks/refuge/hut and the wider M5
# service route/lower shelter. Tall growth is excluded from the entire 600 m patch.
CLEAR_AREAS = ((-6.5, 6.5, -24, 14), (-16, 16, -58, -21))
RIDGE_HEIGHT_MAX = 0.38
RIDGE_GROUP_COUNT = 115
PALETTE = ((51, 70, 55), (68, 84, 63), (83, 94, 72), (94, 77, 62),
           (117, 105, 89), (205, 215, 217), (135, 118, 80), (91, 97, 76))


def add(first, second):
    return tuple(a + b for a, b in zip(first, second))


def scale(vector, factor):
    return tuple(value * factor for value in vector)


def subtract(first, second):
    return tuple(a - b for a, b in zip(first, second))


def cross(first, second):
    return (first[1] * second[2] - first[2] * second[1],
            first[2] * second[0] - first[0] * second[2],
            first[0] * second[1] - first[1] * second[0])


def unit(vector):
    return scale(vector, 1 / math.sqrt(sum(value * value for value in vector)))


class DetailMesh:
    """Owns only appended opaque triangles; existing terrain/material data stays intact."""
    def __init__(self, details, swatches):
        self.positions, self.normals, self.indices, self.texcoords = details
        self.first_palette = len(swatches)
        palette_count = len(swatches) + len(PALETTE)
        self.texcoords[:] = [(u * len(swatches) / palette_count, v) for u, v in self.texcoords]
        self.palette_count = palette_count
        swatches.extend(PALETTE)

    def triangle(self, points, color):
        a, b, c = points
        normal = unit(cross(subtract(b, a), subtract(c, a)))
        first = len(self.positions)
        self.positions.extend(points)
        self.normals.extend([normal] * 3)
        self.indices.extend(range(first, first + 3))
        self.texcoords.extend([((self.first_palette + color + 0.5) / self.palette_count, 0.5)] * 3)

    def branch(self, start, end, radius, color, sides=4):
        axis = unit(subtract(end, start))
        tangent = unit(cross(axis, (1, 0, 0) if abs(axis[1]) > 0.9 else (0, 1, 0)))
        bitangent = cross(axis, tangent)
        ring = [add(start, add(scale(tangent, math.cos(i * math.tau / sides) * radius),
                               scale(bitangent, math.sin(i * math.tau / sides) * radius))) for i in range(sides)]
        for i in range(sides):
            self.triangle((ring[i], ring[(i + 1) % sides], end), color)

    def evergreen(self, root, height, radius, phase, rng):
        self.branch(root, add(root, (0, height, 0)), height * 0.019, 3, 6)
        for tier in range(5):
            fraction = tier / 5
            base = height * (0.20 + fraction * 0.65)
            extent = radius * (1 - fraction * 0.82)
            peak = add(root, (0, min(height, base + height * 0.33), 0))
            corners = []
            for side in range(7):
                angle = side * math.tau / 7 + phase + tier * 0.33
                spread = extent * rng.uniform(0.78, 1.16)
                corners.append(add(root, (math.cos(angle) * spread, base + rng.uniform(-0.2, 0.2), math.sin(angle) * spread)))
            for side in range(7):
                first, second = corners[side], corners[(side + 1) % 7]
                self.triangle((second, first, peak), tier % 3)
                # A few small snow pads on upward crown faces, not a white cone.
                if (side + tier) % 5 == 0:
                    center = scale(add(add(first, second), peak), 1 / 3)
                    self.triangle(tuple(add(center, add(scale(subtract(p, center), 0.43), (0, 0.025, 0)))
                                        for p in (second, first, peak)), 5)

    def larch(self, root, height, radius, phase, rng):
        self.branch(root, add(root, (0.13, height, 0)), height * 0.014, 3, 5)
        for tier in range(5):
            fraction = tier / 5
            start = add(root, (0, height * (0.23 + fraction * 0.65), 0))
            for side in range(5):
                angle = side * math.tau / 5 + phase + tier * 0.47
                extent = radius * (1 - fraction * 0.7) * rng.uniform(0.75, 1.15)
                end = add(start, (math.cos(angle) * extent, -height * 0.07, math.sin(angle) * extent))
                self.branch(start, end, height * 0.005, 4, 3)
                tip = add(end, (math.cos(angle + 0.45) * extent * 0.36, height * 0.05, math.sin(angle + 0.45) * extent * 0.36))
                self.branch(add(start, scale(subtract(end, start), 0.7)), tip, height * 0.0025, 4, 3)


def is_clear(x, z, radius):
    return all(x + radius < left or x - radius > right or z + radius < near or z - radius > far
               for left, right, near, far in CLEAR_AREAS)


def woodland_candidates(ground_meshes):
    candidates, cumulative, area = [], [], 0
    for positions, normals, indices in ground_meshes:
        # Skip whole tiles outside the forest before visiting their triangles.
        if hasattr(positions, 'bounds'):
            left, top, right, bottom = positions.bounds
        else:
            left, _, top = positions.min(axis=0)
            right, _, bottom = positions.max(axis=0)
        if not any(left - r <= x <= right + r and top - r <= z <= bottom + r for x, z, r in FOREST_PATCHES):
            continue
        for index in range(0, len(indices), 3):
            keys = indices[index:index + 3]
            points = [tuple(map(float, positions[i])) for i in keys]
            center = tuple(sum(point[axis] for point in points) / 3 for axis in range(3))
            if not FOREST_ALTITUDE_MIN <= center[1] + DATUM_METRES <= FOREST_ALTITUDE_MAX:
                continue
            up = sum(float(normals[i][1]) for i in keys) / 3
            if up < FOREST_NORMAL_UP_MIN:
                continue
            if not any(math.hypot(center[0] - x, center[2] - z) <= radius for x, z, radius in FOREST_PATCHES):
                continue
            projected_area = abs(cross(subtract(points[1], points[0]), subtract(points[2], points[0]))[1]) * 0.5
            if projected_area == 0:
                continue
            area += projected_area
            candidates.append((points, up))
            cumulative.append(area)
    if not candidates:
        raise ValueError('No eligible western valley slope in the source DEM')
    return candidates, cumulative


def add_vegetation(ground_meshes, heights, details, swatches, sample_height, origin_world):
    rng = random.Random(SEED)
    mesh = DetailMesh(details, swatches)
    candidates, cumulative = woodland_candidates(ground_meshes)
    trees, cells = [], {}
    attempts = 0
    while len(trees) < TREE_COUNT and attempts < TREE_COUNT * 100:
        attempts += 1
        points, up = candidates[bisect.bisect_left(cumulative, rng.random() * cumulative[-1])]
        first, second = rng.random(), rng.random()
        if first + second > 1:
            first, second = 1 - first, 1 - second
        root = add(points[0], add(scale(subtract(points[1], points[0]), first), scale(subtract(points[2], points[0]), second)))
        x, height, z = root
        altitude = height + DATUM_METRES
        # Fewer trees at the upper boundary and in coherent open patches.
        density = min(1, max(0, (FOREST_ALTITUDE_MAX - altitude) / 110))
        density *= 0.70 + 0.30 * math.sin(x * 0.017) * math.cos(z * 0.021)
        if not FOREST_ALTITUDE_MIN <= altitude <= FOREST_ALTITUDE_MAX or rng.random() > density:
            continue
        cell = (math.floor(x / TREE_SPACING_METRES), math.floor(z / TREE_SPACING_METRES))
        if any(math.hypot(x - px, z - pz) < TREE_SPACING_METRES
               for dx in (-1, 0, 1) for dz in (-1, 0, 1)
               for px, pz in cells.get((cell[0] + dx, cell[1] + dz), ())):
            continue
        cells.setdefault(cell, []).append((x, z))
        tree_height = rng.uniform(7, 15) * (0.75 + density * 0.25)
        radius = tree_height * rng.uniform(0.16, 0.23)
        phase = rng.random() * math.tau
        is_larch = rng.random() < 0.28
        (mesh.larch if is_larch else mesh.evergreen)(root, tree_height, radius, phase, rng)
        trees.append({'species': 'leafless winter larch' if is_larch else 'evergreen conifer',
                      'root_dem': root, 'altitude_metres': altitude, 'normal_up': up,
                      'height_metres': tree_height, 'radius_metres': radius})
    if len(trees) != TREE_COUNT:
        raise ValueError(f'Only placed {len(trees)} trees; inspect density and clearance limits')
    ridge = []
    attempts = 0
    while len(ridge) < RIDGE_GROUP_COUNT and attempts < RIDGE_GROUP_COUNT * 100:
        attempts += 1
        x_world, z_world = rng.uniform(-33, 33), rng.uniform(-58, 13)
        radius = rng.uniform(0.16, 0.45)
        if not is_clear(x_world, z_world, radius + 1):
            continue
        x, z = x_world - origin_world[0], z_world - origin_world[2]
        ground = sample_height(heights, x, z)
        root = (x, ground, z)
        height = rng.uniform(0.08, RIDGE_HEIGHT_MAX)
        if len(ridge) % 3 == 0:
            points = [add(root, (math.cos(i * math.tau / 6) * radius,
                                  rng.uniform(-0.06, 0.03), math.sin(i * math.tau / 6) * radius)) for i in range(6)]
            for side in range(6):
                mesh.triangle((points[(side + 1) % 6], points[side], add(root, (0.08, height, 0))), 4)
            kind = 'limestone scree'
        else:
            for blade in range(6):
                angle = rng.random() * math.tau
                offset = (rng.uniform(-radius, radius), 0, rng.uniform(-radius, radius))
                base = add(root, offset)
                width = rng.uniform(0.025, 0.05)
                mesh.triangle((add(base, (-math.sin(angle) * width, -0.02, math.cos(angle) * width)),
                               add(base, (math.sin(angle) * width, -0.02, -math.cos(angle) * width)),
                               add(base, (math.cos(angle) * 0.14, height, math.sin(angle) * 0.14))), 6 if blade % 2 else 7)
            kind = 'bleached grass and low cushion'
        ridge.append({'kind': kind, 'root_world': add(root, origin_world), 'radius_metres': radius,
                      'height_metres': height})
    if len(ridge) != RIDGE_GROUP_COUNT:
        raise ValueError(f'Only placed {len(ridge)} ridge groups; inspect protected areas')
    return {'version': 1, 'seed': SEED, 'placement': 'authored western DEM patches; not a surveyed tree inventory',
            'forest_altitude_metres': [FOREST_ALTITUDE_MIN, FOREST_ALTITUDE_MAX],
            'forest_normal_up_min': FOREST_NORMAL_UP_MIN, 'tree_spacing_metres': TREE_SPACING_METRES,
            'protected_world_rectangles': CLEAR_AREAS, 'ridge_height_max_metres': RIDGE_HEIGHT_MAX,
            'trees': trees, 'ridge_details': ridge,
            'combined_detail_draws': 1, 'detail_vertices': len(details[0]), 'detail_triangles': len(details[2]) // 3}
