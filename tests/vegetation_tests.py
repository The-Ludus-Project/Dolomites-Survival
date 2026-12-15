"""Guard the authored winter zoning, walking clearances and cooked batch budget."""
import collections
import json
import math
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'authoring'))
import lagazuoi_vegetation as vegetation


class VegetationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads((ROOT / 'assets/terrain/lagazuoi-vegetation.json').read_text())
        cls.world = json.loads((ROOT / 'authoring/trail.world.json').read_text())
        terrain = ROOT / 'assets/terrain'
        cls.document = json.loads((terrain / 'lagazuoi-winter-environment.gltf').read_text())
        cls.buffers = [memoryview((terrain / entry['uri']).read_bytes()) for entry in cls.document['buffers']]

    def accessor_bytes(self, index, layout):
        accessor = self.document['accessors'][index]
        view = self.document['bufferViews'][accessor['bufferView']]
        offset = view.get('byteOffset', 0) + accessor.get('byteOffset', 0)
        return self.buffers[view['buffer']][offset:offset + accessor['count'] * struct.calcsize(layout)]

    def read_accessor(self, index, layout):
        return list(struct.iter_unpack(layout, self.accessor_bytes(index, layout)))

    def test_forest_is_below_treeline_on_gentle_western_dem_slopes(self):
        trees = self.manifest['trees']
        self.assertEqual(len(trees), vegetation.TREE_COUNT)
        species = collections.Counter(t['species'] for t in trees)
        self.assertGreater(species['leafless winter larch'], 200)
        self.assertGreater(species['evergreen conifer'], 900)
        for tree in trees:
            x, y, z = tree['root_dem']
            self.assertAlmostEqual(tree['altitude_metres'], y + vegetation.DATUM_METRES)
            self.assertGreaterEqual(tree['altitude_metres'], vegetation.FOREST_ALTITUDE_MIN)
            self.assertLessEqual(tree['altitude_metres'], vegetation.FOREST_ALTITUDE_MAX)
            self.assertGreaterEqual(tree['normal_up'], vegetation.FOREST_NORMAL_UP_MIN)
            self.assertGreater(max(abs(x), abs(z)), 300)  # Entire editable summit patch stays treeless.
            self.assertGreater(tree['height_metres'], 4)
            self.assertLessEqual(tree['height_metres'], 15)

    def test_trees_do_not_overlap_their_minimum_spacing(self):
        spacing = self.manifest['tree_spacing_metres']
        cells = collections.defaultdict(list)
        for tree in self.manifest['trees']:
            x, _, z = tree['root_dem']
            cell = math.floor(x / spacing), math.floor(z / spacing)
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for px, pz in cells[(cell[0] + dx, cell[1] + dz)]:
                        self.assertGreaterEqual(math.hypot(x-px,z-pz), spacing)
            cells[cell].append((x,z))

    def test_ridge_cover_is_low_and_clear_of_both_legs(self):
        self.assertEqual(len(self.manifest['ridge_details']), vegetation.RIDGE_GROUP_COUNT)
        for detail in self.manifest['ridge_details']:
            x, _, z = detail['root_world']
            self.assertLessEqual(detail['height_metres'], vegetation.RIDGE_HEIGHT_MAX)
            self.assertTrue(vegetation.is_clear(x, z, detail['radius_metres'] + 1))
        bindings = json.loads((ROOT / 'authoring/trail.runtime.json').read_text())
        entity = next(e for e in self.world['entities'] if e['id'] == bindings['landscape_details'])
        self.assertNotIn('staticCollider', entity['components'])
        self.assertEqual(entity['scene']['scale'], [1,1,1])
        for route in ['marked', 'service']:
            for identity in bindings['chapter'][route]:
                marker = next(e for e in self.world['entities'] if e['id'] == identity)['components']['transform']
                self.assertFalse(vegetation.is_clear(marker['x'], marker['z'], 0))

    def test_one_detail_mesh_and_one_opaque_material_stay_inside_budget(self):
        detail = self.document['meshes'][-1]
        self.assertEqual(len(detail['primitives']), 1)
        primitive = detail['primitives'][0]
        self.assertEqual(self.manifest['combined_detail_draws'], 1)
        self.assertEqual(self.document['accessors'][primitive['indices']]['count'] // 3, self.manifest['detail_triangles'])
        self.assertLess(self.manifest['detail_triangles'], 130000)
        self.assertEqual(self.document['materials'][primitive['material']].get('alphaMode', 'OPAQUE'), 'OPAQUE')
        positions = self.read_accessor(primitive['attributes']['POSITION'], '<3f')
        normals = self.read_accessor(primitive['attributes']['NORMAL'], '<3f')
        self.assertEqual(len(positions), self.manifest['detail_vertices'])
        self.assertTrue(all(all(math.isfinite(v) for v in point) for point in positions))
        self.assertTrue(all(abs(sum(v*v for v in normal)-1) < 1e-5 for normal in normals))
        indices = [i for i, in self.read_accessor(primitive['indices'], '<I')]
        self.assertGreaterEqual(min(indices), 0)
        self.assertLess(max(indices), len(positions))

    def test_seeded_geometry_matches_the_committed_source_mesh(self):
        import build_lagazuoi_landscape as landscape
        # Avoid expanding millions of vertices and indices into Python objects.
        class PackedTriples:
            def __init__(self, data):
                self.data = data

            def __getitem__(self, index):
                return struct.unpack_from("<3f", self.data, 12 * index)

        from array import array
        ground = []
        for mesh in self.document['meshes'][:-1]:
            source = mesh['primitives'][0]
            attributes = source['attributes']
            positions = PackedTriples(self.accessor_bytes(attributes['POSITION'], '<3f'))
            bounds = self.document['accessors'][attributes['POSITION']]
            positions.bounds = (*bounds['min'][::2], *bounds['max'][::2])
            normals = PackedTriples(self.accessor_bytes(attributes['NORMAL'], '<3f'))
            indices = array('I')
            indices.frombytes(self.accessor_bytes(source['indices'], '<I'))
            if sys.byteorder != 'little':
                indices.byteswap()
            ground.append((positions, normals, indices))
        heights = landscape.read_patch(landscape.load_region())
        details, swatches = landscape.place_details(heights)
        bindings = json.loads((ROOT / 'authoring/trail.runtime.json').read_text())
        origin = next(e['scene']['position'] for e in self.world['entities'] if e['id'] == bindings['playable_terrain'])
        regenerated = vegetation.add_vegetation(ground, heights, details, swatches, landscape.sample_height, origin)
        self.assertEqual(json.loads(json.dumps(regenerated)), self.manifest)
        positions = self.read_accessor(self.document['meshes'][-1]['primitives'][0]['attributes']['POSITION'], '<3f')
        self.assertEqual(len(positions), len(details[0]))
        for index in range(0, len(positions), 311):
            for expected, actual in zip(details[0][index], positions[index]):
                self.assertAlmostEqual(expected, actual, delta=0.0003)

    def test_empty_eligible_dem_is_a_named_failure(self):
        with self.assertRaisesRegex(ValueError, 'No eligible western valley slope'):
            vegetation.woodland_candidates([])


if __name__ == '__main__':
    unittest.main()
