# Lagazuoi terrain

The trail World uses one [TINITALY 1.1](https://doi.org/10.13127/tinitaly/1.1) elevation grid at 10 m spacing across the full 18 × 18 km landscape, including the playable summit. [Attribution and changes](LICENSE.txt)

## Survey and placement

The 1,801 × 1,801 grid starts at the northwest sample centre (721725, 5166085) m in WGS 84 / UTM zone 32N (EPSG:32632). Columns run east and rows run south.

The mesh origin is (730725, 5157085) m at 2,282 m elevation. The ground entity has translation `(34, −464, −41)` m. This places the route’s World origin at (730691, 5157126) m and elevation 2,746 m, keeping the refuge, actors, assisted step, and onward markers in one gameplay frame.

The route is fictional. The generator grades a bed about 18 cm below the approach and onward decks, with one extra grid cell for interpolation and an 8 m shoulder. The raised short step retains its own platform. Each of the 81 tiles has a full-resolution Static Collider.

## Detail and coverage

To fit the decks and place small rocks and grasses, the generator interpolates the same survey at 1 m intervals within 120 m of the centre along each axis. The connecting rings sample at 2 m out to 140 m and 5 m out to 160 m. They return to the survey spacing of 10 m out to 1,000 m. Subdivision adds no measured detail.

The generator preserves every 10 m grid point in the 80 surrounding 2 × 2 km tiles. Each tile has 201 × 201 vertices. Neighbours duplicate their common edge with identical positions and normals. The World binds the tiles as children of the summit at local zero, in the order recorded by `terrain_tiles` in `trail.runtime.json`.

Ludus selects an index range for each regular tile from the camera distance and viewport height. The interiors use 10, 20 or 40 m steps. All borders remain at 10 m and the irregular summit retains its full mesh. Collision always uses the original triangles.

The ground has 3,335,689 vertices including shared borders and 6,606,416 triangles. One 1,801 × 1,801 winter texture maps each survey sample to a texel centre at a constant horizontal scale. The generator derives colour from altitude, slope, aspect and local concavity on the original grid. The summit has less fine detail than the former LiDAR patch. Near-vertical faces can still stretch the overhead projection.

## Rebuild and check

The committed `lagazuoi-region.f32le.zlib` contains only the TINITALY grid, stored as row-major little-endian Float32 elevations in metres. To recreate it, install NumPy and Rasterio and run `python3 authoring/lagazuoi_region.py TINITALY.tif` with the original 1,801 × 1,801 UTM 32N crop. The script checks its SHA-256 digest. The old 1 m raster and summit colour patch are historical assets and are unused by the generator and the World.

For a normal rebuild use Python with NumPy and run `python3 authoring/build_lagazuoi_landscape.py` from the game root. [Recook the landscape](Lagazuoi%20surroundings.md#winter-valley-woodland-and-alpine-dressing-12) with the pinned SDK. Match ground and decoration by mesh name. Commit the glTF, five external buffers, placement manifest, World, catalog and referenced objects together.

Build the game and run `ctest --preset ludus-local-macos-clang-development --output-on-failure`. The summit test checks every ungraded vertex against the single survey and checks uniform texture coordinates across the mesh. It then lowers the mesh by 2 m in a temporary World, checks that both the rendered sample and the player move down by 2 m, and confirms that removing Static Collider fails to load. The trail test checks the perimeter, walking boundary, route choices and arrival.

## Legacy 10 m crop

The following assets reproduce the previous heightmap for comparison. Keep them out of the active trail World.

A 600 × 600 m terrain patch centred between Rifugio Lagazuoi and the upper cable car station. The PNG contains 61 × 61 elevation samples at 10 m spacing, in 16-bit grayscale. The accompanying Float32 GeoTIFF preserves the source samples and georeferencing for GIS work.

### Import the legacy heightmap in Ludus

In a default World, choose **Add World Preset → Add Terrain… → Import → Choose Heightmap…** and select `lagazuoi-600m.png`.

| Field | Value |
| --- | --- |
| Width | 150 m |
| Depth | 150 m |
| Base elevation | 0 m |
| Relief | 121.25 m |
| Flip X / Flip Z | Off / Off |
| Carve rivers | Off |

Click **Create Terrain**. In **Properties → Transform**, set **Scale** to **4, 4, 4** and apply. This gives the terrain a 600 × 600 m world footprint with its original vertical scale. The Terrain panel limits unscaled width and depth to 256 m and local elevation to ±128 m. Add **Static Collider** to walk the terrain with **Explore as Player**.

With the terrain entity at the origin, positive X follows grid east, positive Z follows grid south, and world Y is elevation in metres minus 2,282. The refuge is approximately at X −28 m, Z +4 m. The Expo building at the upper station is approximately at X +21 m, Z −8 m.

### Legacy source and conversion

Tarquini, S., Isola, I., Favalli, M., Battistini, A., & Dotta, G. (2023). *TINITALY, a digital elevation model of Italy with a 10 meters cell size* (Version 1.1). Istituto Nazionale di Geofisica e Vulcanologia (INGV). [Dataset DOI](https://doi.org/10.13127/tinitaly/1.1) · [Source tile `w51570_s10`](https://tinitality.pi.ingv.it/data_1.1/w51570_s10/w51570_s10.zip) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

The crop copies source samples without resampling. Its northwest and southeast sample centres in WGS 84 / UTM zone 32N (EPSG:32632) are (730425, 5157385) and (731025, 5156785). The GeoTIFF bounds extend 5 m beyond the outer sample centres. Sample elevations run from 2,282.771 to 2,766.826 m. The PNG maps code 0 to 2,282 m and 65,535 to 2,767 m.

Landmark coordinates were used to position the crop. [Rifugio Lagazuoi location](https://mapcarta.com/W200336118) · [Lagazuoi Expo brochure](https://lagazuoi.it/Pdf18/brochure-LagazuoiEXPODolomiti-E.pdf)
