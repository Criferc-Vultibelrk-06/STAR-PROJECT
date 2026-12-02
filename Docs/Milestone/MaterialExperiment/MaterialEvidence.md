# Full-scale Meridian materials

## Final combined fixture

Revision `667289940ccea4dbc90dad8a2f6c3db55dbf8716` passed all seven fixed 1,920 × 1,080 PilotViews captures, with zero warnings or errors. It integrates smooth phase variation at 500 m and camera-relative reconstruction at the cliff foot. Both field graphs take the same existing Meridian TileOrigin parameter and retain the published texture bytes. Final pilot report · Full-size final capture directory

At the cliff foot the original position calculation stepped across horizontal bands, even with all source mips resident. Changing the order of the operations fixed the visible problem. The corrected shader subtracts the constant world translations at high precision and then adds the pixel's camera-relative position. An independently bound temporary control produced the same smooth column edges and fine cracks. The integrated fixture matched that reference within one display level at the 95th percentile for all three wall windows. Material compression stayed at its published BC3 setting. [Original-resolution close comparison](FinalV3-1to1.png) · [Control versus integrated pixels](StableToControl.json)

At 500 m, the final periodic energy in the three east windows measured 0.08, 0.30 and 0.89 squared luma levels, compared with 2.58, 2.97 and 24.02 on the original material. The shaded talus retained 2.88 display levels of RMS detail, versus 0.80 for the suppress-all comparison. [Original-resolution distance comparison](FinalDistance-1to1.png) · [Final fixed-lag measurements](FinalPrescribedLag.json)

The fixture uses the thirteen published Meridian parameters and the four original source textures from Claude’s PR 8 at `f4e4f06d6e6c0a99e17cfc15b915aa583792350f`. Sixteen donor shader, tool, asset and source-image files matched the pinned SHA-256 records. The game reads the same parameter values back from the fully volcanic and blended sections. The added field parameter starts the distance fade at 20 physical tile widths and reaches its final strength at 64. On basalt these distances are 120 and 384 m, and on talus they are 80 and 256 m.

The same isolated pilot test, 1,920 × 1,080 and 65° horizontal FOV, passed seven fixed captures on each revision below. Each run has its own clean profile, invocation with binary hash, original PNGs and automation report.

| Surface mode | Revision | Run |
|---|---|---|
| Published Meridian, integrated at full scale | `5e772dad070093ddf5e2cb22cd6054cba8f25349` | Pilot |
| Full fade to the average of each fine layer | `5f73ae0218ac47c3205879ff4837e7cddd4d74a3` | Pilot |
| Transient uncompressed basalt side on both field LODs and both volcanic sections | `5f73ae0218ac47c3205879ff4837e7cddd4d74a3` | Compression comparison |
| Smooth horizontal phase variation and partial distant attenuation | `26e5f12e3a46cdd072ee722f2c9b3e08b37e9edc` | Pilot |

## Approach at 500 m

The fixed windows measure repeated structure at the strongest lag from the original published material. Covariance has units of squared 8-bit display luma. Left is the published material, centre the full-fade control and right the phase-varied candidate in the original-resolution crops.

| East window | Original lag (x, y) in pixels | Published covariance | Full fade | Phase variation |
|---|---:|---:|---:|---:|
| Lit basalt | 18, 0 | 2.58 | −0.01 | 0.07 |
| Lit talus | 13, 1 | 2.97 | 0.00 | 0.29 |
| Shaded talus | 19, 3 | 24.02 | −0.01 | 0.88 |

The full-fade control erased much of the shaded rubble texture. The phase-varied version restored visible grain while keeping the regular grid subdued. Shaded talus high-frequency RMS measured 5.11, 0.80 and 2.90 display levels respectively. All five windows and exact offsets are in [the fixed-lag measurements](PrescribedLag.json). [Original-resolution comparison](Distance-1to1.png)

## Cliff-foot close-up

The V3 camera stood 6.00 m horizontally from the cliff foot and 1.75 m above its supporting face. It looked along the scarp. Fifteen neighboring-pixel ray comparisons hit the cliff 12.16–53.27 m away. The nearest measured patch mapped 1.37 × 1.76 source texels to each screen pixel. These mesh-based estimates establish spatial scale. The sampled GPU mip is implicit and can vary within a pixel quad. [Camera and ray observations](../PilotRim-5e772da/observations.json)

The instrumented D3D11 process reported 11/11 mips and 1,024 × 1,024 resident on all four linear textures before and directly after the V3 capture. Upper limits, current and wanted resolution matched with zero LOD bias and a maximum anisotropy of 8. Basalt used BC3/DXT5. A matched transient uncompressed RGBA8 side texture used 5,461 KiB compared with 1,365 KiB for BC3. Uncompressed pixels reduced fine-level RMS by 15–29% over three regions. The broad horizontal bands and stepped column outlines remained visible. Native resource log · [Compression numbers](UncompressedComparison.json) · [Original-resolution close-up comparison](V3-raw-pixel-crops.png)

The phase-varied material changes V3 by at most one display level at the 95th percentile in each of those windows. Phase variation leaves the authored distance range around the walking pilot intact. [Close regression measurements](NearPhase.json)

