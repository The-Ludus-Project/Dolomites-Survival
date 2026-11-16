# Lagazuoi terrain crop

A 600 × 600 m terrain patch centred between Rifugio Lagazuoi and the upper cable car station. The PNG contains 61 × 61 elevation samples at 10 m spacing, in 16-bit grayscale. The accompanying Float32 GeoTIFF preserves the source samples and georeferencing for GIS work.

## Import in Ludus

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

## Source and conversion

Tarquini, S., Isola, I., Favalli, M., Battistini, A., & Dotta, G. (2023). *TINITALY, a digital elevation model of Italy with a 10 meters cell size* (Version 1.1). Istituto Nazionale di Geofisica e Vulcanologia (INGV). [Dataset DOI](https://doi.org/10.13127/tinitaly/1.1) · [Source tile `w51570_s10`](https://tinitality.pi.ingv.it/data_1.1/w51570_s10/w51570_s10.zip) · [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)

The crop copies source samples without resampling. Its northwest and southeast sample centres in WGS 84 / UTM zone 32N (EPSG:32632) are (730425, 5157385) and (731025, 5156785). The GeoTIFF bounds extend 5 m beyond the outer sample centres. Sample elevations run from 2,282.771 to 2,766.826 m. The PNG maps code 0 to 2,282 m and 65,535 to 2,767 m.

Landmark coordinates were used to position the crop. [Rifugio Lagazuoi location](https://mapcarta.com/W200336118) · [Lagazuoi Expo brochure](https://lagazuoi.it/Pdf18/brochure-LagazuoiEXPODolomiti-E.pdf)
