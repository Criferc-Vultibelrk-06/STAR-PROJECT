# Full-scale Meridian volcanic terrain validation

## Result

Local combined revision `667289940ccea4dbc90dad8a2f6c3db55dbf8716`, UE 5.8.4 CL 58902052, Win64 Development Editor. The rendered game-mode runs used D3D11 on Intel Arc graphics. The landing and walking controls ran in the isolated Meridian field scene. The near/far mesh, exterior lighting and native ground matched the final camera replays. The prior builds left the full-scale material, moving LOD and multiple-group measurements open. The final combined build passes the isolated Meridian volcanic milestone. All 12 automation results passed across the six runs, and the full-resolution fixed and moving captures were reviewed. Four warnings came from a background connectivity probe. The working revision is local. Release packaging, production map integration and a planet-wide performance target are outside this validation.

| Source | Exact revision |
|---|---|
| Upstream main | `4eb38b3085ed0875466db2e297349d8d3f8a1cee` |
| [PR #6](https://github.com/zhanbo1208/STAR-PROJECT/pull/6) · terrain profiles | `f90f55fa7484b6219fcc4a53da9f23e1d3252cdd` |
| [PR #7](https://github.com/zhanbo1208/STAR-PROJECT/pull/7) · full-scale field | `cf21d05db6894e40472ed3e54025525847c6c75d` |
| [PR #8](https://github.com/zhanbo1208/STAR-PROJECT/pull/8) · Claude’s surface assets | `f4e4f06d6e6c0a99e17cfc15b915aa583792350f` |
| [Visual acceptance brief](https://github.com/Criferc-Vultibelrk-06/STAR-PROJECT/blob/69723890f61e830e126c8695058101aed02edad1/Docs/TerrainGroups.md) | `69723890f61e830e126c8695058101aed02edad1` |

No production map, save migration or route changes were included in this experiment. The final source module was built at `5f73ae0218ac47c3205879ff4837e7cddd4d74a3`. Later changes affect only prototype materials and their generators. Every final run below loaded the module with SHA-256 `1E22257AD4E63302646C6DC7D4B367C13DFB330B28954BD7F8504234F2831698` alongside the assets from the final revision. All 16 donor files match the author’s Git blobs and LFS payloads. The fixture derives two graphs for its volcanic and blended triangles. Successful build · [Asset hashes](FinalArtHashes.csv) · [Material coordination](https://github.com/zhanbo1208/STAR-PROJECT/pull/8#issuecomment-7308780564)

| Check | Passed | Warnings | Evidence |
|---|---:|---:|---|
| Terrain and contact | 7 | 4 | Report · Native log · Invocation |
| Pilot views | 1 | 0 | Report · Native log · Invocation |
| Moving approach and walk | 1 | 0 | Report · Native log · Invocation |
| Fixed views | 1 | 0 | Report · Native log · Invocation |
| Cliff-view cost | 1 | 0 | Report · Native log · Invocation |
| Three-group streaming | 1 | 0 | Report · Native log · Invocation |

## Surface, motion and contact

The miniature repeated its seeded mesa on Meridian and Cinder and passed collision checks across mixed detail levels and cube faces. The full-scale field uses three disjoint sets of triangle indices for the volcanic, native and blended materials. Rendering and collision use the same positions and faces. The widest measured material fade from 99% to 1% extends 599.91 m on the mesa and 359.93 m on the butte. The corrected near/far field generated 3,288,482 and 3,253,942 triangles. Across 47,081 radial probes the maximum LOD displacement was 0.00155 cm. Relative to the continuous authored relief, the high-detail radial surface error was 2.191 cm RMS and 29.187 cm at the worst probe. [Fixture measurements](Fixture-6672899/Summary.txt)

The ship descended about 70 m, landed on four skids, and the pilot exited and reboarded on both the crown and the apron. Maximum absolute skid-to-facet gaps were 0.846 cm and 1.848 cm respectively. The pilot walked 1,528.38 m from native ground to the cliff foot. The end slope was 32.98°, rising to 67.06° six metres inward. The greatest visible-facet versus collision difference across 70 walking checks was 0.0231 cm. Samples from 48 basalt blocks and 48 talus rocks had a 0.98–1.29 cm bedding depth.

The moving camera sampled 341 poses. At the same eye position on either side of the LOD change, 9 of 921,600 pixels changed by more than 8/255 in any channel and 0 changed by more than 32/255. The shaded cliff foot measured 0.134 pixels RMS and 0.922 pixels maximum over 480 columns at 1080p. The earlier maximum was 5.04 pixels. [Moving views](Motion-6672899/MotionContactSheet.jpg) · [Paired LOD frames](Motion-6672899/MotionComparison.json) · [Shaded toe trace](PilotStable-6672899/ShadeMetrics.json)

## Cliff, talus and fixed views

The prototype retains Claude’s 6 m basalt and 4 m rubble tiles, physical orientation and layer choices. At approach distances it varies the horizontal sampling position smoothly and partly attenuates detail. A matched control isolated the near-camera block pattern to the order of the coordinate calculation. Subtracting the local reference at large-world precision and then adding the camera-relative pixel position preserved the original curved joints. All eleven mip levels of the four 1024² textures were present. Substituting a larger uncompressed texture had left the steps visible. [Material A/B runs](MaterialExperiment/MaterialEvidence.md) · [Final 500 m material comparison](MaterialExperiment/FinalDistance-1to1.png) · [Final 6 m cliff comparison](MaterialExperiment/FinalV3-1to1.png)

[V1 · overview](Streaming/FixedViews-6672899-20261201-031652/Profile/Saved/VolcanicFieldViews/6B864875405BF3AE20F47090B63CD02D/V1-Group-0.png) · [Plateau, mesa and butte](Motion-6672899/Profile/Saved/VolcanicMotion/A49ED62041B3FD181904F6ADD47552FE/GroupLayout.png) · [V2-Approach-HUD](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V2-Approach-HUD.png) · [V3-CliffFoot](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V3-CliffFoot.png) · [V4-MesaTop-HUD](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V4-MesaTop-HUD.png) · [V4-Rim-HUD](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V4-Rim-HUD.png) · [V5-Boundary](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V5-Boundary.png) · [V5-ApronFade](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V5-ApronFade.png) · [V6-Shade](PilotStable-6672899/Profile/Saved/VolcanicPilotViews/10BDCE404CD6A143DD240AB318A1A2B2/V6-Shade.png)

The stock-ground comparison included 883 native-ground samples inside the replacement cell and 1,244 surrounding controls. Their median color residuals were 0.64 and 0.24 on a 0–255 scale. The corresponding 95th-percentile residuals were 1.32 and 0.56. [Stock-ground pixel control](Streaming/FixedViews-6672899-20261201-031652/Profile/Saved/VolcanicFieldViews/6B864875405BF3AE20F47090B63CD02D/V1-NativeComparison.json)

## Single-group frame time

1280 × 720, 65° horizontal field of view. Each 10 km or 500 m comparison used the same camera, with two 96-frame blocks per condition in reversed order.

| View | Terrain | Median, ms | P95, ms | Draw calls |
|---|---|---:|---:|---:|
| V1 | Base | 22.77 | 24.72 | 84 |
| V1 | Group | 28.30 | 30.24 | 108 |
| V2 | Base | 22.93 | 24.93 | 74 |
| V2 | Group | 30.83 | 32.86 | 91 |

[Paired frame data](Streaming/FixedViews-6672899-20261201-031652/fixed-summary.json) · [Host load](Streaming/FixedViews-6672899-20261201-031652/host-load-summary.json)

The separate 500 m comparison kept every terrain section and collision face present. It measured the stock shader and final field material with rock dressing hidden and visible. Hardware GPU values describe whole frames and are read asynchronously.

| Material and dressing | Median frame, ms | P95, ms | Median draws | Median primitives | Median whole-GPU, ms |
|---|---:|---:|---:|---:|---:|
| stock · rocks hidden | 30.13 | 32.92 | 72 | 6,586,134 | 30.14 |
| stock · rocks visible | 30.10 | 32.78 | 91 | 6,586,290 | 30.12 |
| final · rocks visible | 31.57 | 34.84 | 91 | 6,586,290 | 31.67 |
| final · rocks hidden | 30.72 | 32.99 | 72 | 6,586,134 | 30.64 |

At V2 the group raised median frame time by 34.5% in the stock-planet comparison. With the detailed terrain and rocks held fixed, the volcanic shader added 1.48 ms to whole frame time and 1.55 ms to GPU time. Even the stock shader on the detailed terrain took about 30.1 ms. The two rock layers added 19 draws. These measurements point to the dense nearby geometry as the largest observed contributor. [Cost breakdown](Streaming/V2SurfaceCost-6672899-20261201-031822/cost-summary.json) · [Host load](Streaming/V2SurfaceCost-6672899-20261201-031822/host-load-summary.json)

## Multiple groups at 36 km

The six passes used 0, 1, 3, 3, 1 and 0 groups. All three locations are on one Meridian. Their group geometry loads from disk, installs matched render and Chaos collision data, and restores native ground on departure. The 36 km tests can omit rock dressing beyond its 1.5 km visibility range. The overview covers the full high-detail footprint at each site with 202,226 triangles. Comparing all overlapping triangle pairs bounds the screen-space displacement to 0.2667 pixels over this flight.

| Groups | Matched frames | Median, ms | P95, ms | Median draws | Resident geometry, MiB | Peak moving frame, ms |
|---:|---:|---:|---:|---:|---:|---:|
| 0 | 160 | 23.86 | 26.84 | 210 | 0.00 | 191.1 |
| 1 | 160 | 23.37 | 26.29 | 238 | 17.53 | 180.9 |
| 3 | 160 | 25.16 | 26.89 | 294 | 52.59 | 197.9 |

All 16 loading, collision, unloading and native-ground restoration cycles completed. Each common window was fully resident. Three-group request-to-ready time was 265.89 ms at the 95th percentile. Installing an already prepared group took at most 0.67 ms on the game thread. The worst frame in each configuration had no volcanic group resident, no pending load and no recorded streaming operation. The cause of the long frames remains unresolved. The same workstation also recorded them in the empty control. During these measured passes, at least 3,453 MiB of system RAM was available and no competing Unreal or Python CPU use was observed. [All moving frames and events](Streaming/StreamingFlight-6672899-20261201-032004/streaming-summary.json) · [Worst-frame observations](Streaming/StreamingFlight-6672899-20261201-032004/slow-frame-load.json) · [Payload sizes and hashes](Streaming/StreamingFlight-6672899-20261201-032004/per-group-payloads.json) · [Per-pass performance](Streaming/StreamingFlight-6672899-20261201-032004/per-pass-performance.json) · [Host load](Streaming/StreamingFlight-6672899-20261201-032004/host-load-summary.json)

The earlier full-detail stress experiment on `e8b9dd3fe037a4a05733e7787b3912fd171b140d` used 845.7 MiB for three groups. Its matched medians were 24.23, 36.35 and 56.74 ms. The distant geometry was introduced in response. The ground approach still uses its detailed triangulation. [Earlier stress results](Streaming/RecoveredNative-20261201-020456/streaming-summary.json)

## Reproduction

Check out the local revision shown above on a Windows UE 5.8.4 workstation. Supply the matching editor executable and a fresh output directory per run. [Build script](../../BuildEditor.ps1) · [Test runner](../../Tools/TestVolcanicMilestone.ps1)

```powershell
.\BuildEditor.ps1 -EngineRoot 'C:/Program Files/Epic Games/UE_5.8'
$editor = '../Star-Systems-Integration/Build/UE/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
foreach ($check in 'Fixture','Pilot','Fixed','Motion','V2Cost','Streaming') {
    .\Tools\TestVolcanicMilestone.ps1 -Check $check -Editor $editor -Output "./Saved/Milestone/Rerun-$check"
}
```
