# Integrating `TailfinAtmosphere` with Unreal Engine's Standard Atmosphere System

This guide explains how `TailfinAtmosphere` (`ATailfinAtmosphereActor` + `FTailfinAtmosphereViewExtension`) interacts with Unreal Engine 5.8's native atmosphere, lighting, fog, and post-processing pipeline, and how to configure levels for **Hybrid**, **IBL-Backed**, or **Standalone** operation.

---

## 1. Architecture Comparison & Render Pass Order

### Unreal's Standard Atmosphere Stack
A typical Unreal Engine 5.8 outdoor level uses:
- **`ASkyAtmosphere` (`USkyAtmosphereComponent`)** — Physically-based Rayleigh/Mie/Ozone LUT sky dome and aerial perspective.
- **`ADirectionalLight` (`UDirectionalLightComponent`)** — Sun/moon key light (`bAtmosphereSunLight = true`, Atmosphere Sun Light Index `0`/`1`) that drives `USkyAtmosphereComponent` scattering and volumetric cloud shadows.
- **`ASkyLight` (`USkyLightComponent`)** — Hemisphere IBL (`SLS_CapturedScene`) feeding reflections and diffuse skylight (or Lumen Sky GI).
- **`AVolumetricCloud` (`UVolumetricCloudComponent`)** — UE's material-driven volumetric cloud raymarcher.
- **`AExponentialHeightFog` (`UExponentialHeightFogComponent`)** — Distance/height fog, optionally tinted by `SkyAtmosphere` (`bSupportSkyAtmosphereAffectsHeightFog`).

### How `TailfinAtmosphere` Hooks into the Renderer
`ATailfinAtmosphereActor` registers a render snapshot per tick with `UTailfinAtmosphereSubsystem` (`UWorldSubsystem`), which owns `FTailfinAtmosphereViewExtension` (`FSceneViewExtensionBase`).

In `FTailfinAtmosphereViewExtension::SubscribeToPostProcessingPass`:
1. **Pass Hook**: Subscribes to **`EPostProcessingPass::BeforeDOF`** (after opaque/translucency scene rendering and UE's `SkyAtmosphere` / `Fog`, and **before** Depth of Field, Bloom, Motion Blur, and ACES Tonemapping).
2. **View Filtering**: Only runs on main perspective views (`InView.IsPerspectiveProjection()`). It explicitly **skips**:
   - `bIsPlanarReflection`
   - `bIsReflectionCapture` (including `USkyLightComponent::RecaptureSky()` cubemap captures)
   - `bIsSceneCapture` (`ASceneCapture2D` / `USceneCaptureComponent2D`)
3. **Depth & Sky Classification** (`Shaders/Private/TailfinCloudCompositePS.usf`):
   - Reads `SceneColorTexture` and reversed-Z `SceneDepthTexture` via `LookupDeviceZ(BufferUV)`.
   - Pixels with `DeviceZ <= 1e-6` are classified as **sky** (`SceneDist = TAILFIN_MAX_CLOUD_DIST = 115,000 m`).
   - Solid geometry pixels reconstruct linear world distance in metres using `ConvertFromDeviceZ` and `PrimaryView.ScreenToTranslatedWorld`.
4. **Compositing Order inside `TailfinCloudCompositePS.usf`**:
   1. **Sky Dome** (if `bIsSky && uEnableSkyDome > 0.5`): replaces background sky with `EvalSkyRadiance` (stratospheric limb, Belt of Venus, solar aureole, curved-Earth cirrus, starfield, moon, limb-darkened sun). When `bEnableTailfinSkyDome = false`, the existing UE `SceneColor` sky (e.g. `USkyAtmosphereComponent`) is preserved.
   2. **Analytical Aerial Perspective** (if `!bIsSky && uEnableAerialPerspective > 0.5`): applies slanted-column Rayleigh/Mie haze over solid geometry via `ApplyAerialPerspective`.
   3. **Volumetric Clouds** (if `uCloudsEnabled > 0.5`): composites `ResolvedCloudTexture` (`OutRgb = OutRgb * FinalT + CrispCloudRgb * CloudMask`), with a near-camera fade `CloudMask = smoothstep(2.5, 5.8, SceneDist)` so close cockpit geometry is not occluded.
   4. **IMC Near-Field Vapor Shells**: 3 additive/blended `Detail3DTexture` shells (`2.0 m`, `8.2 m`, `18.5 m` past `uImcNearStart`) when inside dense cloud (`uLocalInCloud > 0.16`).
   5. **Lightning Corona**: angular glow (`pow(Angular, 7)` + `pow(Angular, 195)`) when `uLightningIntensity > 0.0005` and `SceneDist > 124.0 m` (paired with the 3D `UProceduralMeshComponent` bolt and `UPointLightComponent`).
   6. **Procedural Windscreen Rain**: refractive droplets, trails, rivulets, and specular sun/strobe glints masked by cockpit azimuth/elevation and `GlassDistMask = smoothstep(1.6, 2.4, SceneDist)`.

```
UE BasePass + Lights + USkyAtmosphere + UExponentialHeightFog
   │
   ▼  SceneColor + SceneDepth (BeforeDOF)
FTailfinAtmosphereViewExtension
   ├─ Clear sky goes directly to the composite
   ├─ Dense IMC runs only the near march before the composite
   ├─ Other cloudy views run the full pipeline
   │  ├─ Compute: BakeNearField / BakeFarField / BakeNearLight / BakeFarLight
   │  ├─ Pixel:   TailfinCloudRaymarchPS  (raw cloud + meta)
   │  └─ Pixel:   TailfinCloudResolvePS   (Catmull-Rom + Karis YCoCg temporal resolve)
   └─ Pixel:   TailfinCloudCompositePS (Sky? -> Aerial? -> Clouds -> Vapor -> Corona -> Windscreen Rain)
   │
   ▼
DOF -> Bloom -> ACES Tonemapper -> Backbuffer
```

---

## 2. Three Supported Integration Modes

| Mode | `ASkyAtmosphere` in Level? | `bEnableTailfinSkyDome` | `bEnableAerialPerspective` | Best For |
| :--- | :--- | :--- | :--- | :--- |
| **A. Hybrid (UE Sky + Tailfin Clouds)** | Yes | `false` | `false` (use UE SkyAtmosphere / HeightFog) or `true` | Levels using UE's native `USkyAtmosphereComponent` sky/aerial-perspective LUTs while replacing `UVolumetricCloudComponent` with Tailfin's dual-cascade clouds, lightning, and cockpit rain. |
| **B. Tailfin Sky + UE `SkyAtmosphere` IBL** *(Recommended for PBR/Lumen)* | Yes | `true` | `true` | Best visual parity with Tailfin's sky/cirrus/starfield while ensuring `USkyLightComponent::RecaptureSky()` and Lumen Sky GI capture a physically tinted atmosphere hemisphere. |
| **C. Standalone Tailfin** | No | `true` | `true` | Minimal/clean levels or flight scenes where `ATailfinAtmosphereActor` owns sky, clouds, directional sun/moon, skylight, and lightning exclusively. |

> [!NOTE]
> Why **Mode B** works cleanly: `FTailfinAtmosphereViewExtension` ignores `bIsReflectionCapture` and `bIsSceneCapture` views. Therefore, having an `ASkyAtmosphere` in the level does **not** show through the main camera when `bEnableTailfinSkyDome = true`, yet `SkyLight->RecaptureSky()` (called automatically by `ATailfinAtmosphereActor::StepAtmosphere`) captures `ASkyAtmosphere`'s hemisphere for accurate ambient bounce and reflections on PBR materials.

| Mode A: Hybrid (UE `SkyAtmosphere` + Tailfin Clouds) | Mode B: Tailfin Sky + UE IBL |
| :---: | :---: |
| ![Hybrid UE SkyAtmosphere with Tailfin Clouds](images/14_clouds_hybrid_ue_sky.png) | ![Tailfin Sky Dome with Volumetric Clouds](images/02_weather_golden_cumulus.png) |
| `bEnableTailfinSkyDome = false`, `bEnableAerialPerspective = false` — UE `USkyAtmosphereComponent` sky behind Tailfin volumetric clouds | `bEnableTailfinSkyDome = true`, `bEnableAerialPerspective = true` — same camera/preset with Tailfin sky dome, cirrus, and aerial perspective |

---

## 3. Component-by-Component Integration Guide

### 3.1 `USkyAtmosphereComponent` (`ASkyAtmosphere`)
When using **Mode A** or **Mode B**, align Unreal's planetary geometry with Tailfin's constants (`TailfinConstants::EarthRadiusM = 6371000.0f`, sea level `Y_tf = 0` $\leftrightarrow$ `Z_ue = 0`):

- **`TransformMode`**: `ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin`
  - Places the planet surface at `Z_ue = 0` (`X_ue, Y_ue` origin), matching Tailfin's `EARTH_RADIUS_M` curvature dip `sqrt(2 * Alt / EarthRadiusM)`.
- **`BottomRadius`**: `6371.0` (km).
- **`AtmosphereHeight`**: `60.0`–`80.0` km (UE default `60.0` km).
- **`AerialPespectiveViewDistanceScale`**: Leave at `1.0` in Mode A (with `bEnableAerialPerspective = false` on `ATailfinAtmosphereActor`) or set to `0.0` if you prefer Tailfin's `ApplyAerialPerspective` (`bEnableAerialPerspective = true`).

### 3.2 `UDirectionalLightComponent` (Sun & Moon)
`ATailfinAtmosphereActor` owns `SunDirectionalLight` (`UDirectionalLightComponent`):
- `bAtmosphereSunLight = true` (default Atmosphere Sun Light Index `0`).
- `bCastVolumetricShadow = true`.
- Every tick, `StepAtmosphere` computes `KeyDirTF` and rotates `SunDirectionalLight` to `-TailfinDirToUE(KeyDirTF)`.
- **Remove or disable any separate `ADirectionalLight` actor** from the level; otherwise two directional lights will illuminate the world and compete for Atmosphere Sun Light Index `0`.

**Daylight Attenuation & Cloud Shadows**:
`ATailfinAtmosphereActor` evaluates `AircraftLightTransmission` at the primary camera and scales `SunDirectionalLight->Intensity` by `FMath::Min(Transmission, 1.0f - LocalInCloudSmooth * 0.88f)`. This dims sunlight across the entire world when the primary camera enters clouds. In split screen, secondary views calculate their own sky colors, cloud contact and cockpit effects while sharing the same directional light and SkyLight.

**Night / Moonlight Behavior (`SunElevationDeg < -4.0°`)**:
In `ATailfinAtmosphereActor::StepAtmosphere`:
- Below `-4°` sun elevation, `KeyDirTF` switches directly to `TailfinConstants::GetMoonDirectionTF()` (`(-0.53, 0.29, -0.795)` normalized in Tailfin space, ~`+16.8°` elevation). `Moonlight = 1.0 - SmoothStep(SunElevationDeg, -11, -4)` ramps the intensity to full moonlight at `-11°`. The directional light uses `FLinearColor(0.52, 0.68, 1.0)` at `0.41 * Moonlight * ImcSunAtten * SunVisibility` lux.
- **Hybrid Mode A Caveat**: Because `SunDirectionalLight` has `bAtmosphereSunLight = true`, rotating it above the horizon along `MoonDirTF` at night causes UE's `USkyAtmosphereComponent` to evaluate a low-intensity blue daytime sky along the moon vector if `bEnableTailfinSkyDome = false`. In Mode A with night transitions, either keep `bEnableTailfinSkyDome = true` at night (`SunElevationDeg < -3°`), or split the moon onto a second `UDirectionalLightComponent` with `AtmosphereSunLightIndex = 1` / `bAtmosphereSunLight = false`.

![Night Sky and Moonlit Volumetric Clouds](images/11_tod_night.png)

*`SunElevationDeg = -12°` (`Night` preset): Tailfin night sky, procedural starfield, and moon-aligned directional illumination.*

### 3.3 `USkyLightComponent`
`ATailfinAtmosphereActor` owns `SkyLight` (`USkyLightComponent`):
- `SourceType = ESkyLightSourceType::SLS_CapturedScene`
- `bRealTimeCapture = false` (driven manually to match Tailfin's throttled PMREM rebuilds)
- `StepAtmosphere` updates `SkyLight->SetLightColor(SkyTint)` (blended toward lightning flash tint `(0.71, 0.82, 1.0)` during strikes) and `SetIntensity(HemiIntensity * EnvScale)`, and calls `SkyLight->RecaptureSky()` when the weather preset changes, `|ElDelta| > 6°`, or sun movement exceeds threshold (`>= 0.5°` below `8°` elevation, `>= 2°` above, or `> 4°` azimuth) throttled to `0.16 s`.
- **Remove any duplicate `ASkyLight`** in the level. Ensure `SkyLight->bLowerHemisphereIsBlack` and level ground geometry match your desired ground bounce.

### 3.4 `UVolumetricCloudComponent` (`AVolumetricCloud`)
**Disable or remove `AVolumetricCloud`** from the level. `TailfinAtmosphere` already raymarches its Near (`256×256×56 @ 160 m`) and Far (`208×208×32 @ 1200 m`) cloud cascades and composites them in `BeforeDOF`. Running UE's `UVolumetricCloudComponent` simultaneously wastes GPU budget and causes z-independent overlapping cloud decks.

### 3.5 `UExponentialHeightFogComponent` (`AExponentialHeightFog`)
To prevent **double atmospheric haze**:
- **Using Tailfin's Aerial Perspective** (recommended when matching Tailfin weather presets such as `ClearAlpine`, `OvercastRain`, `ImcStorm`): remove `AExponentialHeightFog` or set its opacity to `0`, and keep `bEnableAerialPerspective = true`.
- **Using UE's `ExponentialHeightFog`**: set `bEnableAerialPerspective = false` on `ATailfinAtmosphereActor` and enable `bSupportSkyAtmosphereAffectsHeightFog` in Project Settings (`r.SupportSkyAtmosphereAffectsHeightFog=1`) alongside `ASkyAtmosphere`. Note that UE's height fog will not automatically inherit `CurrentStyle.AerialExtinction` or `ImcStorm` whiteout density unless driven via Blueprint/C++ from `ATailfinAtmosphereActor`.

### 3.6 Post-Processing, Exposure & Lumen
In `Config/DefaultEngine.ini`:
```ini
[/Script/Engine.RendererSettings]
r.SupportSkyAtmosphere=True
r.DefaultFeature.AutoExposure=False
r.DefaultFeature.AutoExposure.Method=0
r.DefaultFeature.Bloom=True
r.DefaultFeature.MotionBlur=False
```
- **Exposure**: `TailfinAtmosphere` outputs scene-referred linear radiance tuned for **manual exposure** (`AutoExposureBias = 0.0`, `AutoExposureApplyPhysicalCameraExposure = false`) or clamped auto-exposure. If your level uses physical camera exposure (`EV100 ~ 14–16` for `100,000 lux` UE directional sun), note that `ATailfinAtmosphereActor` drives `SunDirectionalLight` in the `0.4–4.4` intensity range (not `100,000 lux`), so an unbound `APostProcessVolume` with `AutoExposureMethod = AEM_Manual` and `AutoExposureBias = 0.0` (or `MinEV100/MaxEV100` centered near `0`) gives immediate, calibrated results.
- **Bloom**: Keep Bloom enabled so the limb-darkened HDR sun disc, silver linings, wingtip strobes, and 3D lightning bolts bloom naturally after `BeforeDOF`.
- **Lumen**: Lumen Global Illumination and Reflections work out of the box with `SunDirectionalLight`, `SkyLight`, and `ASkyAtmosphere`. Because `FTailfinAtmosphereViewExtension` is a screen-space `BeforeDOF` pass, Lumen's surface cache does not see Tailfin's clouds; `SkyLight` + `ASkyAtmosphere` provide the sky GI hemisphere, while `ATailfinAtmosphereActor` modulates `SunDirectionalLight` and `SkyLight` intensity from CPU cloud optical depth (`AircraftLightTransmission`).

### 3.7 Coordinate System & Large Worlds
`TailfinMath` maps UE coordinates (`Z`-up, `cm`) to Tailfin local space (`Y`-up, `m`) via:
- `X_tf = X_ue * 0.01`
- `Y_tf = Z_ue * 0.01` (altitude above sea level `Z_ue = 0`)
- `Z_tf = -Y_ue * 0.01`

For large-world flights or world-origin rebasing:
- Call `ATailfinAtmosphereActor::ShiftOrigin(ShiftEastMeters, ShiftSouthMeters)` when rebasing UE world origin so cloud wind offsets, hero clearance anchor, lightning discharge cells, and precipitation scroll remain seamless.
- Call `ATailfinAtmosphereActor::ResetWeatherOrigin(AircraftPosUE, LatitudeDeg, LongitudeDeg)` to anchor weather patterns to geographic coordinates.

---

## 4. Quick-Start Setup Recipes

### Recipe 1: Hybrid Level in Editor (UE `SkyAtmosphere` + Tailfin Clouds & Weather)
1. Start from an empty or outdoor UE 5.8 level with terrain/ocean placed around `Z = 0`.
2. Delete any existing `DirectionalLight`, `SkyLight`, `VolumetricCloud`, and `ExponentialHeightFog` actors.
3. Keep (or add) **`SkyAtmosphere`**:
   - Set **Transform Mode** to `Planet Top At Absolute World Origin`.
   - Set **Ground Radius** (`BottomRadius`) to `6371.0`.
4. Place **`Tailfin Atmosphere & Clouds`** (`ATailfinAtmosphereActor`).
5. Choose your sky mode on `ATailfinAtmosphereActor`:
   - **Tailfin Sky + UE IBL (Recommended)**: `bEnableTailfinSkyDome = true`, `bEnableAerialPerspective = true`.
   - **UE `SkyAtmosphere` Sky Dome + Tailfin Clouds**: `bEnableTailfinSkyDome = false`, `bEnableAerialPerspective = false` (uses UE's sky + aerial perspective behind Tailfin clouds).
6. Add an unbound **`PostProcessVolume`** (`Infinite Extent (Unbound) = true`) with **Metering Mode** = `Manual` and **Exposure Compensation** = `0.0`.

### Recipe 2: Runtime Switching via C++ or Blueprint
```cpp
// Switch the weather style immediately. Local cloud and windscreen effects update on tick.
AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::Thunderstorm);
AtmosphereActor->CloudCoverage = 0.72f;

// Switch time of day preset (Dawn, Midday, Sunset, Dusk, Night)
AtmosphereActor->SetTimeOfDayPreset(ETailfinTimeOfDayPreset::Sunset);

// Enable Hybrid UE SkyAtmosphere sky dome while keeping Tailfin clouds
AtmosphereActor->bEnableTailfinSkyDome = false;
AtmosphereActor->bEnableAerialPerspective = false;

// Trigger an immediate lightning discharge ahead of the camera/aircraft
AtmosphereActor->TriggerLightningStrike(0);

// Enable cockpit rain + windscreen droplets
AtmosphereActor->bCockpitMode = true;
AtmosphereActor->AircraftVelocityUE = FVector(10800.0, 0.0, 0.0); // 108 m/s along +X
```

| `TriggerLightningStrike()` (`Thunderstorm` at Dusk) | `bCockpitMode = true` Windscreen Rain (`Thunderstorm`) |
| :---: | :---: |
| ![Lightning Strike in Thunderstorm](images/15_lightning_strike.png) | ![Cockpit Windscreen Rain in Thunderstorm](images/17_cockpit_rain_thunderstorm.png) |

---

## 5. Troubleshooting

| Symptom | Likely Cause | Fix |
| :--- | :--- | :--- |
| **Washed-out or double distance haze** | Both `UExponentialHeightFogComponent` / `USkyAtmosphereComponent` aerial perspective and Tailfin `bEnableAerialPerspective` are active. | Set `bEnableAerialPerspective = false` when using UE fog/aerial perspective, or remove `AExponentialHeightFog` when `bEnableAerialPerspective = true`. |
| **Black PBR reflections or missing ambient GI** | No `ASkyAtmosphere` in the level for `SkyLight->RecaptureSky()` to sample, or `SkyLight` hasn't recaptured. | Keep an `ASkyAtmosphere` in the level (Mode B), or ensure `SkyLight->RecaptureSky()` runs after lighting/sky changes. |
| **Two overlapping cloud layers** | Level still contains UE's `AVolumetricCloud`. | Delete or hide `AVolumetricCloud`. |
| **Scene is way too dark or blown out white** | Physical camera exposure (`EV100 ~ 15`) applied to `SunDirectionalLight` (`Intensity ~ 3.5`). | Use `PostProcessVolume` with `AEM_Manual`, `AutoExposureBias = 0.0`, `AutoExposureApplyPhysicalCameraExposure = false` (or adjust EV100 range). |
| **Bright blue horizon at night in Hybrid Mode A** | `SunDirectionalLight` flips to `MoonDirTF` (`+16.8°` elevation) when `SunElevationDeg < -4°`, driving `USkyAtmosphereComponent`. | Enable `bEnableTailfinSkyDome = true` for night scenes, or separate moonlight from `bAtmosphereSunLight`. |
| **`SceneCapture2D` / Planar Reflection lacks Tailfin clouds** | `FTailfinAtmosphereViewExtension` intentionally skips `bIsSceneCapture`, `bIsReflectionCapture`, and `bIsPlanarReflection`. | Capture from the main perspective view (`FScreenshotRequest::RequestScreenshot`). Enabling additional views requires [isolating their temporal history](Plugin_Audit.md#findings-and-verification). |
| **Windscreen rain droplets don't appear** | `bCockpitMode` is `false`, `Wetness <= 0.008`, or solid geometry is closer than `2.4 m` (`GlassDistMask = smoothstep(1.6, 2.4, SceneDist)`). | Set `bCockpitMode = true` in a rainy preset (`OvercastRain`, `Thunderstorm`, `ImcStorm`), tick for ~2 seconds so `Wetness` builds, and keep the windscreen area unobstructed past `2.4 m`. |
