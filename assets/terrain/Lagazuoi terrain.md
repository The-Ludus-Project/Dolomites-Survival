# Lagazuoi terrain

The trail World uses about 3.22 km² of available coverage from the Italian environment ministry’s [Area Dolomitica LiDAR terrain model](https://www.dati.gov.it/node/view-dataset/dataset?id=1fcd2d08-995d-44c4-8392-5593f1bea895). [MASE source](https://sim.mase.gov.it/pst/) · [Attribution and changes](LICENSE.txt)

## Survey and placement

The source is a mosaic of Contratto 145 tiles 8903, 8904, 9264 and 9265. Bilinear reprojection from EPSG:4326 to WGS 84 / UTM zone 32N (EPSG:32632) produced the original central 601 × 601 samples at 1 m spacing. The northwest sample is (730425, 5157385) m. Columns run east and rows run south. The file `lagazuoi-1m.f32le.zlib` holds these ungraded elevations as zlib-compressed, row-major, little-endian 32-bit floats in metres. The intermediate GeoTIFF had SHA-256 `8126c57478a3e40fafe99eb3eed8d070286fcea87b92c6deaa182f8552578162`.

The mesh origin is (730725, 5157085) m at 2,282 m elevation. The ground entity has translation `(34, −464, −41)` m. This places the route’s World origin at (730691, 5157126) m and elevation 2,746 m, keeping the refuge, actors, assisted step, and onward markers in one gameplay frame.

The route is fictional. The generator grades a bed about 18 cm below the approach and onward decks, with one extra grid cell for interpolation and an 8 m shoulder. The raised short step retains its own platform. Grading changes 3,287 of 361,201 elevations. The remaining samples keep the survey heights. The ground has one Static Collider across the full 18 km square.

## Detail and coverage

The working grid blends the available 1 m survey into TINITALY near the irregular coverage limits, including gaps. The central 600 m keeps the original samples and grading. Mesh spacing is 1 m through 360 m from the centre along each axis, then 2 m to 620 m, 4 m to 960 m, 6 m to 1,440 m and 10 m to 1,480 m.

Beyond that boundary the generator starts with 80 m squares and splits triangles where their linear midpoint misses the 10 m survey. The split threshold ranges from 1.4 m near the join to 5.25 m in the distance. It controls refinement, without guaranteeing a maximum error across the triangle. A split propagates to both sides of each shared edge. This puts more vertices on broken ridges and fewer on gentle slopes. The mesh stays fixed as the camera moves.

One normal field and one 2,048 × 2,048 winter texture span 1,338,144 vertices and 2,675,003 triangles. The colour bake samples both surveys before mesh simplification. Slope, aspect and local concavity affect exposed limestone, gullies and snow. A smooth mapping allocates roughly 1 m per texel at the centre and 13 m at the outer edge along each axis. Near-vertical faces still stretch this overhead projection. Seeded colour variation suggests limestone bedding on steep slopes and does not affect the measured heights or collision. The outer survey cannot resolve features below its 10 m spacing.

## Rebuild and check

The committed `lagazuoi-region.f32le.zlib` stores two row-major Float32 grids in little-endian order. The 1,801 × 1,801 TINITALY grid comes first, then the 2,881 × 2,881 MASE grid with −9999 marking missing data. To regenerate those samples, install NumPy and Rasterio and run `python3 authoring/lagazuoi_region.py MASE.zip TINITALY.tif` with the original four-tile archive and the 1,801 × 1,801 UTM 32N regional raster at 10 m spacing. The script checks both input hashes.

For a normal rebuild use Python with NumPy and run `python3 authoring/build_lagazuoi_landscape.py` from the game root. [Recook the landscape](Lagazuoi%20surroundings.md#winter-valley-woodland-and-alpine-dressing-12) with the pinned SDK. Match ground and decoration by mesh name. Commit the GLB, placement manifest, World, catalog and referenced objects together.

Build the game and run `ctest --preset ludus-local-macos-clang-development --output-on-failure`. The summit test lowers the mesh by 2 m in a temporary World, checks that both the rendered sample and the player move down by 2 m, and confirms that removing Static Collider fails to load. The trail test checks the perimeter, walking boundary, route choices and arrival.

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
