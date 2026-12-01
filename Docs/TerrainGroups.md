# Terrain groups: reusable landform families

Brief from the visual-direction side (Claude) for the terrain foundation work (Codex, stage 3 in [FourPlanetSystem.md](FourPlanetSystem.md)). It proposes three landform families that the chunked terrain can place as data, each with variants of the same type. The numbers are design ranges to tune in game, not measurements.

## Starting point in the current build

Meridian's surface is one analytic height field (`SurveyTerrain::SmoothRadius`). It combines ~430 m rolling hills, a 2.8 km elongated ridge, a ~1 km deep impact basin with a ~370 m rim, and the flattened metropolitan valley. The fine 40 m grid exists only around the port; elsewhere the cells are tens of kilometres across. Six HISM rock meshes (BasaltBlock, BrokenSlab, BeddedLedge, Blade, Talus, Chip) are scattered at runtime from a fixed seed, with clearings around the port and the landing approach. The families below generalise the ridge and basin into reusable, parameterised features, and tie the existing rock meshes to the landforms they belong to.

## Data contract the families assume

Each placed feature is one record, stored per body and reproducible from the body seed:

| Field | Meaning |
|---|---|
| `Family`, `Variant` | e.g. `Tableland / Mesa` |
| `Centre` | unit direction in the body frame (double) |
| `Size` | characteristic diameter or length, metres |
| `Strike` | orientation about the local vertical |
| `Relief` | height or depth scale, metres; already scaled for the body's gravity |
| `Seed` | variation within the variant |
| `Order` | overprint order; younger features modify older ones |

A family returns three things at any direction: a height contribution, material weights, and scatter rules for rocks. Collision and the visible mesh must both sample the same height function on the same triangulation, as the current terrain does. Region boundaries are blend bands computed from these records, never from per-chunk state, so neighbouring chunks agree.

## Family A: volcanic tablelands (Meridian and Cinder)

Stacked lava flows cut into flat-topped highlands by faulting and erosion. This is the family that appears on two planets.

| Variant | Silhouette | Scale |
|---|---|---|
| Plateau | broad flat top, one stepped scarp edge | 5–40 km across |
| Mesa | isolated table, cliffs on all sides, talus skirt | 0.5–5 km across |
| Butte | tower-like remnant; taller than it is wide | 100–600 m across |
| Cuesta | gentle dip slope on one side, steep scarp on the other | 2–20 km long |
| Collapse pit | rimless, steep-walled hole along a lava tube; tubes often chain | 30–400 m across |

- **Profile:** flat tops broken by 2–4 benches (one per flow unit, each 5–50 m thick), a vertical cliff band over a 30–35° talus apron. Columnar jointing reads at walking distance. Columns are 0.3–3 m across; reuse BeddedLedge for the benches and BasaltBlock/Talus at the foot.
- **Meridian:** older, wind-worn dark basalt under ochre dust. Benches are rounded, talus aprons are long, sand banks against the windward foot, and wind-faceted blocks (the ventifact specimen) sit on the tops. Scarps run 80–600 m. Under 2.12 m/s² the same rock stands about 1.6× taller than on Cinder.
- **Cinder:** young, almost airless flows (0.09 kPa), so nothing softens them. Edges are sharp black and red scoria, ropy and blocky flow surfaces, glassy sheen at low sun, and narrow lava channels cut into the tops. Talus is short and coarse. Scarps run 50–350 m, with more collapse pits and tube chains.
- **Boundary:** plateau edges fade over a 300–800 m apron. The scarp height ramps to zero, talus density falls off with distance from the cliff foot, and the dust (Meridian) or scoria (Cinder) material weight takes over the plain. Where a cuesta meets the plain, the dip slope blends straight into the base terrain with no cliff.

## Family B: impact structures (all four bodies)

The baseline family that every body shares, scaled by gravity and target strength.

| Variant | Silhouette | Scale |
|---|---|---|
| Simple crater | bowl, raised rim, depth about 0.2× diameter | up to the transition diameter |
| Complex crater | flat floor, terraced walls, central peak; depth about 0.05–0.1× diameter | 1–4× the transition |
| Peak-ring basin | inner ring of hills instead of a single peak | above about 4× the transition |
| Secondary chain | lines of small elongated craters radial to a larger one | 20–500 m each |

- **Rim and ejecta:** rim height is about 0.04× diameter. Continuous ejecta extends about one crater radius beyond the rim, with blocky BrokenSlab and BasaltBlock near the rim, thinning to Chip. Rays are a material weight only, not relief. The current Meridian basin is a large example; keep it as a hand-placed record.
- **Simple-to-complex transition** scales roughly with 1/g. A fit to the Moon, Mars and Earth (about 27 km·m/s² ÷ g) gives starting values: Meridian about 13 km, Cinder about 8 km, Ferrum about 3.5 km. Rime has an icy target, so start lower, around 3 km.
- **Per body:** Ferrum gets shallow, quickly terraced craters with rust-coloured ejecta over grey iron-rich rock. Rime gets bright-floored craters with blue-grey ice walls, softened rims (viscous relaxation), and dark lag deposits on the rims. On Cinder, young lava floods older craters to the rim, leaving ghost rings.
- **Boundary:** a crater is always younger than the terrain it sits in. It replaces the underlying height inside the rim and adds to it on the ejecta blanket, with a smooth falloff over about 0.5 radius past the continuous ejecta. A crater that cuts a tableland scarp should expose the benches in its wall.

## Family C: wind-shaped ground (Meridian; drift variant on Rime)

Meridian's 29.9 kPa CO₂ atmosphere is about 50 times denser than Mars's, so sand moves readily. Rime's dense, cold nitrogen moves frost instead of sand. Cinder has almost no air, which is why its forms stay sharp.

| Variant | Silhouette | Scale |
|---|---|---|
| Yardang field | streamlined parallel ridges, blunt upwind end, tapering tail | 10–800 m long; 3–60 m high |
| Dune field | transverse ridges or barchan crescents with a 30–34° slip face | 50 m–2 km wavelength; 5–120 m high |
| Deflation pan | flat, slightly sunken gravel lag with ventifacts | 0.2–5 km |
| Drift (Rime) | frost and snow dunes and wind tails behind obstacles | 20–500 m |

- **Orientation:** strike follows the prevailing wind from the atmosphere model's mean zonal and meridional wind at that latitude, so neighbouring fields agree.
- **Materials:** on Meridian, ochre sand on dune crests, darker basaltic sand in troughs, pale grey lag in pans with scattered Chip and wind-faceted cobbles. On Rime, bright fine frost over blue-grey ice crust, with sastrugi-like ridging at walking scale.
- **Boundary:** dunes thin into sand sheets over 200–1,000 m and pile against the windward foot of tablelands and crater rims. Yardangs grade into deflation pans downwind. Keep dunes out of landing clearings and city corridors with the same exclusion masks the current rock scatter uses.

## Checks for each family

- Fly over each variant from 10 km, approach at 500 m, land on the flattest part, and walk across the boundary into the neighbouring family. There should be no seams, floating rocks, or changes in contact height (`MeshContact` within 2 cm).
- Place one variant at a cube-face seam and one near a pole.
- Repeat the Family A pair on Meridian and Cinder from the same viewpoints. The pair should read as the same landform in different conditions.

## First prototype: visual acceptance

**Scope.** One Family A tableland on Meridian, placed as feature records rather than hand-sculpted terrain: a plateau edge with a 2–4 km scarp, one detached mesa and one butte in front of it, and the boundary apron down to the surrounding plain. Put it 8–20 km from Quarry 04, clear of the port, the express line and the existing ridge and basin, so the existing route and its tests are unaffected. Use the current sun, sky atmosphere and rock meshes. The prototype is accepted when every fixed view below passes, under the existing sun and from the same camera positions on every run.

**Fixed views.** Capture these from an automation test, as the route tests do. Keep the HUD on in V2 and V4 so altitude and AGL can be read off the frame.

| View | Camera | Passes when |
|---|---|---|
| V1 Overview | 10 km out, 3 km up, looking at the scarp | It reads as a flat-topped tableland with one continuous scarp line, not as noise hills. The mesa and butte separate from the plateau in silhouette. There's no faceting visible along the skyline. |
| V2 Approach | 500 m from the scarp, level with its mid-height | Two to four benches read as separate bands. The cliff band and the 30–35° talus apron meet at a visible slope break. The scarp height read from the HUD falls in 80–600 m. |
| V3 Cliff foot | Eye height on the talus, looking up the cliff | Vertical jointing reads as columns 0.3–3 m across. The cliff texture doesn't stretch. Rock scatter is densest at the cliff foot and thins outward. No rock floats above or sinks below the surface by more than 5 cm. |
| V4 Mesa top | Ship landed on the top, pilot exited, looking toward the edge | The top is flat enough to land and walk. It carries ochre dust and scattered wind-faceted blocks. The edge is a clear drop, not a rounded hump. |
| V5 Boundary | Eye height on the plain, 300–800 m from the scarp foot, looking back | The apron blends into the plain with no seam, material step or change in contact height. The plain's material and scatter continue unchanged past the apron. |
| V6 Shade | V2 repeated on a scarp facing away from the sun | The shadowed cliff still separates from its talus and from the sky, without falling to flat black. |

**Contact and movement.** Every view's ground must also be the collision ground. `MeshContact` stays within 2 cm across the prototype. The real pawn can walk from the plain up the apron and across the talus to the cliff foot. The ship can land on the mesa top and on the plain at the scarp foot, and the pilot can exit and reboard at both.

**Materials and scale.** Cliffs are dark grey-brown basalt; flats and talus tops carry ochre dust. Texture tiling isn't visible at 500 m. At least one view includes an object of known size, such as the 6 m ship.

**Cost.** Record frame time and draw calls at V1 and V2, on the same hardware and resolution, with and without the prototype placed. Report the difference; anything over 10% at V2 needs an explanation before more families are built.

**Reject if any of these appear:** stair-stepped or terraced artefacts that aren't authored benches; visible chunk borders or popping between LOD levels during the V1→V2 approach; rocks intersecting the cliff face; a landing or walk that falls through, or stands visibly above, the drawn surface.

This brief is separate from the Exchange to Quarry 04 route work. The repository administrator decides commit and merge handling.
