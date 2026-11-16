# Lagazuoi surroundings

`lagazuoi-surroundings-18km.glb` is a static landscape mesh spanning 18 × 18 km around the upper Lagazuoi station. It covers the Falzarego and Valparola passes, Scotoni and the approach to Armentarola, and the terrain around Conturines, the Tofane, and Cinque Torri. [Lagazuoi panorama](https://lagazuoi.it/EN/Discover-Elements-of-the-landscape-page38-The-panorama) · [Winter map](https://lagazuoi.it/Pdf20/web_SkitourLagazuoi.pdf)

## Placement

- Preview it with **World → Import scene…** in an editor World. The mesh is already in metres. Use unit scale and zero rotation.
- The central 600 × 600 m opening fits [the upper-station heightmap](Lagazuoi%20terrain.md). Give the GLB the same position as the central terrain. The origin is UTM zone 32N easting 730725, northing 5157085. Positive X is grid east, positive Z is grid south, and Y is metres above the shared 2,282 m datum.
- The trail World places the surrounding landscape at `(28, −464.8, 2.6)` m, the same origin as the playable heightmap. **Run** draws it as indexed scenery with a 14 km far plane. The playable heightmap, trail decks, ledge, and hut supply collision.

## Geometry and source

The ground mesh uses 10 m samples up to 900 m from the origin along the X or Z axes, 30 m samples out to 2.7 km, and 90 m samples out to 9 km. The transitions have matching vertices along their shared edges. The inside edge uses the 16-bit elevation codes of `lagazuoi-600m.png`. The outer mesh uses native DEM samples. A full Ludus glTF cook retained all 96,440 vertices and 188,960 triangles with zero warnings and no dropped geometry.

The trail World imports `lagazuoi-winter-environment.glb`. To rebuild this source GLB, run `python3 authoring/build_lagazuoi_landscape.py` from the project root. It reads the original DEM mesh, the World height samples, and `lagazuoi-patch-albedo.png`, the exported editor terrain color at the authored 114 m local snow line. The bake matches the normals at the join, extends the editor color into the first 60 m of the surrounding landscape, and paints snow, exposed rock, and lower-elevation vegetation using altitude and slope. The snow and vegetation distributions are authored approximations. Rock and grass placements are kept clear of the playable route corridor. [Lagazuoi natural environment](https://lagazuoi.it/EN/Discover-Elements-of-the-landscape-page2-Nature)

Terrain data from Tarquini, S., Isola, I., Favalli, M., Battistini, A., & Dotta, G. (2023). *TINITALY, a digital elevation model of Italy with a 10 meters cell size* (Version 1.1). Istituto Nazionale di Geofisica e Vulcanologia (INGV). Cropped and converted to a triangulated mesh. [Dataset DOI](https://doi.org/10.13127/tinitaly/1.1) · [North tile](https://tinitaly.pi.ingv.it/data_1.1/w51570_s10/w51570_s10.zip) · [South tile](https://tinitaly.pi.ingv.it/data_1.1/w51070_s10/w51070_s10.zip) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)
