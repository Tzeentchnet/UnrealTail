# UnrealTail — Unreal Engine 5.8 Sky, Weather & Volumetric Cloud System

An **Unreal Engine 5.8** C++ + HLSL RDG port and technical documentation of the procedural sky, weather, lightning, windshield rain, and dual-cascade volumetric cloud system from **[tailfin](https://github.com/felixpy/tailfin)** by Felix Yang.

> **Credit:** This is an unofficial port and is not affiliated with or endorsed by the tailfin project. The original rendering techniques, weather presets, and shader design come from **[felixpy/tailfin](https://github.com/felixpy/tailfin)**, a WebGPU flight simulator for the browser, released under the MIT License. If you find this useful, please star and support the original project.

![Above the Volumetric Cloud Deck at Sunset](docs/images/13_clouds_above_deck.png)

## Features
- **6 Dynamic Weather Presets** (`SkyClear`, `GoldenCumulus`, `ClearAlpine`, `OvercastRain`, `Thunderstorm`, `ImcStorm`) with smooth exponential transitions.
- **Physical Sky & Celestial Rendering**: Stratospheric limb glow, Belt of Venus anti-solar band, Mie solar aureole, curved-Earth sheared cirrus ice sheet, procedural starfield, moon disc/halo, limb-darkened HDR sun disc, and analytical slanted-column aerial perspective.
- **Dual-Cascade 3D Volumetric Clouds**: Compute-baked Near (`256×256×56 @ 160m`) and Far (`208×208×32 @ 1200m`) cascades with 18-step optical depth pre-integration, 132-step adaptive raymarching, 4-octave curl-warped detail erosion, 3-lobe Henyey-Greenstein scattering, crepuscular rays, and rain curtains.
- **Temporal Super-Resolution Resolve**: 5-tap Catmull-Rom history reprojection, 3×3 depth-aware bilateral filtering, Karis-weighted `YCoCg` variance clipping, wind advection, and disocclusion rejection.
- **Storm & Flight Effects**: Fractal forked 3D lightning bolts + volumetric cloud scatter + post-history corona, IMC near-field whiteout with wingtip strobe scatter, rushing cockpit vapor shells, and refractive procedural windscreen raindrops.

## Visual Showcase

### Weather Presets
| `SkyClear` (SKC) | `GoldenCumulus` (VFR) | `ClearAlpine` (CAVOK) |
| :---: | :---: | :---: |
| ![SkyClear Weather Preset](docs/images/01_weather_sky_clear.png) | ![GoldenCumulus Weather Preset](docs/images/02_weather_golden_cumulus.png) | ![ClearAlpine Weather Preset](docs/images/03_weather_clear_alpine.png) |
| **`OvercastRain` (MVFR)** | **`Thunderstorm` (CB)** | **`ImcStorm` (IFR)** |
| ![OvercastRain Weather Preset](docs/images/04_weather_overcast_rain.png) | ![Thunderstorm Weather Preset](docs/images/05_weather_thunderstorm.png) | ![ImcStorm Weather Preset](docs/images/06_weather_imc_storm.png) |

### Time of Day
| `Dawn` | `Midday` | `Sunset` |
| :---: | :---: | :---: |
| ![Dawn Time of Day](docs/images/07_tod_dawn.png) | ![Midday Time of Day](docs/images/08_tod_midday.png) | ![Sunset Time of Day](docs/images/09_tod_sunset.png) |
| **`Dusk`** | **`Night`** | |
| ![Dusk Time of Day](docs/images/10_tod_dusk.png) | ![Night Time of Day](docs/images/11_tod_night.png) | |

### Storm, Clouds & Flight Effects
| Volumetric Lightning & Rain Curtains | Cockpit Windscreen Rain (Overcast) | Cockpit Windscreen Rain (Thunderstorm) |
| :---: | :---: | :---: |
| ![Volumetric Lightning Strike](docs/images/15_lightning_strike.png) | ![Cockpit Windscreen Rain Overcast](docs/images/16_cockpit_rain_overcast.png) | ![Cockpit Windscreen Rain Thunderstorm](docs/images/17_cockpit_rain_thunderstorm.png) |

## Directory Structure
- `UnrealTail.uproject` — UE 5.8 project file (DX12 / SM6 configured in `Config/DefaultEngine.ini`)
- `Plugins/TailfinAtmosphere/` — Self-contained UE 5.8 runtime plugin
  - `Shaders/Private/` — `TailfinCommon.ush`, `TailfinCloudVolumeCS.usf`, `TailfinCloudRaymarchPS.usf`, `TailfinCloudResolvePS.usf`, `TailfinCloudCompositePS.usf`
  - `Source/TailfinAtmosphere/` — C++ subsystem, `FSceneViewExtensionBase` RDG pipeline, procedural noise/weather generators, CPU density sampler, lightning, precipitation, and `ATailfinAtmosphereActor`
- `docs/Tailfin_Sky_Weather_Cloud_Architecture.md` — Detailed technical documentation of the original `felixpy/tailfin` system
- `docs/UE58_Port_Guide.md` — UE 5.8 architecture mapping, coordinate conversions, build steps, and API reference
- `docs/Unreal_Standard_Atmosphere_Integration.md` — Integration guide for UE 5.8's standard `SkyAtmosphere`, `DirectionalLight`, `SkyLight`, `ExponentialHeightFog`, and Post-Processing/Lumen
- `docs/images/` — Captured UE 5.8 reference screenshots of weather presets, time of day, clouds, lightning, and cockpit rain

## Quick Build (Windows / UE 5.8)
```powershell
& "<UE_5.8_Install>\Engine\Build\BatchFiles\Build.bat" UnrealTailEditor Win64 Development -Project="<path-to>\UnrealTail\UnrealTail.uproject" -WaitMutex -FromMsBuild
```
Then open `UnrealTail.uproject` and drop **`ATailfinAtmosphereActor`** (`Tailfin Atmosphere & Clouds`) into any level.

## Credits & License
- **Original project:** [felixpy/tailfin](https://github.com/felixpy/tailfin) — © 2026 Felix Yang, MIT License. All sky, weather, cloud, lightning, and rain techniques documented and ported here originate from tailfin.
- **This port:** UnrealTail, an Unreal Engine 5.8 C++/HLSL adaptation, also released under the MIT License.

See [LICENSE](LICENSE) for the full text, which keeps the original tailfin copyright notice as the MIT License requires.
