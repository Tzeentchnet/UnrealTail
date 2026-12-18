# Unreal Engine 5.8 Port Guide (`TailfinAtmosphere`)

This guide documents the Unreal Engine 5.8 C++ and HLSL implementation of **`felixpy/tailfin`**'s sky, weather, and volumetric cloud system in `Plugins/TailfinAtmosphere/`.

---

## 1. Source Mapping: Tailfin (TypeScript / TSL) -> UE 5.8 (C++ / HLSL)

| Tailfin Source (`src/`) | UE 5.8 Counterpart (`Plugins/TailfinAtmosphere/`) | Notes |
| :--- | :--- | :--- |
| `config/weather.presets.ts` | `Public/TailfinWeatherTypes.h`<br>`Private/TailfinWeatherPresets.cpp` | All 6 `ETailfinWeatherPreset` & 5 `ETailfinTimeOfDayPreset` definitions + `BlendWeatherStyleInPlace` |
| `config/celestial.ts` | `Public/TailfinWeatherTypes.h` (`GetMoonDirectionTF`) | Exact fixed moon vector |
| `atmosphere/sky-shader.ts` | `Public/TailfinSkyPalette.h`<br>`Private/TailfinSkyPalette.cpp`<br>`Shaders/Private/TailfinCommon.ush` | CPU palette (`FLinearColor::FromSRGBColor`) + HLSL `EvalSkyRadiance` & `ApplyAerialPerspective` |
| `atmosphere/clouds/cloud-noise.ts`<br>`atmosphere/clouds/cloud-sampling.ts` | `Public/TailfinCloudNoise.h`<br>`Private/TailfinCloudNoise.cpp` | Deterministic `FMulberry32` generation of `Noise3D` (96³), `Detail3D` (64³), `WeatherMap` (256²), `BlueNoise` (64²), and `SUBPIXEL[8]` |
| `atmosphere/atmosphere-uniforms.ts`<br>`atmosphere/weather-lighting.ts` | `Private/TailfinCloudNoise.cpp` (`SampleCloudDensityOnCpu`, `AircraftLightTransmission`) | Exact CPU parity for cockpit in-cloud detection and aircraft shadow transmission |
| `atmosphere/clouds/cloud-density-shader.ts`<br>`atmosphere/clouds/cloud-volume.ts` | `Shaders/Private/TailfinCommon.ush` (`EvalCloudField`)<br>`Shaders/Private/TailfinCloudVolumeCS.usf` | Compute shaders `BakeCloudFieldCS` & `BakeCloudLightCS` for Near (256×256×56) and Far (208×208×32) cascades |
| `atmosphere/clouds/cloud-raymarch-shader.ts`<br>`atmosphere/clouds/cloud-scattering.ts`<br>`atmosphere/clouds/cloud-shafts.ts` | `Shaders/Private/TailfinCloudRaymarchPS.usf` | 132-step adaptive raymarcher, IMC blind loop, 3-lobe HG phase, crepuscular shafts, rain curtains |
| `atmosphere/clouds/cloud-raymarch-pass.ts`<br>`atmosphere/clouds/cloud-resolve-shader.ts`<br>`atmosphere/clouds/cloud-history.ts` | `Public/TailfinAtmosphereViewExtension.h`<br>`Private/TailfinAtmosphereViewExtension.cpp`<br>`Shaders/Private/TailfinCloudResolvePS.usf` | RDG `EPostProcessingPass::BeforeDOF` hook, ping-pong pooled targets, 5-tap Catmull-Rom + Karis YCoCg AABB resolve |
| `atmosphere/clouds/cloud-composite-shader.ts`<br>`atmosphere/weather/windshield-rain.ts` | `Shaders/Private/TailfinCloudCompositePS.usf` | Sky background, aerial perspective, cloud composite, 3-shell vapor tunnel, lightning corona, procedural windscreen rain |
| `atmosphere/weather/leader.ts`<br>`atmosphere/weather/lightning-pass.ts` | `Public/TailfinLightning.h`<br>`Private/TailfinLightning.cpp` | `SampleStormFlash`, `BuildDischarge`, and `UProceduralMeshComponent` 3D forked lightning ribbons |
| `atmosphere/weather/flight-precipitation.ts`<br>`atmosphere/wing-lights.ts` | `Public/TailfinPrecipitation.h`<br>`Private/TailfinPrecipitation.cpp` | Wind-advected rain/vapor scroll, wetness rise/dry state, cockpit inverse basis, wingtip strobes |
| `atmosphere/atmosphere-system.ts`<br>`atmosphere/atmosphere-rig.ts` | `Public/TailfinAtmosphereSubsystem.h`<br>`Public/TailfinAtmosphereActor.h`<br>`Private/TailfinAtmosphereActor.cpp` | Drop-in `ATailfinAtmosphereActor` driving Directional Sun/Moon light, SkyLight recapture, Lightning PointLight, and RDG snapshot |

---

## 2. Coordinate & Depth Conversions

All internal atmosphere, noise, cascade, and raymarch math runs in **Tailfin Y-up metres** so every physical constant (`EARTH_RADIUS_M = 6,371,000`, `WEATHER_WORLD_SPAN = 64,000`, `1400m..18500m` cloud decks) matches the reference project 1:1. Conversions happen cleanly at the UE boundary:

- **UE World (cm, Z-up left-handed) -> Tailfin (m, Y-up right-handed):**
  - `X_tf = X_ue * 0.01`
  - `Y_tf = Z_ue * 0.01`
  - `Z_tf = -Y_ue * 0.01`
- **Ray Reconstruction from UE SceneDepth (Reversed-Z):**
  - Samples `LookupDeviceZ(BufferUV)` from `SceneTexturesStruct.SceneDepthTexture`.
  - Pixels with `DeviceZ <= 1e-6` are treated as sky background (`MAX_CLOUD_DIST = 115,000 m`).
  - Solid pixels convert `ConvertFromDeviceZ(DeviceZ)` through `PrimaryView.ScreenToTranslatedWorld` to recover exact world distance in metres.
- **Temporal Reprojection (`uPrevViewProj`):**
  - Built per view as `TFToUE * ViewProjectionMatrix` (UE row-vector convention) so `mul(float4(worldCloudPosTF, 1), uPrevViewProj)` directly produces previous-frame clip coordinates.

---

## 3. Building & Using in UE 5.8

### 3.1 Build Requirements
- **Unreal Engine**: `5.8.4` (`E:\EpicGames\UE_5.8`)
- **IDE / Toolchain**: Visual Studio 2022 (`Microsoft.VisualStudio.Component.VC.Tools.x86.x64`) with Windows SDK & DirectX 12 SM6 enabled (`Config/DefaultEngine.ini`).

Build from PowerShell:
```powershell
& "E:\EpicGames\UE_5.8\Engine\Build\BatchFiles\Build.bat" UnrealTailEditor Win64 Development -Project="f:\GitHub\UnrealTail\UnrealTail.uproject" -WaitMutex -FromMsBuild
```

### 3.2 Quick Start in Any Level
1. Open `UnrealTail.uproject` in Unreal Engine 5.8.
2. Place **`Tailfin Atmosphere & Clouds`** (`ATailfinAtmosphereActor`) into your level (or spawn it at runtime).
3. Remove or disable any existing `DirectionalLight`, `SkyLight`, or `SkyAtmosphere` in the level if you want `ATailfinAtmosphereActor` to own the sky dome and lighting exclusively. (Alternatively, uncheck `bEnableTailfinSkyDome` on the actor to composite Tailfin's volumetric clouds and weather over Unreal's native `SkyAtmosphere` — see [Unreal_Standard_Atmosphere_Integration.md](./Unreal_Standard_Atmosphere_Integration.md) for full Hybrid, IBL-Backed, and Standalone setup details.)
4. Use the **Details** panel (works live in the Editor viewport via `ShouldTickIfViewportsOnly() = true`):
   - **Weather Preset**: `SkyClear`, `GoldenCumulus`, `ClearAlpine`, `OvercastRain`, `Thunderstorm`, `ImcStorm`.
   - **Time Of Day**: Toggle `bUseTimeOfDayPreset` (`Dawn`, `Midday`, `Sunset`, `Dusk`, `Night`) or scrub `SunElevationDeg` (`-12..75`) and `SunAzimuthDeg` (`0..360`).
   - **Cloud Coverage**: `0.0..1.0`.
   - **Cockpit Rain Test**: Enable `bCockpitMode` with `OvercastRain`, `Thunderstorm`, or `ImcStorm` to preview procedural refractive windscreen raindrops and in-cloud vapor shreds (see [Captured UE 5.8 Reference Views](#5-captured-ue-58-reference-views)).

### 3.3 Blueprint & C++ API
- `SetWeatherPreset(ETailfinWeatherPreset)`
- `SetTimeOfDayPreset(ETailfinTimeOfDayPreset)`
- `ShiftOrigin(float ShiftEastMeters, float ShiftSouthMeters)` — call when rebasing world origin on large-world flights.
- `ResetWeatherOrigin(FVector AircraftPosUE, double LatitudeDeg, double LongitudeDeg)`
- `SampleCloudDensityAtLocationUE(FVector WorldPosUE)` — exact CPU-side density query for turbulence, cockpit IMC detection, or gameplay triggers.
- `GetRainIntensity()`, `GetRainWetness()`, `GetLightningStrikeCount()`, `GetLightningFlashIntensity()`, `GetWindVelocityUE()`.

---

## 4. Performance & Quality Tuning
- `CloudResolutionScale` (default `0.74`): Scale factor for the raw raymarch pass. Lower to `0.5` for higher frame rates at 4K.
- `MaxCloudRawLongEdge` (default `1280`): Caps the raymarch render target long edge.
- `MaxCloudResolveEdge` (default `2304`): Caps the temporal resolve target long edge.
- `bEnableAerialPerspective`: Toggle analytical Rayleigh/Mie slanted-column haze over scene geometry.
- `bReduceFlashes`: Replaces full-brightness lightning channel flashes with soft luminance pulses (`time.soft`).

---

## 5. Captured UE 5.8 Reference Views

The reference captures below were generated in UE 5.8 using `/Game/Maps/TailfinAtmosphereTest` and `ATailfinTestSceneActor` (`-CaptureTailfinScreenshots`).

### Cloud Deck Perspectives
| Below Cloud Deck (`1500 m`) | Above Cloud Deck (`9400 m`) |
| :---: | :---: |
| ![Below Cloud Deck](images/12_clouds_below_deck.png) | ![Above Cloud Deck](images/13_clouds_above_deck.png) |
| `GoldenCumulus`, `0.72` coverage, looking up into cloud bases | `GoldenCumulus`, `0.75` coverage, stratospheric gradient & curved-Earth cirrus |

### Cockpit Mode (`bCockpitMode = true`)
| `OvercastRain` | `Thunderstorm` |
| :---: | :---: |
| ![Cockpit Rain Overcast](images/16_cockpit_rain_overcast.png) | ![Cockpit Rain Thunderstorm](images/17_cockpit_rain_thunderstorm.png) |
| Procedural windscreen droplets, rivulets, and cockpit frame (`GlassDistMask`) | Windscreen refraction, rain curtains, and lightning illumination |
