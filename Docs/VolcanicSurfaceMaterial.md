# Volcanic surface material

One reusable terrain material, `/Game/Survey/Volcanic/M_VolcanicSurface`, with two instances for the same volcanic landform:
- **`MI_VolcanicSurface_Meridian`:** dusty ochre crowns and benches, dark basalt cliffs, and dusty talus at the cliff foot.
- **`MI_VolcanicSurface_Cinder`:** darker, glassier exposed rock over red scoria, with a shorter, sharper talus transition.

The visual baseline is the tableland art pass (PR #6, `Docs/TablelandArtPass.md`).

**Evidence status: preview evidence.** No full-scale scene combining #6 and #7 existed when this was tested; Codex owns that integration. The views below come from a standalone, real-scale cliff-and-talus preview (`AVolcanicMaterialPreview`). They are not captures of the production terrain or of #7's `VolcanicFieldScene`.

## Tested revision

| | |
| --- | --- |
| Branch base | `main` at `c9d04d2` |
| Engine | UE 5.8.4, CL 58902052, Win64 Development Editor, D3D12 SM5 offscreen (Intel Arc) |
| Build | clean unity build of this branch, with `1bdb6df` (route PR #2's name-clash fix for `main`) applied locally and not committed |
| Shader | 532 pixel-shader instructions, 7 samplers, 12 texture samples per pixel (3 layers × 3 projections, one extra rock sample for the planar debug blend, 2 macro samples) |

## Matched views

Both bodies use the same mesa footprint, cameras, sun (28° elevation), sky and fixed exposure. Each body's section follows PR #6's matched-mesa values: 434 m relief on Meridian, 271 m on Cinder, two benches, and the art pass's angles and talus shares.

![Overview](Images/VolcanicSurfaceMaterial/Overview.jpg)

![Cliff-to-talus break](Images/VolcanicSurfaceMaterial/CliffTalus.jpg)

![Shaded scarp and bench readability](Images/VolcanicSurfaceMaterial/ShadeBenches.jpg)

![Triplanar vs planar projection on the caprock cliff](Images/VolcanicSurfaceMaterial/Projection.jpg)

![Terrain weights vs slope-only mode](Images/VolcanicSurfaceMaterial/WeightsVsSlope.jpg)

What the views show:
- **Overview:** colour zoning follows the landform on both bodies. Meridian: ochre crown and apron, dark cliff tiers, dusty talus band. Cinder: dark crown and cliffs over red scoria, with a narrower talus.
- **Cliff to talus:** the break is sharp on both bodies. Columnar jointing stands upright on the cliff. Angular rubble covers the talus, with dust (Meridian) or scoria (Cinder) in the gaps between blocks.
- **Shade:** on Meridian, the dusted benches read clearly as light ledges between the dark tiers. On Cinder they barely separate from the cliffs. PR #6's weights mark Cinder benches as 90% rock, so they take the same dark basalt; only the glassy highlights on their edges show. See "Findings".
- **Projection:** with tangent-frame triplanar projection, the columns stay vertical and keep the same physical size on every cliff. Forcing top-down projection (`Mode.y = 1`, debug only) smears them into vertical streaks. The difference is clearest on Cinder.
- **Slope-only mode** (`Mode.x = 0`) is for meshes whose vertex colour isn't terrain weights. It matches the weighted look, except that rock on flat crowns (Cinder) needs the weights.

## Material inputs

| Input | Source | Meaning |
| --- | --- | --- |
| Vertex colour RGB | mesh | Terrain material weights, i.e. `TerrainGroups::FMaterialWeights`: **R** exposed rock, **G** surface cover, **B** ejecta |
| Vertex normal | mesh | Slope and projection weights. Tangents aren't needed; the material writes a world-space normal |
| `TileOrigin` | parameter | A world point near the site. Texture coordinates are centimetres from it, so tiling stays precise on a 1,500 km planet. Defaults to the Meridian port, (150,000,000, 0, 0) cm. Precision is about 0.06 cm within 10 km of it |
| `PlanetCenter` | parameter | Gives the local vertical. Defaults to the world origin (the survey world and #7's origin-centred scene) |
| `SideRock`, `TopRock`, `Talus`, `Cover` | textures | RGBA tiles: colour gain, normal XY, roughness. Meridian's cover is `T_VolcanicDust`; Cinder's is `T_VolcanicScoria` |
| `Tiles` | parameter | Metres per tile: rock, talus, cover, macro variation |
| `Slopes` | parameter | Degrees: talus start, talus full, cliff start, cliff full |
| `Blend` | parameter | Bench-dust threshold, crevice fill on talus, height-blend depth, normal strength |
| `Mode` | parameter | x: use the vertex weights (1) or slope only (0). y: planar debug |
| `RockTint`, `RockTint2`, `TalusTint`, `CoverTint`, `CoverTint2`, `EjectaTint`, `Rough` | parameters | Linear base colours (macro variation blends each pair), and roughness offsets for rock, talus and cover |

How the layers are chosen (`Tools/SurfaceShaders/Volcanic.ush`):
- **Projection:** every layer is sampled in a tangent frame built from `PlanetCenter`. Side projections keep the texture's V axis on the local vertical, so columns stand upright on any cliff.
- **Rock exposure:** the rock weight decides how much rock is exposed. Slope then splits it:
  - cliff, above `Slopes.z`/`.w`;
  - talus, between `Slopes.x` and `.y`;
  - rock on flats, only where the weight exceeds the bench-dust threshold. That's why Meridian's benches and crowns stay dusted.
- **Talus fill:** dust or scoria fills the talus crevices.
- **Transitions:** the layers meet with a height blend.

| Instance | Tiles (m) | Slopes (°) | Blend | Rock / talus / cover tints (linear) | Roughness offset |
| --- | --- | --- | --- | --- | --- |
| Meridian | 6, 4, 3, macro 90 | 18, 30, 42, 55 | .8, .55, .3, 1 | (.045, .04, .037)–(.075, .063, .054) / (.27, .2, .14) / (.61, .365, .15)–(.5, .3, .13) | 0, 0, +.02 |
| Cinder | 6, 4, 2.5, macro 70 | 26, 31, 45, 52 | .45, .2, .12, 1.25 | (.03, .027, .03)–(.055, .04, .038) / (.075, .045, .04) / (.37, .095, .044)–(.25, .065, .035) | −.3, −.1, 0 |

The cover colours are PR #6's body cover colours. The Cinder rock's roughness offset gives the young flows their glassy sheen.

## Texture scale and sources

![Source tiles](Images/VolcanicSurfaceMaterial/Tiles.jpg)

All five tiles are **original**, generated by `Tools/VolcanicSurfaces/Generate.py` (numpy and Pillow) from seed 140301. No third-party images, scans or downloads are involved, and they can be regenerated at any time. Each is a seamless 1024² tile at a fixed physical size:

| Tile | Size | Content |
| --- | ---: | --- |
| `BasaltSide` | 6 m | Columns 0.3–1.2 m wide, each with two facets and wandering edges. Open cross joints of 5–8 cm, block tones and weathering streaks |
| `BasaltTop` | 6 m | Polygonal column tops of about 0.7 m, with cracked rims |
| `Rubble` | 4 m | Angular blocks of 0.2–0.9 m with tilted faces, gaps and pebbles |
| `Dust` | 3 m | Wind ripples about 0.15 m apart, with grit |
| `Scoria` | 2.5 m | Clinker lumps riddled with vesicles |

Each pixel is 2.4–5.9 mm. Fine normals fade where a pixel covers more than 4–25% of a tile, and two macro samples (70–90 m and 0.37× that) break up repetition at distance. Tiling wasn't checked at 500 m on full-scale terrain.

## Attaching the instances to the full-scale scene (Codex)

1. Assign the body's instance to the terrain sections. In `AVolcanicFieldScene` that's `NearField`, `FarField` and the parent tile, which currently take `Tile->GetMaterial(0)`. Use `MI_VolcanicSurface_Meridian` on Meridian and `MI_VolcanicSurface_Cinder` on Cinder.
2. **Weights:**
   - **Option a (preferred):** write `FMaterialWeights` into the vertex colour as linear **R** exposed rock, **G** surface cover, **B** ejecta. Today the scene writes a colour lerp (`VolcanicFieldScene.cpp` ~157–160) and blends it with the native tile colours.
   - **Option b (until then):** use a child instance, or a dynamic instance, with `Mode = (0, 0, 0, 0)` for slope-only mode. Native tiles without weights also need this.
3. Leave `PlanetCenter` at the origin for #7's scene. Set `TileOrigin` to a point within about 10 km of the group. The default port origin is 10.9 km from the group, so precision there is about 0.07 cm, which is acceptable.
4. **Mesh requirements:** smooth vertex normals across cliff edges. No UVs or tangents are needed.
5. Rebuild the assets with `Tools/BuildVolcanicSurfaceMaterial.py` (after `Generate.py`) in the full editor. Capture with `Tools/CaptureVolcanicMaterial.py` on `/Engine/Maps/Entry`. PNGs go to `Saved/VolcanicMaterialCaptures`.

## Findings

For PR #6 (landform profiles and weights; art side):
- **Cinder benches don't read in shade.** Cinder band rock weight is .9, crowns .62. Raising the Cinder instance's bench-dust threshold (`Blend.x`) to about .75 would let scoria settle on the benches. It would also turn Cinder crowns to scoria, unless the band weight drops below the crown weight in #6.
- **The art-pass section is geometrically regular** at real scale: plane cliff walls and a straight cliff-to-talus line. The material can't hide this in the overview. Gullies, buttresses or tier-height variation along the scarp would help; that's landform work for #6, not material work.

For Codex (integration): no geometry or mesh issue was found in Codex's terrain, because #7's scene was not run with these materials. The one integration requirement is the vertex-colour contract above: #7 currently writes colours, not weights.

Preview only: comb-like aliasing at the preview mesa's rounded corners comes from the preview grid, which isn't aligned to the corner arcs. It isn't terrain geometry.

## Capture setup notes

- **Sun:** a single 10 lux sun with 5 km cascaded shadows.
- **Sky:** a shadowless hemisphere of five directional lights, giving about 18% of the sun on level ground and 4–7% on cliffs. The `SkyLight` proved unreliable in offscreen scene captures, so these lights stand in for it.
- **Exposure:** manual, fixed for both bodies. Shade views are exposed 2 EV brighter, the same for both.
- **Rendering path:** Lumen is replaced by the standard path inside the captures.

None of these settings are saved into a level or into the material assets.
