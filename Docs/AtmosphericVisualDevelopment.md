# Meridian atmospheric visual development

Round owner: Claude Code (visual direction, rendering, player-facing presentation).
Authoritative atmosphere physics, weather, clocks, frames and integration: Codex.

## 1. Starting point and scope

| Item | Value |
| --- | --- |
| Upstream `main` at start | `4aee13c` (Cook volcanic material presets…), same as the commit named in the brief |
| Branch | `claude/meridian-atmospheric-visuals`, from `4aee13c` |
| Engine | UE 5.8.4, CL 58902052 (`Engine/Build/Build.version`), installed at `C:\Program Files\Epic Games\UE_5.8` |
| Machine used for every number below | Intel Core Ultra 5 125H, Intel Arc integrated graphics (driver 31.0.101.5522), 16 GB RAM, Windows 11 |
| Git LFS | `git lfs fsck` OK after checkout |

In scope: Meridian's cloud deck (shape, vertical profile, lighting, motion), cloud shadows, regional haze and dust, and the visual continuity from the ground to orbit. Out of scope, unchanged: the atmosphere model (`SurveyAtmosphereModel.*`), coordinates and body frames, journal and checkpoints, terrain, city, vessel, navigation, packaging.

### Overlapping work found at the start

Draft PR #9 (`Nagami-Reia:feature/planet-orbit-weather`, based on `4eb38b3`) rewrites `Tools/CreateBasinCloud.py` and `M_BasinCloud`, moves the Meridian cloud layer to −0.45…8 km as a dust volume, and edits `ASurveyPlanet::ConfigureAtmosphere`. It was not verified in UE when this round started. This branch does not touch `M_BasinCloud` or its script. The new material is a separate asset (`M_MeridianCloud`). `ConfigureAtmosphere` is unchanged, so the two branches do not collide in binary assets. They do conflict in intent: both decide what the Meridian cloud component renders. The project owner needs to choose one direction, or a merge order. See §11.

## 2. Previous assignment: Exchange → Quarry 04

All three agreed patches are **implemented but not merged**. Each was tested on this machine in editor `-game` mode (not packaged) when it was submitted:

| Patch | PR | State | Tests at submission |
| --- | --- | --- | --- |
| 1 · Quarry apron, `FSurveyLandingDeck`, contact-verified touchdown | [#2](https://github.com/zhanbo1208/STAR-PROJECT/pull/2) `86368c3` | open | `StarProject.` 18/18, incl. `Route.ExchangeToQuarry` |
| 2 · State-dependent route legs from `Exchange dispatch` | [#3](https://github.com/zhanbo1208/STAR-PROJECT/pull/3) `39b8b8e` | draft, stacked on #2 | 19/19, incl. `Route.DispatchLegs` |
| 3 · Street wayfinding, apron and counter presentation | [#5](https://github.com/zhanbo1208/STAR-PROJECT/pull/5) `4c77bfa` | draft, stacked on #2 and #3 | 20/20, incl. `Route.Wayfinding` |

Against today's `main` (`4aee13c`), each branch has exactly one textual conflict, in `Source/StarProject/Tests/SurveyAtmosphereVisual.cpp` (`git merge-tree`). Nothing else is missing. The remaining route work is to rebase the stack and re-run the route tests. It belongs on the route branches, not in this PR. Packaged-build and process-restart validation remain with Codex.

## 3. Baseline (before this round)

Source facts, from `4aee13c`:

- `M_BasinCloud` (built by `Tools/CreateBasinCloud.py`) is one Custom node. It uses three value-noise lookups (cell sizes about 31, 4.3 and 1.3 km), a single `smoothstep(.42,.68)` threshold, and a fixed extinction of 0.00072 m⁻¹. Its vertical envelope uses a hard-coded 1503 km radius over a 4 km layer, and its drift is a fixed `(-.008,.003,0) km/s × Time` in the material. It assumes a planet at the world origin, adds an emissive fill of `extinction × (0.13, 0.18, 0.24)`, and has `RayMarchVolumeShadow` off.
- `ASurveyPlanet::ConfigureAtmosphere` places the layer 3–7 km above datum. The renderer floor is 2 km below datum, so the renderer altitudes are 5 km and 4 km. Tracing goes to 340 km from layer entry, with view sample scale 1 and shadow sample scale 0.5.
- `ASurveyStar` casts cloud shadows over a 60 km extent at surface strength 0.72. The directional light is 12 lux. Auto exposure is off project-wide (`r.DefaultFeature.AutoExposure=False`). The level has no SkyLight, no height fog and no post-process volume.

Observed in the matched baseline frames (`Saved/AtmosphereViews/Before`, captured from this branch's capture test running against the unchanged material):

| View | Observation | Attributed to |
| --- | --- | --- |
| Basin ground, below the deck | Even, milky overcast. No individual clouds, no base, no gaps | Material: one threshold over low-contrast value noise, thin extinction |
| Inside the layer (5 km) | Uniform white. No local density change | Material |
| 30–150 km | Cloud field breaks into square, axis-aligned blocks | Material: trilinear value-noise lattice (`floor`-hashed cells) |
| 1,100 km | Same lattice. Curved colour streaks across the lower disc | Lattice: material. Streaks match the terrain vertex-colour band term `1+.09 sin(Height·.009+…)` in `ASurveyPlanet::BuildTerrain` (terrain, not atmosphere) |
| Cloud-shadow pair | "On" darkens the whole frame almost uniformly | Uniform deck: material |
| Low sun (development harness) | Warm forward scattering near the sun, plausible horizon colour | Native sky atmosphere. Works as is |

The basin floor itself renders very bright under the 62° sun. This shows in captures with the sky atmosphere and clouds turned off (`r.SkyAtmosphere 0`, `r.VolumetricCloud 0`), so the pale "veil" in the 30–40 km baseline frames is lit regolith, not cloud.

## 4. What changed

| Piece | Kind | Where |
| --- | --- | --- |
| Tileable 128³ cloud noise (Perlin-Worley + three Worley fBm octaves) | generator, editor-only atlas, volume texture | `Tools/CloudNoise/Generate.py` → `Saved/CloudNoise/CloudNoise.png` (not committed) → `T_CloudNoiseAtlas`, `VT_CloudNoise` |
| Cloud density, profile, erosion and ambient term | HLSL Custom node source | `Tools/SurfaceShaders/MeridianCloud.ush` |
| `M_MeridianCloud` volumetric cloud material | material, rebuilt from script | `Tools/CreateMeridianCloud.py` |
| `UAtmosphereVisualComponent`, `FAtmosphereVisualState`, presets, regional haze | C++ | `Source/StarProject/AtmosphereVisuals.{h,cpp}` |
| Hook: `ASurveyPlanet` owns the component | 3 lines in a shared file | `SurveyWorld.h` (one `UPROPERTY`, one forward declaration), `SurveyWorld.cpp` (`CreateDefaultSubobject` in the constructor) |
| Matched views, pilot ascent, configuration, presets, wind drift | automation tests | `Tests/AtmosphereViews.cpp`, `Tests/AtmosphereVisualConfig.cpp` |
| Capture runner, film analyser | tools | `Tools/CaptureAtmosphereViews.ps1`, `Tools/AnalyzeCloudFilm.py` |

`M_BasinCloud`, `CreateBasinCloud.py`, `ConfigureAtmosphere`, `SurveyAtmosphereModel.*`, the map and every other asset are untouched. The component swaps the cloud component's material for a dynamic instance of `M_MeridianCloud` in `BeginPlay`, and restores `M_BasinCloud` in `EndPlay`. If `M_MeridianCloud` cannot be loaded (for example, not cooked), it logs a warning and leaves `M_BasinCloud` in place.

### 4.1 Density field (`MeridianCloud.ush`)

All distances are kilometres in the planet's body frame.

1. **Planet-relative position.** The graph subtracts a `PlanetCenter` *double* vector parameter from the absolute (large-world) `WorldPosition` before scaling to km. The subtraction happens in LWC, so the result keeps full precision wherever the planet is placed. The `Body` quaternion then rotates the result into the body frame, so the clouds can stay fixed to a rotating planet. At the current origin-centred, non-rotating Meridian, both inputs are identity.
2. **Weather mask (planetary scale).** Domain-warped value noise is sampled on the datum sphere at 190 km, plus a 51 km regional term that evolves in place. Sampling at the datum, not at the sample altitude, means one column shares one mask value. Cloud bodies and their shadows therefore line up, and the 40 km to orbit views see the same banks as the ground. The mask feeds a *regional coverage*: `local = saturate(Coverage + (field − 0.5)·3.3)`. With the field's standard deviation of 0.12, that spans roughly ±0.4 around the global coverage, which gives large banks and open regions.
3. **Vertical profile.** A soft base (`BaseSoftnessKm`) and a top that varies with regional coverage and a cumuliform fraction: sheets stay low and thin, cumuliform regions use the full 3–7 km. The profile multiplies the coverage threshold, not the density, so cells round off at their tops and bases instead of being sliced.
4. **Cloud bodies.** The Perlin-Worley channel of `VT_CloudNoise` repeats every 13 km, advected by the wind offset. It is mixed 62/38 with the same channel at 2.9× scale (38 km), shifted up to ±9 km by the weather warp, then sharpened by the Worley cells and spread to about [0, 1]. Without the mix and warp, iteration 3 showed the 13 km tile as a regular "popcorn" grid from 140 km. A region with coverage *c* keeps roughly the densest fraction *c* of that noise (measured: 0.39 of the volume at c = 0.5). Thin regions therefore break into separate cells with clear air between them, rather than turning into thinner fog.
5. **Edge erosion.** Only where density is non-zero, a second texture lookup at 2.1 km, offset by the shape channels to break up the tiling, erodes edges. The erosion is wispy near the base and billowy near the top. `Star.Atmosphere.CloudView 0` skips it, which is the low-cost tier.
6. **Loading with height.** Density rises from 55% at the base to 100% in the upper part, so tops read as dense and bases as soft.
7. **Early exits.** Samples outside the layer, or where `local × profile < 0.003`, return before either texture is sampled. Clear sky costs only the ALU weather mask.

### 4.2 Lighting

`VolumetricAdvancedMaterialOutput` is configured as follows:
- **Phase function:** two-lobe Henyey-Greenstein, forward g = 0.62, back g = −0.22, blend 0.28. This gives silver edges toward the star and a lit sun-facing side.
- **Multiple scattering:** one approximation octave (contribution 0.5, occlusion 0.5, eccentricity 0.55). Two octaves measured the same cost (§7) but brightened the lit sides; one keeps more contrast.
- **Ground contribution:** off.
- **Ray-marched volume self-shadow:** off. Self-shadowing comes from the cloud shadow map, as in the baseline. With both on (iteration 4), the deck cost 20.5 ms on the reference iGPU against 4.4 ms for the baseline (§7).

Albedo is a slightly warm (0.93, 0.91, 0.875) "mineral-tinted condensate". The level has no SkyLight, so the shaded parts of the clouds would otherwise be black. The ambient term stands in for the sky: `extinction × albedo × CloudAmbientFraction × E★ × sky tint × lerp(0.3, 1, height-in-cloud) × day-side factor`. The default is 1.8% of the direct illuminance E★. For a sky about a third as bright as Earth's (Meridian's 30 kPa column), that is the order of the expected sky radiance. It is weighted toward cloud tops and fades on the night side. The baseline fill was a fixed bluish `extinction × (0.13, 0.18, 0.24)` at all times of day.

### 4.3 Motion

The wind offset is integrated on the CPU in double precision (`AtmosphereVisuals::WindDisplacementKm`), and the material only receives the accumulated displacement. Nothing in the material multiplies `Time`, so the pattern does not swim when the material clock wraps or loses precision. The wind vector is taken from `SurveyAtmosphere::Sample` (the existing, Codex-owned mean-wind closure) at 5 km and the viewer's latitude. Over the basin that is about E +0.8, N −1.9 m/s. The time step is the component's world tick, so this round adds no new clock and saves nothing. A slow `EvolutionPerHour` phase lets regional cells reorganise in place.

Limitation: one displacement moves the whole pattern rigidly. That is correct near the viewer. On the far side of the planet the same 3-D offset no longer matches the local wind. A real flow field needs advection, either a texture or a weather-grid lookup, from Codex's weather model (§10).

### 4.4 Cloud shadows

Shadows come from the engine's cloud shadow map of the same material, so they always match the cloud field and move with it. The component sets `CloudShadowOnSurfaceStrength` from the state: 0.62 by default, down from 0.72, so geology stays readable under full cover. It also sets `CloudShadowOnAtmosphereStrength` to 0.35 (engine default 1). At low sun the full-strength light-shaft shadow drew solid dark beams across the sky (`15_low_sun_above_tops`). The extent stays at 60 km. The component also sets the light's `CloudShadowMapResolutionScale` and `CloudShadowRaySampleCountScale` to 0.5. The shadow map evaluates the full cloud material for every texel and sample, and at engine defaults it cost 10.4 ms per frame on the reference iGPU (`ProfileGPU`, §7). `-CloudShadowFull` on the command line restores 1.0 for comparisons.

### 4.5 Aerial perspective at the atmosphere top (not changed)

When the camera climbs through the top of the sky atmosphere, about 200 km above the renderer floor, distant ground brightens and loses its orange tint within a few frames. The scripted ascent film shows this at frames 140–146 (§6). The engine switches from its in-atmosphere aerial-perspective LUT, which ends about 96 km from the camera, to the outside path. The same transition exists with the old material, and it is unrelated to the 40 km gameplay line.

I tried raising `AerialPespectiveViewDistanceScale` to 3. It shortened the transition, but it also hazed every long view inside the atmosphere: the 5–30 km frames lost most of their cloud and shadow contrast. I reverted it. A proper fix needs per-pixel aerial perspective, `r.SkyAtmosphere.AerialPerspectiveLUT.*` tuning in the shared engine config, or a different LUT depth. That is listed in §11.

### 4.6 Aerosol and regional haze

- **Planet-wide aerosol.** `AerosolExtinctionScale` multiplies the native sky atmosphere's Mie scattering and absorption *scales* that `ConfigureAtmosphere` derived from the authored dust optical depth. It changes only when the state changes, never with the player's position. Rayleigh, heights and the physical model are untouched, and the authored state restores the exact original values (tested).
- **Regional low haze.** Each `FAtmosphereHazeSite` is a runtime `LocalFogVolume` whose local Z is the site's vertical (no map edit). Its radial extinction, in m⁻¹, sets a Beer-Lambert horizontal visual range and falls to zero at the rim. Its height term confines the haze to an exponential layer of `HazeScaleHeightKm` above the terrain under the site. Defaults: the Impact Basin (150 km radius, weight 1) and the port valley (30 km, weight 0.4). In the authored state both are off.

## 5. Effect on the player

- **On foot in the basin:** separate cumulus with flat, soft bases and lit, rounded tops, and blue sky between them. The baseline showed a milky overcast.
- **Under the deck:** cloud shadows fall on the basin floor and move with the clouds.
- **Inside the layer:** visibility drops inside a cell and returns between cells. This comes from the extinction field itself; there is no screen overlay.
- **Above the tops:** a broken deck with its shadows on the ground.
- **30 km to orbit:** banks and open regions on a scale of hundreds of km. The same field is visible from the ground (§4.1).
- **Low sun:** backlit silhouettes and silver edges toward the star, plus front-lit, shaded cells.

Coverage over Meridian Port is lower than over the basin; that is regional variation, not a bug.

The presets are rendering states for review:
- **Clear:** few clouds, cleaner air.
- **Haze:** basin depth reduced, far rim soft.
- **Dust:** visual range about 13 km at the floor, warm tint, sky still blue overhead.
- **Overcast:** near-complete cover.

## 6. Visual evidence (actual UE 5.8.4 frames)

All frames are 1280×720 from the editor binary in `-game` mode on the machine in §1. Auto exposure is off project-wide, so every pair has the same exposure. Before (left) is `4aee13c` content plus this branch's capture test; the component was absent and `M_BasinCloud` rendered. After (right) is this branch. Cameras are computed from terrain and star geometry by `StarProject.Atmosphere.Visual.MatchedViews`.

| # | View | Image |
| --- | --- | --- |
| 1 | Basin floor, ground level | ![](Images/AtmosphericVisuals/01_basin_ground.jpg) |
| 2 | 400 m above ground, 60 km from the summit swell | ![](Images/AtmosphericVisuals/02_ridge_aerial_perspective.jpg) |
| 3 | Meridian Port airport | ![](Images/AtmosphericVisuals/03_port_airport.jpg) |
| 4 | Below the cloud base (1.5 km datum) | ![](Images/AtmosphericVisuals/04_below_cloud_base.jpg) |
| 5 | Cloud edges, perpendicular to the sun | ![](Images/AtmosphericVisuals/05_lit_cloud_edges.jpg) |
| 6 | Inside the layer (5 km) | ![](Images/AtmosphericVisuals/06_inside_cloud_layer.jpg) |
| 7 | Above the tops (8.5 km) | ![](Images/AtmosphericVisuals/07_above_cloud_tops.jpg) |
| 8 | Regional view, 30 km | ![](Images/AtmosphericVisuals/08_regional_30km.jpg) |
| 9 | 40 km gameplay line | ![](Images/AtmosphericVisuals/09_gameplay_line_40km.jpg) |
| 10 | 150 km | ![](Images/AtmosphericVisuals/10_upper_atmosphere_150km.jpg) |
| 11 | Limb from 140 km toward the star | ![](Images/AtmosphericVisuals/11_limb_140km.jpg) |
| 11b | 1,100 km | ![](Images/AtmosphericVisuals/12_orbit_1100km.jpg) |
| 12 | Cloud shadows off/on, same frame time (after) | ![](Images/AtmosphericVisuals/13_cloud_shadow_pair.jpg) |
| 13 | Clear / haze / dust presets, ground (after) | ![](Images/AtmosphericVisuals/14_presets_ground.jpg) |
| 14 | Clear / haze / dust presets, 2 km above the floor (after) | ![](Images/AtmosphericVisuals/14_presets_2km.jpg) |
| 15 | Low sun, 7°, backlit (before/after) | ![](Images/AtmosphericVisuals/15_low_sun_backlit.jpg) |
| 15b | Low sun above the tops (before/after) | ![](Images/AtmosphericVisuals/15_low_sun_above_tops.jpg) |
| 15c | Low sun backlit / front-lit (after) | ![](Images/AtmosphericVisuals/15_low_sun_after.jpg) |
| P | **Player-controlled** climb in the vessel's cockpit (Space+Shift), frames at 0.5, 3, 5, 7.5, 15 and 40 km datum | ![](Images/AtmosphericVisuals/pilot_ascent.jpg) |

The low-sun views use the development lighting harness in the test. It moves the existing star and its light together, so the photosphere and light direction agree, and it restores both afterwards (asserted). It is not a day/night cycle.

**Reproduce.** Each command below is one line:

```powershell
python Tools/CloudNoise/Generate.py
```

```powershell
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' "$PWD\StarProject.uproject" -run=pythonscript "-script=$PWD\Tools\CreateMeridianCloud.py" -unattended -nullrhi
```

```powershell
.\Tools\CaptureAtmosphereViews.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Tag After
```

```powershell
python Tools/ComposeAtmosphereComparison.py Saved/AtmosphereViews/Before Saved/AtmosphereViews/After Docs/Images/AtmosphericVisuals 01_basin_ground 04_below_cloud_base
```

**Continuous ascent.** `.\Tools\CaptureAtmosphereViews.ps1 … -Tests StarProject.Atmosphere.BasinTraverse -Film` writes 181 frames from the basin floor to 1,100 km into `Saved/CloudTraverse/`. `python Tools/AnalyzeCloudFilm.py Saved/CloudTraverse` measures frame-to-frame change:
- **Through the cloud layer:** no flagged frames.
- **Median per-pixel change:** 1.2/255.
- **Flagged run, frames 138–149 (53–200 km):** this is where the scripted camera climbs about 10 km per frame. The ground and the sky both darken steadily. The largest single change is at frame 146, at 199 km, the sky-atmosphere top described in §4.5.

## 7. Performance

Measurement setup:
- **Benchmark:** `StarProject.Atmosphere.BasinTraverse`, two passes over the same scripted 360-frame ground-to-1,100 km trajectory, the first with the cloud component hidden and the second with it visible.
- **Settings:** 1280×720, `r.ScreenPercentage 100`, no dynamic resolution, no VSync, `t.MaxFPS 0`, editor `-game` binary, the machine in §1.
- **Isolation:** GPU time is `RHIGetGPUFrameCycles`. Screenshots run in a separate third pass (`-Film`), so they do not contaminate the timings.

| Configuration | No clouds GPU ms (median / p95) | Clouds GPU ms (median / p95) | Cloud cost (median) |
| --- | --- | --- | --- |
| Before: `M_BasinCloud` | 19.98 / 21.23 | 24.34 / 25.43 | **4.4** |
| After, first working version (self-shadow ray march, ground bounce, 2 MS octaves, ALU weather mask, default shadow map) | 18.74 / 19.96 | 39.24 / 44.62 | 20.5 |
| After, no ray-marched self-shadow or ground bounce | 18.99 / 20.15 | 35.42 / 37.77 | 16.4 |
| After, weather mask from the noise volume | 18.81 / 20.15 | 33.20 / 37.47 | 14.4 |
| After, 1 MS octave; `ViewRaySampleMaxCount 256` | 18.61 / 20.00 | 32.86 / 37.29 | 14.3 (no change) |
| Diagnostic: cloud shadow map off (`r.VolumetricCloud.ShadowMap 0`) | 18.58 / 19.88 | 21.29 / 25.62 | 2.7 |
| **After, shipped: shadow map resolution and ray samples × 0.5** | 18.67 / 20.12 | 23.92 / 29.13 | **5.3** |
| After, low tier (`Star.Atmosphere.CloudView 0`, no edge erosion) | 18.71 / 19.86 | 23.11 / 26.61 | **4.4** |

Shipped, by leg (clouds visible, median / p95):
- ground to 3 km: 23.8 / 24.6
- 3–7 km (in the layer): 23.6 / 24.3
- 7–40 km: 23.3 / 25.2
- 40–1,100 km: 27.8 / 29.9

**Bottleneck.** `ProfileGPU` showed `VolumetricCloudShadow › CloudShadow` at 10.4 ms per frame with the default shadow map. The shadow map evaluates the full density material per texel and sample. The view trace itself is cheaper than the baseline's whole cloud cost, because the early exits skip clear sky. The light's own scales fixed it (§4.4). The `r.VolumetricCloud.ShadowMap.*` cvars set through `-ExecCmds` had no measurable effect.

**Result.** The shipped configuration costs 0.9 ms more than the baseline at the median, and its p95 is higher (29.1 vs 25.4 ms), mostly on the leg above 40 km where the whole planetary deck is in view. The low tier keeps the shapes, lighting and banks, drops only the fine edge erosion, and matches the baseline cost. These are integrated-GPU numbers at 720p; discrete-GPU numbers and the project-wide budget are Codex's to measure at integration.

## 8. Verification

| Check | Result |
| --- | --- |
| `BuildEditor.ps1` (UE 5.8.4, `StarProjectEditor` Win64 Development) | succeeded |
| `CreateMeridianCloud.py` in `UnrealEditor-Cmd -run=pythonscript` | `MERIDIAN_CLOUD_SAVED`. Rerun four times: the asset set stays at exactly four files (asserted by the Configuration test). The only log "errors" are the machine's outdated VC++ redistributable notice |
| Material compile (PCD3D_SM5) | no errors in the final runs. Earlier failures, fixed: swizzle on a float3 vector input; a duplicate volumetric output node on rerun |
| `StarProject.Atmosphere` (10 tests), editor `-game` | **10/10 passed**: Configuration, MatchedViews, PilotAscent, Presets, WindDrift, BasinLaunch, BasinShadow, BasinTraverse, HydrostaticColumn, SkyViews |
| Full `StarProject.` suite, editor `-game` | **30/30 passed** (all 10 atmosphere tests plus HangarArrival, MouseAttitude, NavigationJourney, PressurizedCabin, SurfaceRoundTrip, FieldTraverse, RockLanding, ProcessRestart (in-process), LandingContact, Sampling, FieldExchange, IndoorCity, MeridianPort, MetroPlatformRide, StationPassages, CoordinateFrames, SceneFoundation, MeshContact, DeveloperMenu, MaterialPass). This is a feature-level check on this machine, not the integration gate |
| Packaged Windows build | **not run**. Needs the `DefaultGame.ini` cook line (§10); owned by Codex |

What the new tests check (beyond existence):
- **Configuration:**
  - The MID parent is a volumetric-cloud volume material, and the noise volume is 128³ with wrap addressing.
  - The renderer layer bottom minus the datum offset is 3 km, and the height is 4 km.
  - The material's layer, coverage and extinction equal the state, and the material sun vector equals the light direction.
  - The authored aerosol is unchanged, and no haze shows in the authored state.
  - The atmosphere asset folder holds exactly the expected files.
- **Presets:**
  - Every preset parses by name, is inside its documented ranges, and keeps the 3–7 km deck.
  - Only the Mie scales change (Rayleigh and height do not).
  - Shadow strength and haze extinction reach the light and the fog volumes.
  - Haze volumes are aligned with the local vertical.
  - Dust has a shorter Beer-Lambert range than haze.
  - Returning to Authored restores aerosol, layer, shadow and haze exactly.
- **WindDrift:**
  - Drift is horizontal, its speed equals the wind, and east wind moves the pattern east.
  - A year split into hours equals one step (< 1 mm).
  - Poles and calm air are regular.
  - Runtime drift follows the model's mean wind.
- **MatchedViews:** captures the 28 frames, then asserts the star, the light and the shadow strength are restored and the visual state is back to Authored.
- **PilotAscent:**
  - Boards with E, then climbs with Space+Shift through the deck to beyond 40 km, still flying.
  - Returns the ship to its pad and leaves it with E (on foot afterwards, asserted).
  - All six altitude frames are written.

Not covered by automation:
- Frame-by-frame continuity is measured offline (`AnalyzeCloudFilm.py`, §6), not asserted in a test.
- Behaviour on a rotating or off-origin planet has no test; the material takes the inputs, but no such planet exists yet.

## 9. Visual parameter reference and Codex interface

Each field below is on `FAtmosphereVisualState` (C++, `UAtmosphereVisualComponent::State`). The component turns it into material parameters every tick. Codex does not need to read the material: write the state, or call `ApplyPreset`. **Kind:** S = scientific relationship, E = engine approximation, A = authored art control, D = development preset only.

| Parameter | Meaning | Kind | Units | Frame | Range | Update | Default (Authored) | Current source | Future authoritative source |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `CloudCoverage` | Fraction of sky the deck may occupy; regional banks vary ±0.4 around it | A / E | 0–1 | — | 0–1 | per weather change (minutes) | 0.5 | preset | Weather: cloud fraction of the cell under the viewer, or a coverage map (see below) |
| `CloudExtinctionPerM` | Extinction at full local density | E (Beer-Lambert in the ray marcher) | m⁻¹ | — | 0–0.05 | per weather change | 0.0055 | preset | Weather: condensate/aerosol loading × mass extinction coefficient |
| `CloudBaseKm`, `CloudTopKm` | Layer bounds above datum | S / A | km above reference sphere (not above terrain) | body | 0–30, base + 0.5–40 | rare | 3, 7 | preset (keeps the nominal deck) | Weather: lifting condensation level and inversion height |
| `CloudBaseSoftnessKm` | Base fade height | A | km | — | 0.05–5 | rare | 0.7 | preset | stays authored |
| `Cumuliform` | Sheet (0) versus heaped (1) cells | A | 0–1 | — | 0–1 | per weather change | 0.55 | preset | Weather: static stability / convective fraction |
| `EdgeErosion` | Fine edge breakup | A | 0–1 | — | 0–1 | rare | 0.75 | preset | stays authored |
| `CloudWindEastNorthMS` | Wind at cloud height at the reference point | S | m/s, (east, north) | local tangent frame at the viewer | ±150 | every tick | ≈ (+0.8, −1.9) over the basin | **connected now:** `SurveyAtmosphere::Sample(Meridian, 5 km, viewer latitude)` | Weather: wind at mid-layer at the viewer; later a flow field (below) |
| `EvolutionPerHour` | In-place reorganisation rate of regional cells | A | phase/h | — | 0–10 | rare | 0.6 | preset | Weather: tendency/vorticity magnitude |
| simulation time | Advances drift and evolution | — | s | — | ≥ 0 | every tick | world delta time | `TickComponent` delta, nothing saved | **Codex environment clock** (replace the `Advance(Dt)` call) |
| stellar direction | Light and ambient day-side factor | S | unit vector | body frame | — | every tick | from `ASurveyStar` light | **connected now:** `-Sunlight->GetDirection()` | Codex ephemeris/clock; works unchanged if the light moves |
| `AerosolExtinctionScale` | Multiplier on the native Mie scattering and absorption scales | E | × | planet-wide | 0.1–8 | per weather change, never per position | 1 | preset | Weather: global or hemispheric aerosol optical depth ÷ authored 0.075 |
| `HazeExtinctionPerM` | Regional low-haze extinction at the haze floor | S (Beer-Lambert) | m⁻¹ | per site | 0–0.002 | per weather change | 0 | preset | Weather: near-surface dust concentration × mass extinction |
| `HazeScaleHeightKm` | e-folding height of the regional haze | S / A | km | site vertical | 0.1–5 | rare | 1.0 | preset | Weather: boundary-layer depth |
| `HazeAlbedo` | Single-scattering albedo of haze particles | S / A | 0–1 RGB | — | 0–1 | rare | (0.86, 0.74, 0.60) | preset | composition model, if any |
| `CloudShadowStrength` | Surface darkening under an opaque column | E | 0–1 | — | 0–1 | rare | 0.62 | preset | stays authored |
| `CloudShadowOnAtmosphere` | Darkening of sky in-scattering inside cloud shadow (light shafts) | E | 0–1 | — | 0–1 | rare | 0.35 | preset | stays authored |
| `CloudAmbientFraction` | Sky-ambient fill relative to direct light (no SkyLight) | E / A | fraction of E★ | — | 0–0.5 | rare | 0.018 | preset | replaced if a SkyLight is ever added (§11) |
| planet centre and rotation | Body frame for the cloud pattern | — | cm, quaternion | world | — | every tick | planet actor transform | **connected now:** `ASurveyPlanet` actor location and rotation | `FSurveyBodyFrame` (`OriginCm`, `LocalToSystemRotation`) once a runtime frame provider exists |
| planet radius | Datum radius for the layer | S | km | — | — | rare | 1500 | **connected now:** `SurveyAtmosphere::GetPlanet(0).RadiusKm` | the same table by body ID |

Presets (development only; rendering states, not weather): `Authored`, `Clear`, `Haze` (visual range ≈ 49 km near the floor), `Dust` (≈ 13 km), `Overcast`. Select them with the `-AtmospherePreset=<name>` command line or the `Star.AtmospherePreset <name>` console command. They are deterministic, never saved, and `Authored` restores every value (`StarProject.Atmosphere.Visual.Presets`).

Debug views: `Star.Atmosphere.CloudView 1` is the full material. `0` skips edge erosion (low-cost tier). `2` is a uniform layer. `3` is the weather mask × profile only.

## 10. Codex integration handoff

### Can be connected now (no shared change)

- **Wind:** already read from `SurveyAtmosphere::Sample`. Codex's model changes reach the clouds automatically.
- **Stellar direction:** read from the star's directional light every tick. If Codex moves the star or the light (a day/night cycle), clouds, ambient and shadows follow, with no material rebuild.
- **Planet centre and rotation:** read from the `ASurveyPlanet` actor transform every tick. Moving or rotating the planet actor keeps the pattern fixed to the body (LWC centre, quaternion in the material).
- **Any weather state:** write `UAtmosphereVisualComponent::State` (every field is clamped by `Sanitized()`), or call `ApplyPreset`. Update rate: the component pushes to the renderer every tick, so a provider can write at any rate. Writes that change `AerosolExtinctionScale` re-scale the sky atmosphere once.

### Needs Codex implementation (future, not blocking this PR)

1. **Environment clock.** Replace `Advance(Dt)` in `UAtmosphereVisualComponent::TickComponent` with the authoritative elapsed time. On restore, set the wind displacement from the clock, for example `WindDisplacementKm(up, wind, t)` or the integral of the provider's wind, so a reloaded game shows the same pattern. Today a restart resets the pattern to zero drift, and nothing is saved by design.
2. **Weather provider → `FAtmosphereVisualState`.** Map the weather cell under the viewer to coverage, extinction, cumuliform, base/top, aerosol scale and haze. The units are in §9.
3. **Coverage map (optional, larger).** For regional weather beyond what one coverage value plus the procedural banks can show, provide a body-frame coverage/type texture: a cube map, or a lat-long map with its pole handled. The shader's `local` term would read it instead of the ALU mask. This is an addition to the material interface. Ask before the shape of the weather grid is fixed.
4. **Flow advection (optional).** For a wind field that varies across the planet, the single displacement needs to become a per-region offset or a flow-map lookup.
5. **Body-frame provider.** When a runtime `FSurveyBodyFrame` exists per body, feed `OriginCm` and `LocalToSystemRotation` instead of the actor transform. The material already takes a double-precision centre and a quaternion.

### Shared files touched by this branch

| File | Exact change | Why | Risk |
| --- | --- | --- | --- |
| `SurveyWorld.h` | `class UAtmosphereVisualComponent;` and `UPROPERTY(VisibleAnywhere, Category="Atmosphere") TObjectPtr<UAtmosphereVisualComponent> Visuals;` on `ASurveyPlanet` | ownership of the component | Adds a default subobject. Existing saved planet instances pick it up on load (no map resave). PR #9 also edits this class; a textual merge is trivial |
| `SurveyWorld.cpp` | `#include "AtmosphereVisuals.h"`. In `ASurveyPlanet::ASurveyPlanet()`: `Visuals = CreateDefaultSubobject<UAtmosphereVisualComponent>(TEXT("AtmosphereVisuals"));` | same | none beyond the above |

`ConfigureAtmosphere`, `ASurveyStar`, `SurveyAtmosphereModel.*` and every Codex-owned module are unchanged. The component overrides two `ASurveyStar` light fields at runtime, `CloudShadowOnSurfaceStrength` only, and the sky atmosphere's Mie scales.

### Required shared change (packaging)

**`Config/DefaultGame.ini`**, `[/Script/UnrealEd.ProjectPackagingSettings]`: add `+DirectoriesToAlwaysCook=(Path="/Game/Survey/Atmosphere")`.

1. **Observed limitation:** `M_MeridianCloud` and `VT_CloudNoise` are loaded by path at runtime (`LoadObject`), so the cooker has no hard reference to them. The `/Game/Survey/Volcanic` presets needed the same line (`4aee13c`).
2. **Minimum change:** the one line above. This branch does not edit `DefaultGame.ini`.
3. **Expected behaviour:** the packaged game renders `M_MeridianCloud`.
4. **Without it:** the component logs `Atmosphere visuals: … not found; keeping M_BasinCloud` and the game shows the old clouds. Nothing crashes. Layer, shadow, aerosol and haze controls still work.
5. **Regression risk:** adds about 13 MB of editor-source content to the cook scan. Only `M_MeridianCloud`, `VT_CloudNoise` and `M_BasinCloud` are runtime-referenced; `T_CloudNoiseAtlas` is editor-only.
6. **Validation:** packaged `StarProject.Atmosphere.Visual.Configuration` passes (it checks the instance parent is `M_MeridianCloud` and the 128³ volume). The log contains no "not found" warning.

### Coordination questions

- PR #9 and this branch both define what Meridian's cloud component renders: a low dust volume versus a 3–7 km condensate deck. Which direction does the owner want for Meridian? Both could coexist, with PR #9's dust volume becoming the regional haze/dust state here. That decision is the owner's and Codex's.
- Is there an intended condensate for Meridian's deck? With 74% CO₂ at 252 K and about 30 kPa, CO₂ ice cannot form in the troposphere. The deck is presented as an *authored aerosol/condensate approximation* until the model defines its chemistry.

## 11. Known limitations and next steps

**Within this visual scope (Claude):**
- **Tiling from orbit.** Above about 100 km, the 13 km cloud-body tile can still read as a fine, even texture in places, although the 38 km mix and the warp break up the grid seen in iteration 3. A third, larger body scale or a coverage map (§10) would fix it.
- **Softer shadows.** At half resolution the cloud shadows are softer and weaker on the basin floor (§6, pair 12). Raising resolution back to 1.0 on discrete GPUs is a one-line change on the component. That decision belongs with a scalability preset.
- **Atmosphere-top transition.** The aerial-perspective change at the top of the atmosphere, about 200 km (§4.5), is engine behaviour that predates this work. It needs a shared engine-config experiment.
- **No SkyLight.** The level has none, so the ambient term on the clouds is an approximation. Terrain shadows on the ground get no sky fill either, which is why shaded geology reads dark. Adding a real-time SkyLight changes city and interior lighting. It needs the owner's decision.
- **Haze volumes.** The regional haze volumes are spheres with planar height fog. Over a 150 km radius the curved ground drops about 7.5 km below the volume's local plane at its rim. The radial term bounds the effect, but the haze is denser near the rim than an exact spherical layer would be.
- **Other planets.** The noise and material are planet-agnostic: centre, radius, frame and layer are all inputs. Ferrum, Rime and Cinder have no visual presets yet. Proposed directions:
  - **Ferrum:** warm iron-oxide dust haze, high aerosol scale, compact deck (1–3 km), low coverage.
  - **Rime:** thin, high, sheet-like deck, low extinction, bluer albedo, little haze.
  - **Cinder:** **no cloud deck** (`CloudCoverage 0`), aerosol scale at or below 1, a dark sky dominated by direct light.

  These should be authored only once each planet is playable.

**Codex (§10):** environment clock and restore, weather provider into `FAtmosphereVisualState`, optional coverage map and flow advection, runtime body frames, the packaging line, the packaged regression run.

**Postponed:** precipitation or virga (no condensate chemistry), lightning and storms, volumetric local dust plumes (Niagara or heterogeneous volumes), and a cloud LOD for the orbital proxies in PR #9.

## 12. Asset and source licensing

No external images, textures or assets were used. The cloud noise is generated by `Tools/CloudNoise/Generate.py`: periodic Perlin-Worley after the published Horizon Zero Dawn method (Schneider, *Real-time volumetric cloudscapes*, SIGGRAPH 2015 course), reimplemented here. All screenshots are this project's own UE output.
