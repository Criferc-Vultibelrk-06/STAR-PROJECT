# Volcanic tableland art pass

This pass reworks the volcanic tableland family in the miniature exhibit from PR #4 (`codex/volcanic-impact-terrain`, `d88eb3e`). It answers the review of #4 against the "First prototype: visual acceptance" section of `Docs/TerrainGroups.md` (brief branch `claude/terrain-group-brief`, `6972389`). The change covers landform profiles, variant parameters and material weights in `TerrainGroups.*`. Chunk sampling, LOD and collision are unchanged.

## What changed

| Review finding on #4 | Now |
| --- | --- |
| Rounded-square plan shape on every table | Seeded star-shaped outlines with six harmonics and up to two embayments per table |
| One smooth 40–50° scarp, no slope break | Piecewise cliff, bench, talus and apron section. Cliffs are 70° on Meridian and 82° on Cinder, over 33° and 35° talus with a sharp break at the cliff foot |
| Benches inside the crown, about 6° | Two or three benches on the scarp face, one per flow unit, with a thicker caprock tier on top |
| Meridian edge a rounded hump | Crown stays flat to the rim; corner rounding is a fraction of each tier's height |
| Crown 56% rock; cliff dark only from shading | Material weights follow slope and the scarp band. Meridian crowns are 95% dust, Cinder crowns 62% dark rock |
| No butte, no plateau-and-outlier grouping | New `Butte` variant; each plateau site carries its own detached mesa and butte |

Before (PR #4) and after, with the same cameras and lights. The exhibit mesh is unchanged at 96 cells per cube face.

![Matched mesa, before and after](Images/TablelandArtPass/MatchedMesa.jpg)

![Plateau edge with detached mesa and butte, before and after](Images/TablelandArtPass/PlateauLayout.jpg)

![Exhibit globes, before and after](Images/TablelandArtPass/Globe.jpg)

## Sampling the cliffs need

At 96 cells per face, one exhibit cell spans up to 307 m of authored terrain. The new benches and cliffs are far narrower than that, so the exhibit mesh aliases them: cliff tops zigzag, and cliff and bench vertex colours alternate. The same sites rebuilt locally at 384 cells per face show the shapes. That build is a reference only; `CellsPerFace` stays 96 in this branch.

![Matched mesa at 384 cells per face](Images/TablelandArtPass/MatchedMesa384.jpg)

![Plateau layout at 384 cells per face](Images/TablelandArtPass/PlateauLayout384.jpg)

Even 384 cells per face (up to about 77 m at feature scale) is still too coarse for the cliffs. `TerrainGroups::ScarpExtent(Region, Body)` returns, in authored metres:
- the narrowest bench;
- the narrowest cliff run, meaning the horizontal width of one cliff tier;
- the widest rim-to-cliff-foot band.

`StarProject.Prototype.TerrainGroups.Sampling` logs these values over every tableland site:

| Body | Narrowest bench | Narrowest cliff run | Widest cliff band |
| --- | ---: | ---: | ---: |
| Meridian | 16.8 m | 10.5 m | 475 m |
| Cinder | 9.1 m | 3.2 m | 255 m |

The band widths include pass 2's deepest gullies (see below); cliff runs and bench widths are unchanged by them.

For the sampler:
- **Benches:** to keep every bench, place at least two samples across it. That means spacing no wider than about 8 m on Meridian scarps and about 4.5 m on Cinder.
- **Cliffs:** a cliff tier keeps its angle only with a row of samples on its face, so spacing must be no wider than the cliff run: about 10 m on Meridian, 3 m on Cinder. Coarser spacing turns a cliff into a slope of roughly 45° or less.
- **Where to refine:** only within the cliff band. Crowns, talus and plains are smooth at the exhibit's current spacing.
- **Texturing:** cliffs at 70–82° stretch any top-down texture, so the full-scale V3 view will need triplanar mapping or rock meshes on the cliff band.

## Parameters

All lengths are authored metres. The exhibit miniaturises each feature uniformly, as in #4.

**Variants** (`Catalog`). The variant draw is unchanged: one draw per site from the site seed, now split by cumulative share. Sites that drew Plateau or Impact keep their variant. Former mesa draws of .8 and above become buttes.

| Variant | Nominal site size | Share | Tables |
| --- | ---: | ---: | --- |
| Plateau | 9,000 m | .5 | Table radius .5 × half-size, centred −.25 × half-size along strike, irregularity .24, two embayments. The scarp faces +strike; behind it, a dip slope over .3 × half-size. Detached mesa at (.62, −.25) × half-size, radius .085, irregularity .22, one embayment. Butte at (.6, .4) × half-size |
| Mesa | 3,950 m | .3 | Radius .4 × half-size, irregularity .22, two embayments |
| Butte | 2,000 m | .2 | Top radius .31 × relief, clamped to 50–300 m, irregularity .1, no embayments |

Relief is unchanged from #4: 155–317 m × 1.6 on Meridian (248–507 m), and × 1 on Cinder.

**Scarp section** (`BuildSection`). Each table rolls two benches (55%) or three (45%). Each tier takes a seeded share of .8–1.2, and the top tier carries 1.25× more (caprock). Benches dip 3° and are .7–1.3 × the tier above them, × the body's bench scale, × 1.2 for plateaus or .55 for buttes. A matched site keeps the same tier count, proportions and outline on both bodies.

| Body style | Meridian | Cinder |
| --- | ---: | ---: |
| Cliff angle | 70° | 82° |
| Talus angle | 33° | 35° |
| Relief under talus | 36% | 20% |
| Corner rounding (× tier height) | .28 | .04 |
| Bench scale | 1.15 | .80 |
| Apron | 680 m | 320 m |
| Rock weight: crown / plain / talus / scarp band | .05 / .10 / .50 / .75 | .62 / .18 / .85 / .30 (pass 2; was .90) |

**Materials** (`TablelandMaterials`). Rock weight rises with slope from 14° to 30° up to the talus value, then from 38° to 55° to full rock. Flat ground takes the crown or plain value by height. The whole rim-to-cliff-foot band is raised to the scarp-band value, so a bench narrower than one sample still reads as part of the rock face. Meridian keeps about a quarter of its benches dusted.

## Pass 2: rim breakup and Cinder bench weight

Two issues showed at real scale in the material preview (PR #8): Cinder's benches vanished in shade, and every scarp had plane cliff walls over a ruler-straight cliff foot. Both are fixed with the smallest profile and weight changes that would do it.

**Cinder benches.** The scarp-band rock floor drops from .90 to .30 on Cinder. That floor was a workaround for the coarse exhibit mesh; it also made every Cinder bench 90% dark rock, the same as the cliffs. Cliffs stay full rock by slope, crowns keep their .62 dark rock, and with PR #8's Cinder instance the benches now take red scoria.

**Rim breakup** (`Prototype/ScarpBreakup.h`, applied in `Table()` to each table's outward distance, keyed by angle round the table):

| Component | Along the rim | Across the scarp |
| --- | --- | --- |
| Meander | smooth, about 350 m long, ±8% of the rim-to-cliff-foot band | whole scarp and talus; fades across the apron |
| Buttresses | faceted (piecewise linear), two octaves about 22 m and 47 m apart, standing out 4-9 m | cliffs only; fades over the upper half of the talus |
| Gullies | one site per ~150 m of rim, under half cut; V-shaped, 12-72 m wide, 5-35% of the band deep, small ones commonest | deepest in the caprock, stepping down across each bench to 30% below the lowest cliff, then fading across the talus and upper apron as a chute |

The offset is constant across every cliff, so cliff heights and runs keep their authored values and bench heights stay level. It changes only across benches (which widen where a gully cuts the tier above back further than the tier below) and across the talus and apron. Gully depth is capped at .4 × bench width ÷ the per-bench step, so every bench surface still descends outward. All values derive from the table's section seed, so a matched site gets the same rim on both bodies.

`ScarpExtent` now adds 70% of the deepest possible gully to the rim-to-foot band (Meridian 381 → 475 m, Cinder 205 → 255 m). The narrowest bench and cliff run are unchanged.

Standalone preview of the matched mesa at real scale (PR #8's `AVolcanicMaterialPreview`, which uses the same `ScarpBreakup.h`), before and after, under identical lighting:

![Rim breakup, before and after](Images/TablelandArtPass/RimBreakupPreview.jpg)

![Shaded scarp, before and after](Images/TablelandArtPass/RimBreakupShade.jpg)

The exhibit globes in this branch are not re-captured: at their 96-cell density the new gullies (12-72 m) and buttresses are smaller than one exhibit cell, so only the full-scale scene can judge them.

## Reproduce

1. Build the editor in this branch. A clean unity build of `main`, and therefore of #4 and this branch, needs the `SurveyPort`/`SurveySettlement` name fix from `1bdb6df` (route PR #2). These captures were made with that fix applied locally and not committed, to keep this branch independent of the route PRs.
2. Capture from the worktree:

```powershell
$env:TERRAIN_CAPTURE_SET = "After"
& "$EngineRoot/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" "$PWD/StarProject.uproject" /Engine/Maps/Entry -RenderOffscreen -Unattended -NoSound '-EnablePlugins=PythonScriptPlugin,EditorScriptingUtilities' "-ExecutePythonScript=$PWD/Tools/CaptureTerrainGroups.py"
```

The script writes the Globe, Tableland (site 0, the matched mesa) and Layout (site 3, a plateau on both bodies) views for both bodies under `Saved/TerrainGroupCaptures/<set>`. For the "before" set, check out `d88eb3e`'s `TerrainGroups.*` and capture with the same script. For the 384 reference, temporarily set `ATerrainGroupSphere::CellsPerFace` to 384.

## Checks

On UE 5.8.4, Win64 Development Editor, `StarProject.Prototype.TerrainGroups` passes:
- **Sampling** now checks each tableland site on a section walked outward in 2 m steps:
  - the crown equals the authored relief;
  - at least two benches sit between cliffs steeper than 45°;
  - a cliff steeper than 60°;
  - at least 20 m of 26–40° talus directly below the last cliff;
  - plateaus: a graded back under 30°;
  - buttes: a top narrower than their height.

  It also requires all five variants on both exhibit globes. The family counts, the boundary and junction checks, and the matched-mesa relief ratio (1.6) are unchanged.
- **LandingContact** is unchanged and passes: trace error 0.0002 cm or less, and every probe settled at 12.000–12.001 cm clearance.

Not checked here: any full-scale view (V1–V6), rock scatter, texture tiling and cost. These need the sampler work above and placement on Meridian's real surface.
