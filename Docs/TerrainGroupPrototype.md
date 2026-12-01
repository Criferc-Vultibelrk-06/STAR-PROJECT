# Volcanic tablelands and impact structures

Meridian and Cinder share a volcanic catalog. A mesa has an isolated, flat crown above two benches and a talus apron. A plateau has a broader crown, a graded back and a more pronounced scarp on one side. Meridian’s older basalt carries ochre dust, rounded edges and a longer apron. Cinder exposes darker rock and red scoria, with a sharper scarp and shorter apron. The adjacent impact family produces either a simple rimmed bowl or a complex crater with a terraced floor and a central peak. The scales and silhouettes follow [Claude’s terrain brief at c465e3](https://github.com/Criferc-Vultibelrk-06/STAR-PROJECT/blob/c465e3234302dc4f60bce8122427fb18fd335219/Docs/TerrainGroups.md).

| View | Meridian | Cinder |
| --- | --- | --- |
| Layout | ![Meridian exhibit globe](Images/TerrainGroups/MeridianGlobe.png) | ![Cinder exhibit globe](Images/TerrainGroups/CinderGlobe.png) |
| Shared mesa | ![Meridian mesa in dusty basalt](Images/TerrainGroups/MeridianTableland.png) | ![The same mesa in Cinder’s young flows](Images/TerrainGroups/CinderTableland.png) |

Each pair uses the same body-space landmark, camera direction, orthographic width in globe radii, and two directional lights. The lower pair shows site 0. Its seed, diameter and strike match on both bodies. Meridian scales its relief by 1.6 relative to Cinder. The exhibit globes have radii of 120 m and 160 m respectively. Each feature’s authored dimensions in metres are uniformly miniaturized in all three dimensions to make its section legible on the exhibit.

## Authoring a family

The [native model](../Source/StarProject/Prototype/TerrainGroups.cpp) contains the shared definitions, body styles, recipes and spherical sampler. Record the following when authoring a feature.

| Field | Meaning in this prototype |
| --- | --- |
| Family and variant | Choose volcanic plateau or mesa, or impact simple or complex crater. Shape variation stays within that chosen type. |
| Centre and strike | A double-precision unit direction in body space and an angle in radians about the local vertical. These determine the tangent axes used by the profile. |
| Size and relief | Record diameter in metres and a positive scarp-height or excavation-depth scale in metres. The profile determines the sign of the displacement. Volcanic variants retain their authored diameters across the pair. Craters use each body’s simple-to-complex transition diameter. |
| Seed and order | The body seed determines region placement. A site seed determines its variant, aspect and strike. Volcanic bedrock is order 0. Impact excavation removes older relief in the bowl and adds rim and ejecta relief over the surrounding surface at order 1. |
| Materials and rocks | Give exposed rock, cover and ejecta a color and surface response for each body. The prototype mixes these weights into linear RGB and roughness. For later rock dressing, identify suitable assets, target density and exclusion areas. Rock scattering is outside this prototype. |
| Body recipe | Set a relative site weight for each family. Zero excludes the family. The weights allocate region **counts**; surface area also depends on the site geometry. |

For rock dressing, the brief assigns `BeddedLedge` to volcanic benches and `BasaltBlock` and `Talus` to cliff feet. Density should fall across the apron as dust or scoria takes over. An impact rim calls for `BrokenSlab` and `BasaltBlock`, thinning to `Chip` across the ejecta blanket. For each such rule, provide its surface mask, density and falloff, size range and clearance exclusions. These are authoring inputs for a later scatter pass.

| Seed 1403, 24 sites per exhibit | Volcanic weight | Impact weight | Volcanic / impact sites | Volcanic apron | Crater transition diameter |
| --- | ---: | ---: | ---: | ---: | ---: |
| Meridian | 5 | 3 | 15 / 9 | 680 m | 13 km |
| Cinder | 6 | 2 | 18 / 6 | 320 m | 8 km |

## Surface and collision

Every sample begins with a normalized body-local direction. The sampler scores the same region sites from either side of a cube edge. Smooth, normalized weights combine the contributing profiles, including at three-region junctions. The actor samples each distinct cube vertex once, accumulates normals across face boundaries and submits the same indexed triangles to rendering and Chaos collision. A foot or landing probe between vertices therefore meets the rendered facet.

## Reproduce in UE 5.8.4

In an empty level, place **Terrain Group Sphere** and set **Planet Index** to 0 for Meridian or 1 for Cinder. Each cube face starts with 96 × 96 cells. **Refinement Levels** defaults to 2 and adds triangles locally around steep scarps. Set it to 0 to reproduce the original exhibit grid. Editing the preset rebuilds it. The exhibit uses its own material and can run without the production planet, port or quarry.

Run the automation filter `StarProject.Prototype.TerrainGroups`. **Sampling** regenerates the records and checks family eligibility, variants, the matched mesa and smooth boundary samples. **LandingContact** finds a mixed-family boundary that crosses two actual cube-face chunks. It checks the Chaos trace against the visible triangle on each side, lands a 12 cm radius probe on both, and drives a character capsule across the boundary with radial gravity and continuous walking-floor contact.

The measurements below come from the two original PR #4 tests on UE 5.8.4. The [sampling and contact report](TerrainSampling.md) covers the adaptive mesh and full-scale test scene. At site 0 the two bodies generated the same 3,832.74 m mesa. Its authored relief was 434.08 m on Meridian and 271.30 m on Cinder. Each of the four probes settled at 12.000 cm clearance from the triangle. Walking-floor support held for every input tick on both crossings.

| Exhibit | Faces and dominant families at crossing | Greatest trace-to-triangle error | Character travel |
| --- | --- | ---: | ---: |
| Meridian | Face 1 volcanic → face 3 impact | < 0.0001 cm | 75.7 cm over 32 ticks |
| Cinder | Face 0 impact → face 5 volcanic | 0.0002 cm | 105.7 cm over 44 ticks |

To capture the comparison in a disposable editor scene, launch the editor from this worktree:

```powershell
$EngineRoot = 'C:\Program Files\Epic Games\UE_5.8'  # Set this to your UE 5.8.4 installation.
& "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/StarProject.uproject" /Engine/Maps/Entry -RenderOffscreen -Unattended -NoSound '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' "-ExecutePythonScript=$PWD/Tools/CaptureTerrainGroups.py"
```

The [capture script](../Tools/CaptureTerrainGroups.py) writes the four PNGs under `Saved/TerrainGroupCaptures` and exits without saving the level. The exhibits exercise surface generation and contact. Streaming, full-scale planetary terrain and ship guidance use separate systems.
