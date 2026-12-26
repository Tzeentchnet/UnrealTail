# UnrealTail — Unreal Engine 5.8 Sky, Weather & Volumetric Cloud System

An **Unreal Engine 5.8** C++ + HLSL RDG port and technical documentation of the procedural sky, weather, lightning, windshield rain, and dual-cascade volumetric cloud system from **[tailfin](https://github.com/felixpy/tailfin)** by Felix Yang.

> **Credit:** This is an unofficial port and is not affiliated with or endorsed by the tailfin project. The original rendering techniques, weather presets, and shader design come from **[felixpy/tailfin](https://github.com/felixpy/tailfin)**, a WebGPU flight simulator for the browser, released under the MIT License. If you find this useful, please star and support the original project.

![Above the Volumetric Cloud Deck at Sunset](docs/images/13_clouds_above_deck.png)

## Features
- **6 Weather Presets** (`SkyClear`, `GoldenCumulus`, `ClearAlpine`, `OvercastRain`, `Thunderstorm`, `ImcStorm`) and five time-of-day presets. Weather switches immediately. High-coverage cumulus tops and local in-cloud effects ease over time.
- **Physical Sky & Celestial Rendering**: Stratospheric limb glow, Belt of Venus anti-solar band, Mie solar aureole, curved-Earth sheared cirrus ice sheet, procedural starfield, moon disc/halo, limb-darkened HDR sun disc, and analytical slanted-column aerial perspective.
- **Dual-Cascade 3D Volumetric Clouds**: Compute-baked Near (`256×256×56 @ 160m`) and Far (`208×208×32 @ 1200m`) cascades with 18-step optical depth pre-integration, 132-step adaptive raymarching, 4-octave curl-warped detail erosion, 3-lobe Henyey-Greenstein scattering, crepuscular rays, and rain curtains.
- **Temporal Super-Resolution Resolve**: 5-tap Catmull-Rom history reprojection, 3×3 depth-aware bilateral filtering, Karis-weighted `YCoCg` variance clipping, wind advection, and disocclusion rejection.
- **Storm & Flight Effects**: Fractal forked 3D lightning bolts + volumetric cloud scatter + post-history corona, 18-step dense IMC whiteout with wingtip strobe scatter and no temporal resolve, rushing cockpit vapor shells, and refractive procedural windscreen raindrops.

See the [plugin audit and feature comparison](docs/Plugin_Audit.md) for source checks, known limitations and suggested improvements. The port matches Tailfin’s preset values and cascade dimensions. Upstream also renders exterior precipitation, samples clouds for surface shadows and reflections, and reuses overlapping regions when cascades move.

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

### Cloud sampling comparison

Both images show frame 40 of the same Golden Cumulus flight at 1,920 × 1,080. Click either image for the original PNG. To inspect the sunlit cloud edge, open [the comparison slider](docs/cloud-comparison.html) in a browser from a local checkout.

| Full sampling · `r.Tailfin.Interleave 0` | Interleaved · `r.Tailfin.Interleave 1` |
| :---: | :---: |
| [![Full sampling over the mountains](docs/images/21_clouds_full.png)](docs/images/21_clouds_full.png) | [![Same view with alternating cloud columns](docs/images/22_clouds_interleaved.png)](docs/images/22_clouds_interleaved.png) |
| 1,421 columns every frame | 711 columns here, alternating with 710 on stable frames |

Interleaving cut **median GPU time for the three Tailfin passes by 40%** in this test. The timings come from six stationary samples per mode before the flight on UE 5.8.4, D3D12 and an RTX 5070.

| Median GPU time | Full | Interleaved | Reduction |
| --- | ---: | ---: | ---: |
| Cloud raymarch | 2.504 ms | 1.406 ms | 44% |
| Raymarch + resolve + composite | 2.735 ms | 1.646 ms | 40% |

Interleaving is experimental and off by default. The test raised `MaxCloudRawLongEdge` to 1920 at the default 0.74 scale. The default cap at 16:9 falls below the activation threshold. See the [audit](docs/Plugin_Audit.md#alternating-cloud-columns) for image differences, timing spikes and reproduction steps.

### Split-Screen Weather

Both players share the same `OvercastRain` preset. Player one (top) flies in cloud at 4,400 m with rain on the windscreen. Player two (bottom) sees the cloud tops through dry glass at 9,000 m.

![Split-screen comparison of a rain-streaked windscreen in cloud and a clear view over the cloud deck](docs/images/18_split_screen_weather.png)

## Directory Structure
- `UnrealTail.uproject` — UE 5.8 project file (DX12 / SM6 configured in `Config/DefaultEngine.ini`)
- `Plugins/TailfinAtmosphere/` — Self-contained UE 5.8 runtime plugin
  - `Shaders/Private/` — `TailfinCommon.ush`, `TailfinCloudVolumeCS.usf`, `TailfinCloudRaymarchPS.usf`, `TailfinCloudResolvePS.usf`, `TailfinCloudCompositePS.usf`
  - `Source/TailfinAtmosphere/` — C++ subsystem, `FSceneViewExtensionBase` RDG pipeline, procedural noise/weather generators, CPU density sampler, lightning, precipitation, and `ATailfinAtmosphereActor`
- `docs/Tailfin_Sky_Weather_Cloud_Architecture.md` — Detailed technical documentation of the original `felixpy/tailfin` system
- `docs/UE58_Port_Guide.md` — UE 5.8 architecture mapping, coordinate conversions, build steps, and API reference
- [UE 5.9 port guide](docs/UE59_Port_Guide.md) — Proposed native Volumetric Cloud integration, compatibility checks and a possible Epic contribution. No UE 5.9 build has been tested.
- `docs/Unreal_Standard_Atmosphere_Integration.md` — Integration guide for UE 5.8's standard `SkyAtmosphere`, `DirectionalLight`, `SkyLight`, `ExponentialHeightFog`, and Post-Processing/Lumen
- `docs/images/` — Captured UE 5.8 reference screenshots of weather presets, time of day, clouds, lightning, cockpit rain and split-screen weather

## Quick Build (Windows / UE 5.8)
```powershell
& "<UE_5.8_Install>\Engine\Build\BatchFiles\Build.bat" UnrealTailEditor Win64 Development -Project="<path-to>\UnrealTail\UnrealTail.uproject" -WaitMutex -FromMsBuild
```
Then open `UnrealTail.uproject` and drop **`ATailfinAtmosphereActor`** (`Tailfin Atmosphere & Clouds`) into any level.

## Credits & References

### Project credits

- **[Tailfin](https://github.com/felixpy/tailfin)** by Felix Yang (© 2026, [MIT](https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/LICENSE)) is the source of this port’s sky, weather, clouds, lightning and windscreen effects. The audit compares [revision `31aee65`](https://github.com/felixpy/tailfin/tree/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere).
- **[Cloud Lab](https://github.com/lovisdotio/cloud-lab)** by Lovis Odin. [Tailfin’s architecture notes](https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/docs/architecture.md) credit its [lighting cache](https://github.com/lovisdotio/cloud-lab/blob/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3/engine/bake.glsl) and [scattering model](https://github.com/lovisdotio/cloud-lab/blob/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3/engine/trace.glsl).
- **UnrealTail** by Tzeentchnet (© 2026) adapts Tailfin to Unreal Engine 5.8 using C++, HLSL and RDG. The [MIT license](LICENSE) retains Felix Yang’s copyright notice.

### Engines and plugins

These comparisons inform the [proposed improvements](docs/Plugin_Audit.md#features-to-adapt). They add no plugin dependencies.

| Reference | Feature studied |
| --- | --- |
| Epic Games · [Volumetric Cloud](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-cloud-component-in-unreal-engine) and [Light Functions](https://dev.epicgames.com/documentation/unreal-engine/using-light-functions-in-unreal-engine) | Projected cloud shadows, shadow extent and separate reflection budgets |
| Dmitry Karpukhin · [Sky Creator](https://dmkarpukhin.com/docs/sky-creator/) for Unreal | Editable weather assets, Blueprint interpolation, Sequencer and Niagara precipitation |
| [Ultra Dynamic Sky / Ultra Dynamic Weather 8.1](https://ultradynamicsky.com/Documentation/V8/8-1) for Unreal | Global and local weather, spline override volumes and radial storms |
| jiaozi158 · [UnityVolumetricCloudsURP](https://github.com/jiaozi158/UnityVolumetricCloudsURP/blob/26c59bd371cc2af7b70741f6aea01adfdc8cc7bc/Assets/VolumetricClouds/VolumetricCloudsURP.cs) | Optional reflection probe rendering and cloud shadows projected through the main light’s cookie |

### Rendering research

- Antoine Bouthors et al. (2008), [Interactive Multiple Anisotropic Scattering in Clouds](https://www-evasion.imag.fr/Publications/2008/BNMBC08/clouds.pdf). A reference for evaluating cloud lighting across scattering orders.
- Sébastien Hillaire (2020), [A Scalable and Production Ready Sky and Atmosphere Rendering Technique](https://doi.org/10.1111/cgf.14050). A basis for comparing the hybrid sky and analytical aerial perspective at altitude.
- Lei Yang, Shiqiu Liu and Marco Salvi (2020), [A Survey of Temporal Antialiasing Techniques](https://doi.org/10.1111/cgf.14018). History validation and reconstruction during motion and disocclusion.
- Andrew Schneider, Guerrilla (SIGGRAPH 2023 course), [Nubis³](https://advances.realtimerendering.com/s2023/Nubis%20Cubed%20%28Advances%202023%29.pdf). Accelerating voxel cloud ray marches with compressed signed distance fields.
