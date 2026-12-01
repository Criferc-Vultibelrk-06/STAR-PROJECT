# Sampling steep volcanic scarps

The original Cinder close-up showed triangular teeth along the lit front edge of site 0. These two Unreal captures use the same PR #4 mesa, seed 1403, radius, light rig and camera. Only the surface triangulation changes. The rounded outline comes from the shared art fixture.

| PR #4 grid, 96 cells per cube edge | Local refinement, up to 384 cells per cube edge |
| --- | --- |
| ![Coarse scarp with triangular highlights](Images/TerrainSampling/CinderScarpCoarse.png) | ![Refined scarp with a continuous highlight](Images/TerrainSampling/CinderScarpRefined.png) |

## Where the error occurred

The test follows the half-relief contour of the +Y face mesa. It casts bearings at one-degree intervals from the site's Across axis toward Along, on the 160 m exhibit. Of the 360 bearings, 331 had a measurable crossing dominated by this mesa. The reference is the continuous PR #4 profile. The measured values are horizontal contour displacement on the exhibit, in centimetres.

| Cinder site 0 | 96-cell grid | Refined |
| --- | ---: | ---: |
| RMS contour displacement | 33.2252 cm | 1.3386 cm |
| Worst displacement | 113.3721 cm at 247° | 3.8851 cm |
| Globe triangles | 110,592 | 680,954 |

A uniform 384-cell globe would use 1,769,472 triangles. The adaptive globe used 61.5% fewer. Each cell compares the authored radial height at its four edge midpoints and diagonal midpoint with linear interpolation. An error above 0.008% of exhibit radius triggers subdivision, up to two levels beyond the 96-cell grid. This is a local error estimate. The contour test independently measures the resulting surface.

The cube faces use integer lattice keys that represent the same body-space point on either face. A coarse cell includes the edge vertices of its finer neighbour. Area-weighted normals use triangles on both sides. Each component passes one index buffer to the renderer and Chaos. The seed, region eligibility and family weights are inputs to the height sampler, independent of tessellation.

The Cinder audit paired all 1,021,431 edges with opposite winding. It found 113,084 shared edges between different detail levels, including 649 on a cube-face boundary. At the two tested depth transitions, the largest Chaos-to-rendered-facet distances were 0.00020 cm within one face and 0.00005 cm across adjacent faces. Character capsules retained walking-floor contact on both miniature bodies. These miniature tests exercise spatial changes of detail on a fixed globe.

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

The ship starts airborne at (27,400 E, 3,800 N), 3,000 m above local ground, facing the marked mesa crown. It uses the normal flight, touchdown, disembark and boarding controls. The test pilot keeps its waypoint in memory and disables journal persistence. For the apron traversal, land on the eastern plain near (30,004 E, 15,350 N) and walk west to the scarp foot at (29,278 E, 15,350 N).

Run `StarProject.Prototype.TerrainGroups.FullScaleTraversal` in editor automation to reproduce the instrumented approach and ground checks. Both the interactive launch and the automation stage the pilot at known coordinates. They test contact on this site. Fresh-profile route completion requires a separate run of the route integration.

The fixture retains the PR #4 shapes and material weights. It has no new columnar jointing, authored rock scatter, or dedicated butte art. The field uses a single replaced native cell and two prebuilt detail levels. These checks do not establish streaming costs for multiple groups or eliminate geometric change at every possible point during an LOD switch.

## Measured traversal

The Win64 Development Editor terrain suite ran on source `7dbc4b0f76137927755c32a1bb53d46668527e71` with the isolated unity fix `1bdb6df8a2fcb6f8baca3ae0f15fcf42989caabf`. The verified test tree was `1d4a41c8092c2d084108c7789b4e90e31ef1e56e`. All four terrain tests passed on UE 5.8.4 CL 58902052. The editor logged one HTTP connectivity timeout during the miniature landing test. The full-scale traversal recorded zero warnings.

| Check | Result |
| --- | --- |
| Independent seed regeneration | All 55,298 shared Cinder vertices retained their sampled positions and colours. All 24 region IDs were observed with zero ID or family changes. |
| Full-scale cell perimeter | All four edges had exactly two incident triangles at each LOD, with the group enabled, disabled and re-enabled after construction. |
| Flown approach | 11.72 km from staged airborne start. Across six crown, scarp and apron probes, the largest change between far and near surface was 0.236 m. |
| Ship touchdown | Descents from 70.30 m on the crown and 70.35 m on the outer apron. Exit and reboard succeeded at both sites. |
| Skid contact with the visible facet | Crown signed gaps in cm: +0.203, +0.215, −0.250, −0.226. Apron: +0.393, +0.417, −0.471, −0.453. Positive values are clearance and negative values are penetration. Absolute collider-to-facet error was at most 0.0045 cm at these eight probes. |
| Pilot walking across the transition | 731.11 m from plain to cliff foot. Added relief rose from 0.000 m to 68.187 m. Every input step retained floor support. Across 34 independent visible-triangle probes, the largest collision discrepancy was 0.0008 cm. |

The ship skid checks use the lower faces of the four ship components. The walking test uses the production pilot controller and compares its eye height to the active Chaos collider. The 2 cm contact criterion measures the collider against the *drawn triangle* at each position. The 0.236 m LOD measurement compares *two different triangulations* at the same six directions and measures a different source of error. A visible pop remains possible at the detail switch.

## Claude's art pass

[PR #6 at f90f55f](https://github.com/zhanbo1208/STAR-PROJECT/pull/6/commits/f90f55fa7484b6219fcc4a53da9f23e1d3252cdd) adds seeded embayments, bench and talus profiles, a distinct butte and grouped remnants. Its measurements put the narrowest bench at 16.8 m on Meridian and 9.1 m on Cinder. The shortest cliff runs are 10.5 m and 3.2 m respectively. The 384-cell Cinder reference still shows striping along steep faces. The contour measurements above apply to the original PR #4 fixture. Preserving the art pass's individual cliff angles requires directly measuring the local samples against those narrower bands.

When combining these sibling branches, retain both `ScarpExtent` and `VolcanicHeightMeters` in `TerrainGroups.h`. The art pass attaches detached remnants to its plateau profile. The test field also explicitly places two detached forms, so combining the profiles requires reviewing the layout and repeating the crown, apron and camera checks.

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

V1 changed by +0.006 ms (+0.02%) and three draws. V2 changed by +1.382 ms (+5.29%) and six fewer draws. The V2 group fills much more of the frame. These whole-frame counts include any change in visible scene content. Run-to-run times varied, and these measurements cover one adapter and one group. [All 768 measured frames](Images/TerrainSampling/MeridianFrames.csv)

Run from the project root with a built Development Editor. The opt-in benchmark writes four PNGs and eight CSV files to a new directory under `Saved/VolcanicFieldViews`. Each run records its output directory in the automation log.

```powershell
& "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/StarProject.uproject" `
  '/Engine/Maps/Entry?game=/Script/Engine.GameModeBase' -game -RenderOffscreen -d3d11 `
  -windowed -ResX=1280 -ResY=720 -ForceRes -NoVSync -Unattended -NoSound `
  '-ExecCmds=Automation RunTests TerrainLab.Meridian.FixedViews' '-TestExit=Automation Test Queue Empty'
```
