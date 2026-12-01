# Sampling steep volcanic scarps

The original Cinder close-up showed triangular teeth along the lit front edge of site 0. These two Unreal captures use the same PR #4 mesa, seed 1403, radius, light rig and camera. Only the surface triangulation changes. The rounded outline comes from the shared art fixture.

| PR #4 grid, 96 cells per cube edge | Local refinement, up to 768 cells per cube edge |
| --- | --- |
| ![Coarse scarp with triangular highlights](Images/TerrainSampling/CinderScarpCoarse.png) | ![Refined scarp with a continuous highlight](Images/TerrainSampling/CinderScarpRefined.png) |

## Where the error occurred

The test follows the half-relief contour of the +Y face mesa. It casts bearings at one-degree intervals from the site's Across axis toward Along, on the 160 m exhibit. Of the 360 bearings, 331 had a measurable crossing dominated by this mesa. The reference is the continuous PR #4 profile. The measured values are horizontal contour displacement on the exhibit, in centimetres.

| Cinder site 0 | 96-cell grid | Refined |
| --- | ---: | ---: |
| RMS contour displacement | 33.2252 cm | 0.6990 cm |
| Worst displacement | 113.3722 cm at 247° | 2.1563 cm |
| Globe triangles | 110,592 | 705,290 |

A uniform 384-cell globe would use 1,769,472 triangles. The adaptive globe used 60.1% fewer. Each cell compares the authored radial height at its four edge midpoints and diagonal midpoint with linear interpolation. An error above 0.008% of exhibit radius triggers subdivision, up to two ordinary levels beyond the 96-cell grid. At the 384-equivalent level, an exhibit cell with remaining error above four times that threshold can split once more to 768-equivalent spacing. A uniform 768-cell exhibit would require 7,077,888 triangles. The full-scale field uses its own two-level settings. This is a local error estimate. The contour test independently measures the resulting surface.

The cube faces use integer lattice keys that represent the same body-space point on either face. A coarse cell includes the edge vertices of its finer neighbour. Area-weighted normals use triangles on both sides. Each component passes one index buffer to the renderer and Chaos. The seed, region eligibility and family weights are inputs to the height sampler, independent of tessellation.

The Cinder audit paired all 1,057,935 edges with opposite winding. It found 122,277 shared edges between different detail levels, including 653 on a cube-face boundary. At the two tested depth transitions, the largest Chaos-to-rendered-facet distances were 0.00020 cm within one face and 0.00005 cm across adjacent faces. Character capsules retained walking-floor contact on both miniature bodies. These miniature tests exercise spatial changes of detail on a fixed globe.

## Reproduce the miniatures

1. Build the Win64 Development Editor with UE 5.8.4. The unmerged terrain stack requires the independent default-unity build fix from PR #2, commit `1bdb6df`.
2. Run `StarProject.Prototype.TerrainGroups` in the editor automation window. `AdaptiveSeams` reports the contour, triangle counts, edge audit and Chaos traces.
3. Set `$env:STAR_COMPARE_SCARP='1'` and use the [capture command](TerrainGroupPrototype.md#reproduce-in-ue-584). The two 1152 × 768 PNGs are written to `Saved/TerrainGroupCaptures`.

## Full-scale Meridian field

The isolated scene uses Meridian's 1,500 km reference radius and the same native terrain triangles that support the port and quarry. The group occupies a single cell on the +X cube face, at grid coordinates (95, 94). The table gives offsets in metres from the port tangent-plane origin, with east along world +Y and north along world +Z. Width is the profile's nominal diameter.

| Landform | East | North | Width | Relief |
| --- | ---: | ---: | ---: | ---: |
| Plateau | 22,500 m | 15,350 m | 5,100 m | 310 m |
| Mesa | 27,400 m | 15,350 m | 3,832.74 m | 434.08 m |
| Detached butte-sized remnant | 27,750 m | 12,900 m | 280 m | 105 m |

All three use the existing volcanic profile. The mesa carries the seed-1403 Meridian exhibit's site-0 dimensions and aspect ratio. The remnant reuses its mesa cross section at smaller dimensions. The group's height at an overlap is the largest positive displacement. The profiles use Meridian's 680 m apron parameter, and displacement also fades smoothly toward the boundary of the replaced cell.

Quarry 04's sample counter is at approximately (21,200 E, 1,350 N). The nearest point on the group's positive-relief footprint is on the south side of the plateau, approximately (21,012 E, 12,229 N), **10.88 km from the counter**. This is the distance to the edge of the continuous profile, including its apron. To reproduce it, trace the zero-height boundary of each clipped profile at 0.25° bearing intervals, then refine around the closest bearing. The entire replacement cell starts 10.47 km north of the counter. The scene uses the engine Entry map and leaves the authored Meridian map and its route assets untouched.

The field replaces two parent-cell triangles. An inset mesh and four triangle fans join to the original corner positions, with exactly one unsplit edge per side. Both detail levels reuse those four edges. The surrounding tile retains its fine native facets for the enabled/disabled comparison. Underlying height is the ray intersection with Meridian's existing facet. Where the displacement is zero, the field uses interpolated native vertex colours and the same regolith material as its neighbour.

Near detail starts at 192 × 192 cells and far detail starts at 96 × 96. Each may subdivide twice, using local midpoint tolerances of 20 cm and 100 cm respectively. The scene builds and cooks both meshes once. During approach it switches the visible component and its matching triangle collider within 3 km of a conservative bounding sphere around any form. Moving away switches back beyond 4 km. Within the field's footprint, an altitude below 300 m also selects near detail. The midpoint tolerances guide refinement. The traversal test independently compares the two triangulations at sampled locations.

### Launch and traverse the field

From the repository root, launch the Development Editor game using the isolated game mode.

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' (Resolve-Path .\StarProject.uproject).Path '/Engine/Maps/Entry?game=/Script/StarProject.VolcanicFieldMode' -game -windowed
```

The ship starts airborne at (27,400 E, 3,800 N), 3,000 m above local ground, facing the marked mesa crown. It uses the normal flight, touchdown, disembark and boarding controls. The test pilot keeps its waypoint in memory and disables journal persistence. For the PR #4 fixture, land on the eastern plain near (30,004 E, 15,350 N) and walk west to the scarp foot at (29,269 E, 15,350 N). The automation scans west from the native cell boundary, finds where the surface reaches 16% of crown relief, and walks to that height contour. This keeps the destination on the lower slope when an art revision changes the mesa's outline.

Run `StarProject.Prototype.TerrainGroups.FullScaleTraversal` in editor automation to reproduce the instrumented approach and ground checks. Both the interactive launch and the automation stage the pilot at known coordinates. They test contact on this site. Fresh-profile route completion requires a separate run of the route integration.

The fixture retains the PR #4 shapes and material weights. It has no new columnar jointing, authored rock scatter, or dedicated butte art. The field uses a single replaced native cell and two prebuilt detail levels. These checks do not establish streaming costs for multiple groups or eliminate geometric change at every possible point during an LOD switch.

## Measured traversal

The final implementation is `fd40d092d02f032c69170d858950254a9412e750`. With the isolated unity fix `1bdb6df8a2fcb6f8baca3ae0f15fcf42989caabf`, its Source tree is `f453da915a5b61771a53edbb25d4e9cca72a716f`. All four terrain tests and the separate five-view pilot run passed on UE 5.8.4 CL 58902052. LandingContact recorded one editor HTTP connectivity timeout. There were zero failed or skipped tests.

| Check | Result |
| --- | --- |
| Independent seed regeneration | All 55,298 shared Cinder vertices retained their sampled positions and colours. All 24 region IDs were observed with zero ID or family changes. |
| Full-scale cell perimeter | All four edges had exactly two incident triangles at each LOD, with the group enabled, disabled and re-enabled after construction. |
| Flown approach | 11.72 km from staged airborne start. Across six crown, scarp and apron probes, the largest change between far and near surface was 0.485 m. |
| Ship touchdown | Descents from 70.30 m on the crown and 70.35 m on the outer apron. Exit and reboard succeeded at both sites. |
| Skid contact with the visible facet | Crown signed gaps in cm: +0.203, +0.215, −0.250, −0.226. Apron: +0.393, +0.417, −0.471, −0.453. Positive values are clearance and negative values are penetration. Absolute collider-to-facet error was at most 0.0045 cm at these eight probes. |
| Pilot walking across the transition | 740.45 m from plain to cliff foot. Added relief rose from 0.000 m to 69.413 m. Every input step retained floor support. Across 35 independent visible-triangle probes, the largest collision discrepancy was 0.0008 cm. |

The ship skid checks use the lower faces of the four ship components. The walking test uses the production pilot controller and compares its eye height to the active Chaos collider. The 2 cm contact criterion measures the collider against the *drawn triangle* at each position. The 0.485 m LOD measurement compares *two different triangulations* at the same six directions and measures a different source of error. A visible pop remains possible at the detail switch.

## Claude's art pass

[PR #6 at f90f55f](https://github.com/zhanbo1208/STAR-PROJECT/pull/6/commits/f90f55fa7484b6219fcc4a53da9f23e1d3252cdd) adds seeded embayments, bench and talus profiles, a distinct butte and grouped remnants. Its measurements put the narrowest bench at 16.8 m on Meridian and 9.1 m on Cinder. The shortest cliff runs are 10.5 m and 3.2 m respectively. The 384-cell Cinder reference still shows striping along steep faces. The contour measurements above apply to the original PR #4 fixture. Preserving the art pass's individual cliff angles requires directly measuring the local samples against those narrower bands.

To reproduce the compatibility checkout, merge PR #6 into the terrain branch in a disposable worktree, then apply the unity fix. In the single header conflict, retain both `ScarpExtent` and `VolcanicHeightMeters` in `TerrainGroups.h`. The art pass attaches detached remnants to its plateau profile. The test field also explicitly places two detached forms, so combining the profiles requires reviewing the layout and checking the camera framing. The following test run repeats crown and apron contact on the combined source.

In a disposable merge with the PR #6 art, the original two-level refinement reduced Cinder site 0 contour RMS from 38.0476 to 26.7296 cm. This missed the test's required twofold improvement. Allowing one additional split in cells that exceed four times the ordinary tolerance reduced RMS to **10.5389 cm** across **360/360** bearings. The maximum fell from 112.3863 cm to 31.5230 cm. The art exhibit used 577,412 triangles with the extra level, versus 467,486 with two levels. All 866,118 edges paired correctly, including 475 mixed-detail joins on cube-face seams. The 55,298 shared directions preserved all 24 region IDs and families.

| PR #6 art at the coarse setting | PR #6 art with final local refinement |
| --- | --- |
| ![Rounded cliff and triangular shadow teeth on coarse Cinder](Images/TerrainSampling/ArtCinderScarpCoarse.png) | ![Three distinct bands on the same Cinder scarp after local refinement](Images/TerrainSampling/ArtCinderScarpRefined.png) |

On the matched art captures, three horizontal bands follow the front of the refined mesa. The upper edge still shows small teeth and the cliffs show repeated bright and dark triangular facets. The smallest cells on this exhibit can still span about 38 authored metres, compared with the shortest 3.2 m Cinder cliff run. The measured contour improvement and seam results cover the outline and mesh continuity. Individual narrow cliff tiers still need finer sampling.

The complete compatibility build included the terrain source `0aa35c1eb3cfa373ad4871c5d25edd90887c8ef5`, PR #6 `f90f55fa7484b6219fcc4a53da9f23e1d3252cdd` and the isolated unity fix `1bdb6df8a2fcb6f8baca3ae0f15fcf42989caabf`. Retaining both header declarations yielded the tested Source tree `12fdf5f3b305b0eb5ee54c728b8b49dd4dedda58`. All four native tests passed. The profile-based endpoint follows the outer 16%-of-crown contour, so the newly shaped mesa gets a different physical walk. The pilot covered 1,402.10 m, gained 69.337 m of relief and maintained contact. Across 64 visible-triangle probes, the maximum collider discrepancy was 0.0127 cm. The maximum absolute skid gaps were 0.250 cm on the crown and 0.536 cm on the apron. At six sites the far/near surfaces differed by at most 0.083 m. These controls exercise the new art geometry. The full-scale pilot pictures below use the original fixture.

## Fixed views and rendering cost

Each row is an A/B pair from the same camera and sun on Meridian. V1 looks at the southern mesa scarp from 10 km out and 3 km above the native plain. V2 is 500 m from the same scarp at half the mesa's 434.08 m relief. The reference point is at (27,400 E, 13,804.75 N). The V1 group shows the detached remnant in front of the broader landforms. At V2 the fixture presents a rounded ochre face. Distinct dark benches do not read in this view.

| View | Original Meridian terrain | Group enabled |
| --- | --- | --- |
| V1 overview | ![Native terrain from 10 km](Images/TerrainSampling/MeridianV1Base.png) | ![Full-scale volcanic group seen from 10 km](Images/TerrainSampling/MeridianV1Group.png) |
| V2 approach | ![Native terrain from 500 m](Images/TerrainSampling/MeridianV2Base.png) | ![Southern mesa scarp from 500 m](Images/TerrainSampling/MeridianV2Group.png) |

Same Win64 Development Editor in standalone game mode, Intel Core Ultra 5 125H, Intel Arc Graphics, D3D11, 1280 × 720, 65° horizontal field of view, VSync off. The HUD is hidden for both benchmark conditions. Each camera used the sequence base, group, group, base, with 48 warm-up frames and 96 measured frames per block. Frame time is the game's frame delta and draw calls are whole-frame RHI counts. The table pools the two blocks per condition (192 frames). The 95th percentile uses nearest rank. Both field LODs are already built in both conditions; startup, cooking, memory and streaming costs are outside this comparison.

| View | Group | Median frame | 95th percentile | Median draw calls |
| --- | --- | ---: | ---: | ---: |
| V1 | Off | 26.761 ms | 29.239 ms | 79 |
| V1 | On | 26.767 ms | 29.062 ms | 82 |
| V2 | Off | 26.126 ms | 28.557 ms | 69 |
| V2 | On | 27.509 ms | 29.692 ms | 63 |

This comparison used terrain implementation `7dbc4b0f76137927755c32a1bb53d46668527e71` with unity fix `1bdb6df`. V1 changed by +0.006 ms (+0.02%) and three draws. V2 changed by +1.382 ms (+5.29%) and six fewer draws. The V2 group fills much more of the frame. These whole-frame counts include any change in visible scene content. Run-to-run times varied, and these measurements cover one adapter and one group. [All 768 measured frames](Images/TerrainSampling/MeridianFrames.csv)

A repeat on terrain source `0aa35c1` passed and reproduced all four median draw counts and ranges. The time blocks overlapped an independent GPU capture, so only the isolated run above is used for frame times. At both enabled-group views, the 99th-percentile maximum pixel-channel difference between runs was 2/255.

Run from the project root with a built Development Editor. The opt-in benchmark writes four PNGs and eight CSV files to a new directory under `Saved/VolcanicFieldViews`. Each run records its output directory in the automation log.

```powershell
$EngineRoot = 'C:\Program Files\Epic Games\UE_5.8'  # Set this to your UE 5.8.4 installation.
& "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/StarProject.uproject" `
  '/Engine/Maps/Entry?game=/Script/Engine.GameModeBase' -game -RenderOffscreen -d3d11 `
  -windowed -ResX=1280 -ResY=720 -ForceRes -NoVSync -Unattended -NoSound `
  '-ExecCmds=Automation RunTests TerrainLab.Meridian.FixedViews' '-TestExit=Automation Test Queue Empty'
```

## Views from the pilot

The opt-in `TerrainLab.Meridian.PilotViews` test uses the actual field pilot, ship and survey HUD in the isolated field game mode. Each still is 1920 × 1080. The camera positions are staged to reproduce the views. V4 uses the normal descent, disembark and walking controls after staging the starting altitude. The game measured touchdown before the pilot pressed E and walked until the parked ship was 13.05 m away.

| View | What the frame shows |
| --- | --- |
| [V2 southern approach, HUD](Images/TerrainSampling/V2-Approach-HUD.png) | At 500 m from the scarp the eye is 217.04 m above the native terrain reference. The HUD datum is +0.20 km (203.63 m) and clearance is 189.36 m AGL. The mesa face fills most of the frame. The original profile's benches do not read as separate dark bands. |
| [V3 cliff foot](Images/TerrainSampling/V3-CliffFoot.png) | The pilot is 1.75 m above the ground and looks upslope. The current surface lacks columns and cliff-foot rock dressing. |
| [V4 mesa crown, HUD](Images/TerrainSampling/V4-MesaTop-HUD.png) | The pilot is on foot at 1.75 m AGL with the parked ship in silhouette. The backlighting and absence of a clear skid shadow limit visual judgement of contact. See the independent four-skid measurements above. |
| [V5 apron from the plain](Images/TerrainSampling/V5-Boundary.png) | The camera faces the group from the native-height end of the walk. The contact test covers the crossing continuously. Broad horizontal bands and stretched foreground texture remain visible. |
| [V6 shaded approach](Images/TerrainSampling/V6-Shade.png) | Across the northwestern scarp at the same 217.04 m height above its native terrain reference (201.45 m datum, 177.32 m AGL), the sampled profile normal points away from the star (dot product −0.085, versus +0.659 at V2). The face is dark with a sunlit rim; individual benches are difficult to read. |

To reproduce, use the rendered command above with the map option `/Engine/Maps/Entry?game=/Script/StarProject.VolcanicFieldMode`, 1920 × 1080 and `Automation RunTests TerrainLab.Meridian.PilotViews`. The PNGs are under `Saved/VolcanicPilotViews` in the chosen user directory.

### Remaining full-scale checks

The pictures and measurements use the existing terrain material and the original art fixture. They leave the authored columns, rock scatter and clear separation of benches and talus for a further art pass. Repeat the six views for the new outlines, verify the grouping of detached forms and inspect a moving approach for visible LOD changes. The controlled V1/V2 timings cover one prebuilt group. Multi-group streaming and memory costs are unmeasured.

## Test record

The [native log extracts](TerrainSamplingResults.txt) include the seed and topology checks, signed skid measurements, both profile traversals, camera transforms and per-block timings.

The production map was also tested on the local integration `9863017617ad7a33467f59d8257186822687121b` (PR #1, PR #5 and this terrain source on the original base). Its Win64 Development Editor compiled with unity enabled. A separate D3D11 standalone run on `/Game/Survey/SurveySystem` passed all three `StarProject.Route.` tests without result warnings. An outdated VC++ redistributable diagnostic was present at editor startup. These automated route tests use staged player positions.
## Compatibility with the new upstream main

During validation main advanced from `c9d04d294149d355e43fb32733973f8203e9cc5e` to `2288ac53d0401711da74b3184b3bd4a88ff758c6`. The new base adds a different city layout, basin clouds and a ship with a visible cockpit, a walkable cabin and procedural landing skids. It sets `bUseUnity = false` for the project module. The clean Development Editor build on this main therefore uses per-file compilation and needs no cherry-pick of the older unity fix. The original fixture frames and GPU timings describe the earlier lighting and vessel.
The resolved Source tree of final terrain implementation `fd40d092d02f032c69170d858950254a9412e750` and current main is `46467180a43ec81b0baab5944732effe68e330bd`. The local validation revision was `c25986823bd8571bb25a3cf60fdf616eee3520d3`. Four native terrain tests, the pilot views and the fixed-view draw-count run passed. The first current-main test landed on the crown and found zero legacy static-mesh feet. The updated test locates the four actual sole faces in the procedural hull and computes an area-weighted center for each. The maximum skid-to-visible-triangle gap was 0.846 cm on the crown and 1.633 cm on the apron, both within 2 cm. The pilot exited and reboarded at both sites, then walked 737.46 m across the blend. Across 34 rendered-facet probes, the greatest collider discrepancy was 0.0008 cm.

The fixed-view fixture also uses the new cockpit seat and flight orientation on that base. The 5.350 m offset from the vessel origin is accounted for so the eye and the viewing direction match the intended camera. After landing, pressing E and walking, the V4 pilot was 13.106 m from the parked ship. The larger hull extends beyond the right and top of the original framing.

| Current-main cockpit on approach | Current-main pilot beside the landed ship |
| --- | --- |
| ![V2 cockpit and approaching scarp](Images/TerrainSampling/CurrentMain/V2-Approach-HUD.png) | ![V4 parked procedural vessel with ladder and skids](Images/TerrainSampling/CurrentMain/V4-MesaTop-HUD.png) |

Other current-main pilot views: [V3 cliff foot](Images/TerrainSampling/CurrentMain/V3-CliffFoot.png), [V5 apron](Images/TerrainSampling/CurrentMain/V5-Boundary.png), [V6 shaded cockpit approach](Images/TerrainSampling/CurrentMain/V6-Shade.png).
Under the new renderer the V1 median was **80 draws without the group and 83 with it**. V2 was **70 without and 64 with**. Both 96-frame blocks at each setting reproduced those medians. This is the isolated terrain scene with current-main lighting. A second editor and compiler work overlapped the run, so the comparison uses draw counts only. [All 768 draw samples](Images/TerrainSampling/CurrentMain/DrawCalls.csv)

| Current-main view | Group disabled | Group enabled |
| --- | --- | --- |
| V1 | [Native plain](Images/TerrainSampling/CurrentMain/V1Base.png) | [Volcanic group](Images/TerrainSampling/CurrentMain/V1Group.png) |
| V2 | [Native horizon](Images/TerrainSampling/CurrentMain/V2Base.png) | [Mesa scarp](Images/TerrainSampling/CurrentMain/V2Group.png) |