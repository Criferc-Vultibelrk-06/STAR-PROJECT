# Terrain group prototype

Place **Terrain Group Sphere** in an empty scratch level. In Details, select **Planet Index** 0 or 1. Changing the index rebuilds the surface. To compare both at once, place two actors at least 32,000 cm apart and give them different indices. The actor needs no other survey actors. The production level does not instantiate it.

| Planet index | Seed | Radius | Folded ridge sites | Dune sites | Impact basin sites |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0 | 1403 | 120 m | 15 | 0 | 9 |
| 1 | 9551 | 160 m | 6 | 18 | 0 |

Planet 0 blends brown folded ridges into blue-grey impact basins. Planet 1 reuses the same ridge profile alongside ochre dunes. The landforms and colors are placeholders for Claude’s brief.

## How the sphere is built

A planet recipe supplies a seed, a radius in centimetres and one relative weight per catalog family. Both planets use 24 region sites. The sampler allocates the site counts from the weights and shuffles their assignments using the seed. Zero excludes a family. Weights describe counts of region sites, so the fraction of surface area covered by a family can vary.

Sites are distributed over the sphere and carry a local orientation, width, relief and shape. Each family has one height profile. Width and relief set its horizontal and vertical scale. The shape parameter changes the bend of a folded ridge, the asymmetry of a dune or the ellipticity of a basin. A variant keeps the family’s profile.

Sampling uses the dot product between a body-local direction and each site direction. Across a boundary, smooth weights mix the nearby profiles’ signed heights and colors. All competing sites participate where three regions meet. The choice of cube face has no role in region or family selection.

The test actor builds six mesh chunks, each with 48 × 48 quads. It samples the height once per distinct vertex, shares positions and normals at chunk edges, and enables collision on the same procedural triangles it renders. A landing between vertices touches the triangle plane, which can differ from a new evaluation of the continuous height function.

## Data for Claude’s family brief

| Field | What to supply |
| --- | --- |
| Family name and identifying shape | A name, a representative section or silhouette, and the features every variant should retain. For example, a basin needs a floor and a raised rim. |
| Horizontal dimensions | Typical width or wavelength and an acceptable range in metres. State whether width means crest-to-crest distance, rim radius or another measurement. |
| Vertical dimensions | Typical relief and an acceptable range in metres. Give signed displacement relative to the background surface, including depth for depressions. |
| Shape and orientation | Which feature may vary, its range, and whether direction matters. Examples include bend, slip-face asymmetry and basin axis ratio. |
| Appearance | A base color or material reference and how crests, floors or rims should read when meeting another family. The prototype takes a linear RGB tint. |
| Planet eligibility | Which planets can receive the family and their relative site weights. Include a seed for any layout the team wants to revisit. |

For example, the placeholder folded-ridge catalog entry uses width `0.42 × radius` and relief `0.065 × radius`. At a site, width is multiplied by 0.84–1.16 and relief by 0.78–1.22. Its shape parameter spans 0.75–1.25. These radius fractions make the small demonstrators readable. Supply physical dimensions for production-scale terrain.

The catalog, profiles and two sample recipes live in [TerrainGroups.cpp](../Source/StarProject/Prototype/TerrainGroups.cpp). The rendering and collision mesh is built in [TerrainGroupSphere.cpp](../Source/StarProject/Prototype/TerrainGroupSphere.cpp).

## Verification

Run the UE automation filter `StarProject.Prototype.TerrainGroups`. **Sampling** checks deterministic reconstruction, a changed seed, family counts, within-family variants, two- and three-region blends, and sampling across cube faces. **LandingContact** finds neighboring triangles on different chunks and in different families. On both planets it traces against the rendered triangle centroids and drops a 12 cm radius Chaos sphere onto each facet under a normal load. The probe checks terrain contact independently of the game’s ship, landing guidance and production map.

The UE 5.8.4 Win64 Development editor run measured the following on both sides of each seam. Dominant weight is the largest contribution from a single region.

| Planet and adjoining chunks | Families at the two triangle centres | Dominant weights | Largest trace error | Final probe-centre clearance |
| --- | --- | --- | ---: | ---: |
| 0 · faces 1 and 3 | Folded ridges / impact basins | 0.512 / 0.532 | 0.0000 cm at reported precision | 12.000 cm on both |
| 1 · faces 3 and 4 | Folded ridges / dunes | 0.511 / 0.511 | 0.0002 cm | 12.000 cm on both |
