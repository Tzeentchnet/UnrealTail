# Tailfin Sky, Weather, and Volumetric Cloud System Architecture

This document explains the rendering, simulation, and shader architecture of **`felixpy/tailfin`**'s sky, weather, and volumetric cloud system (`src/atmosphere/` and `src/config/weather.presets.ts`).

This describes the design used for the initial port. The [plugin audit](Plugin_Audit.md#upstream-feature-comparison) compares the UE implementation with a pinned upstream revision, including changes to cloud motion, lighting and sampling.

---

## 1. High-Level Pipeline

Tailfin renders its sky, volumetric clouds, atmospheric scattering, lightning, and cockpit weather effects using Three.js WebGPU (`THREE.WebGPURenderer`) and Three.js Shading Language (`three/tsl`). Every frame flows through a coordinated CPU + Compute + Screen-Space Post-Process pipeline:

```mermaid
flowchart TD
    A["CPU Frame Update<br/>atmosphere-system.ts"] --> B["Blend WeatherStyle<br/>dt exponential 3.4/s"]
    A --> C["Update SkyPalette & Sun/Moon<br/>sky-shader.ts + atmosphere-rig.ts"]
    A --> D["Sample CPU Cloud Density & Transmission<br/>sampleCloudDensityOnCpu + aircraftLightTransmission"]
    A --> E["Step Lightning, Rain, Vapor & Windshield<br/>lightning-pass.ts + flight-precipitation.ts"]
    B --> F["Compute Cascade Bake<br/>Near 256x256x56 @ 160m<br/>Far 208x208x32 @ 1200m"]
    F --> G["Volumetric Raymarch Pass<br/>0.74x res, max 1280px, MRT"]
    G --> H["Temporal Resolve Pass<br/>Catmull-Rom + Karis YCoCg AABB"]
    E --> I["Final Composite Pass<br/>Clouds + Vapor + Lightning + Windshield Rain"]
    H --> I
```

### Coordinate System
- Tailfin operates in a right-handed **Y-up metre** coordinate system:
  - `+X` = East
  - `+Y` = Up (altitude above sea level)
  - `-Z` = North
- Planet radius is `EARTH_RADIUS_M = 6,371,000` m (`EARTH_CURVATURE_FACTOR = 0.5 / 6371000`).
- Local terrain origin recentring calls `shiftOrigin(shiftX, shiftZ)` to preserve continuous wind advection (`uWindOffset`), precipitation wrapping (`uParticleOrigin`), lightning coordinates, and cloud temporal reprojection (`cloudHistory.rebase`).

---

## 2. Weather & Time-of-Day Presets

### 2.1 Time of Day Presets (`src/config/weather.presets.ts`)
Solar elevation is clamped to `[-12°, +65°]` (`SOLAR_MIN_DEG = -12`, `SOLAR_MAX_DEG = 65`; `computeSunDirection` clamps up to `75°`):

| Preset ID | Label | Sun Elevation (deg) | Sun Azimuth (deg) |
| :--- | :--- | :---: | :---: |
| `dawn` | Dawn | 6 | 95 |
| `midday` | Midday | 52 | 180 |
| `sunset` | Sunset | 3 | 263 |
| `dusk` | Dusk | -3 | 268 |
| `night` | Night | -12 | 278 |

*Reference screenshots below are rendered by the UE 5.8 `TailfinAtmosphere` port of this architecture.*

| `Dawn` (`6°`) | `Midday` (`52°`) | `Sunset` (`3°`) | `Dusk` (`-3°`) | `Night` (`-12°`) |
| :---: | :---: | :---: | :---: | :---: |
| ![Dawn](images/07_tod_dawn.png) | ![Midday](images/08_tod_midday.png) | ![Sunset](images/09_tod_sunset.png) | ![Dusk](images/10_tod_dusk.png) | ![Night](images/11_tod_night.png) |

### 2.2 Weather Presets (`WEATHER_STYLES`)
Changing presets copies the selected style immediately. `blendWeatherStyleInPlace` then smooths changes within the style, such as the coverage-dependent cloud top, using `blend = 1 - exp(-dt * 3.4)`.

| Parameter | `sky-clear` (SKC) | `golden-cumulus` (VFR) | `clear-alpine` (CAVOK) | `overcast-rain` (MVFR) | `thunderstorm` (CB) | `imc-storm` (IFR) |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| `cloudBase` (m) | 3200 | 2800 | 3200 | 3320 | 2500 | 1400 |
| `cloudTop` (m) | 6800 | 8400 | 6800 | 7150 | 15800 | 18500 |
| `coverageBias` | -1.0 | 0.24 | -0.02 | 0.64 | 0.12 | 0.76 |
| `coverageScale` | 0.0 | 0.92 | 0.60 | 0.94 | 0.84 | 0.98 |
| `densityMultiplier` | 0.0 | 0.0235 | 0.0186 | 0.021 | 0.023 | 0.022 |
| `extinctionSigma` | 1.20 | 1.22 | 1.16 | 1.20 | 1.36 | 1.58 |
| `overcastMix` | 0.0 | 0.02 | 0.0 | 0.88 | 0.10 | 0.98 |
| `stormDarkening` | 0.0 | 0.0 | 0.0 | 0.22 | 0.58 | 0.90 |
| `sunVisibility` | 1.0 | 1.0 | 1.0 | 0.50 | 0.94 | 0.04 |
| `cirrusStrength` | 0.0 | 0.28 | 0.18 | 0.08 | 0.22 | 0.0 |
| `aerialExtinction` (m⁻¹) | 4.9e-6 | 1.05e-5 | 6.8e-6 | 1.6e-5 | 1.0e-5 | 5.5e-5 |
| `rainIntensity` | 0.0 | 0.0 | 0.0 | 0.74 | 0.92 | 1.0 |
| `rainWetness` | 0.0 | 0.0 | 0.0 | 0.88 | 1.0 | 1.0 |
| `windSpeedX` (m/s) | 10.0 | 20.0 | 14.0 | 30.0 | 42.0 | 52.0 |
| `windSpeedZ` (m/s) | -6.0 | -14.0 | -9.0 | -20.0 | -28.0 | -34.0 |
| `heroClearance` | 1.0 | 0.62 | 0.70 | 0.0 | 0.68 | 0.0 |
| `sunIntensityScale` | 1.06 | 1.08 | 1.12 | 0.56 | 0.90 | 0.14 |
| `hemiIntensityScale` | 1.00 | 0.96 | 1.02 | 0.94 | 0.88 | 0.36 |
| `imcCoreStrength` | 0.0 | 0.0 | 0.0 | 0.0 | 0.0 | 1.0 |

When `golden-cumulus` has high user coverage (`0.72..0.95`), `highCovTurretLift` raises `cloudTop` by up to `+3000 m`.

| `sky-clear` (SKC) | `golden-cumulus` (VFR) | `clear-alpine` (CAVOK) |
| :---: | :---: | :---: |
| ![sky-clear](images/01_weather_sky_clear.png) | ![golden-cumulus](images/02_weather_golden_cumulus.png) | ![clear-alpine](images/03_weather_clear_alpine.png) |
| **`overcast-rain` (MVFR)** | **`thunderstorm` (CB)** | **`imc-storm` (IFR)** |
| ![overcast-rain](images/04_weather_overcast_rain.png) | ![thunderstorm](images/05_weather_thunderstorm.png) | ![imc-storm](images/06_weather_imc_storm.png) |

---

## 3. Physical Sky Radiance & Aerial Perspective (`src/atmosphere/sky-shader.ts`)

### 3.1 Sky Palette (`updateSkyPalette`)
- Computes Earth geometric horizon dip `dip = acos(R / (R + alt))` in degrees so high-altitude aircraft remain sunlit even when the ground is in twilight.
- Blends 8 palette colors (`sunColor`, `zenithColor`, `midSkyColor`, `horizonColor`, `horizonWarmColor`, `cloudTopAmbient`, `cloudBaseAmbient`, `groundBounceColor`) across:
  - **Solar elevation**: Night (`-10.5°..-3°`), Twilight (`-3°..5°`), Dawn/Golden (`2°..16°`), Noon (`16°..48°`).
  - **Altitude**: Stratosphere zenith darkening above `2500 m` (`exp(-alt / 14500)` Rayleigh attenuation).
  - **Overcast/Storm**: Redistributes direct sun into neutral grey overcast ceiling colors (`diffuseGrey`, `horizonGrey`, `cloudGrey`, `forestBounce`).
- Above the cloud deck (`exposureAbove = smoothstep(alt, cloudTop - 1800, cloudTop + 300)`), sky occlusion is relaxed by `1 - 0.95 * exposureAbove` so climbing above overcast reveals crisp blue sky.

### 3.2 Sky Shader (`createSkyRadianceEval`)
Evaluates per-ray sky radiance in `rayDir`:
1. **Horizon-to-Zenith Gradient**: Exponential horizon falloff (`exp(-posUp * (9.2 + 9.8 * highAltLimb))`) plus `pow(posUp, 0.53)` zenith transition and below-horizon nadir tint.
2. **Directional Horizon Features**:
   - Solar warm horizon band (`pow(sunAlign, 3.8)`).
   - High-altitude stratospheric cyan limb band (`limbBand`).
   - Low-sun anti-solar Belt of Venus (`antiSolar`, `vec3(0.12, 0.05, 0.14)`).
3. **Mie Solar Aureole**: Broad (`pow(cosPos, 12) * 0.13`) + tight (`pow(cosPos, 145) * 0.72 + pow(cosPos, 1700) * 1.1`) forward scatter.
4. **Curved-Earth Ice Cirrus Sheet** (`15,500 m` altitude): Intersects a curved spherical shell, rotates coordinates, and samples 3 advected octaves of `detail3DTexture` warped by `weatherTexture` to render wispy ice filaments.
5. **Night Sky & HDR Sun Disc**:
   - Moon disc (`MOON_DIRECTION = normalize(-0.53, 0.29, -0.795)`) + `pow(toMoon, 200)` halo + procedural cell-hashed starfield when `sunDir.y < -0.05`.
   - Limb-darkened HDR sun disc (`* 32.0` radiance) clipped smoothly at `limbElev`.

### 3.3 Aerial Perspective (`createAerialPerspectiveFn`)
Analytical slanted-column optical depth integration for Rayleigh (`8200 m` scale height) and Mie (`1500 m` scale height) over `[alt, camera.y]` rather than single-midpoint sampling, preserving boundary-layer haze when viewed from cruise altitude.

| Mie Solar Aureole, Horizon Gradient & Aerial Perspective | Stratospheric Limb Darkening & `15,500 m` Curved-Earth Cirrus |
| :---: | :---: |
| ![SkyClear Mie Aureole and Aerial Perspective](images/01_weather_sky_clear.png) | ![Above Cloud Deck Stratospheric Sky and Cirrus](images/13_clouds_above_deck.png) |

---

## 4. Procedural Textures (`src/atmosphere/clouds/cloud-noise.ts`, `cloud-sampling.ts`)

Generated deterministically on startup using `mulberry32`:

| Texture | Resolution & Format | Channel Layout | Purpose |
| :--- | :--- | :--- | :--- |
| `noise3DTexture` | `96×96×96` RGBA8 (3D, Repeat) | `R`: Perlin-Worley (`pFbm` + Worley4/6)<br>`G`: Worley-6<br>`B`: Worley-11<br>`A`: Worley-18 | Macro cloud tower/bank/stratus structure |
| `detail3DTexture` | `64×64×64` RGBA8 (3D, Repeat) | `R`: Curl-warped Worley 5/10/18 billows<br>`G,B,A`: Divergence-free curl vector `(0.5 + curl * 1.65)` | Multi-octave turbulent erosion, cirrus filaments, windshield rivulets |
| `weatherTexture` | `256×256` RGBA8 (2D, Repeat, 64 km span) | `R`: Synoptic coverage<br>`G`: Convective tower energy<br>`B`: Cloud top height<br>`A`: Fine base modulation | Synoptic weather fronts, dry breaks, anvil/tower modulation |
| `samplingTexture` | `64×64` RGBA8 (2D, Nearest, Repeat) | `R,G,B,A`: 4 decorrelated periodic void-and-cluster blue-noise rank channels | Independent jitter for view ray, sun shadow ray, stride, and empty-space skip |

---

## 5. Dual-Cascade Cloud Volume & Density Field (`cloud-density-shader.ts`, `cloud-volume.ts`)

### 5.1 Cascade Layout
To support 115 km draw distances without per-ray noise evaluation overhead, the signed cloud field and multi-band light transmittance are baked into two 3D `Storage3DTexture` cascades:
- **Near Cascade**: `256 × 256 × 56` voxels at `160 m` horizontal spacing (`40.96 km` span).
- **Far Cascade**: `208 × 208 × 32` voxels at `1200 m` horizontal spacing (`249.6 km` span).
- Cascade centers snap to `spacing * 16` (`2560 m` near, `19200 m` far) so voxel grids never swim across frames.
- Smooth cascade crossfade (`cascadeWeight`) occurs between `11.5 km` and `18.6 km` from the camera.

### 5.2 Cloud Density Field (`createCloudField`)
- Applies parabolic Earth curvature (`toWeather`: `y += dot(deltaXZ, deltaXZ) * 0.5 / R_earth`).
- Applies trigonometric domain warp (`evalCloudDomainWarpXZ`) + convective storm tilt (`vec2(2230, -1450) * tilt`).
- Samples `weatherTexture` at 3 non-commensurate rotations/scales (`1x`, `0.618x @ 37°`, `2.15x @ -58°`) plus sinusoidal `cellMod` so the 64 km weather tile never visibly repeats.
- Shapes four distinct cloud regimes in one unified signed field:
  1. **Towering Cumulus (`tower`)**: Thermal columns with `heroClearance` window (`1.1..3.4 km` around spawn).
  2. **Feeder Cumulus (`feeder`)**: Low lifting condensation layer beneath main towers.
  3. **Cumulonimbus Anvil (`stormCrest`)**: Spreads updrafts into an equilibrium anvil cap (`0.56..0.83` normalized height).
  4. **Overcast Stratus (`stratus` / `scud`)**: Tilted sheared sheets with rain-cooled downdraft scud fragments (`drySlot`).

### 5.3 Pre-Baked Lighting (`bakeLight`)
For every voxel, `bakeLight` marches **18 exponential-stride steps** (`step *= 1.262`, starting at `180 m`, `step = 84 m`) toward `uLightDir` (including Earth curvature lift) and **11 vertical steps** toward zenith, storing 4-band Beer-Lambert transmittance:
- `R`: Direct solar transmittance (`-0.66 * tau`)
- `G`: Multi-scatter solar lobe (`-0.103 * tau`)
- `B`: Vertical sky occlusion (`-0.076 * upTau`)
- `A`: Deep silver-lining / powder lobe (`-0.022 * tau`)

---

## 6. Volumetric Raymarcher & Scattering (`cloud-raymarch-shader.ts`, `cloud-scattering.ts`, `cloud-shafts.ts`)

- **Render Resolution**: `0.74×` viewport resolution, capped at `MAX_CLOUD_RT_LONG_EDGE = 1280` px (`PF_FloatRGBA` MRT: `rawColor` + `rawMeta`).
- **Curved-Slab Ray Intersection (`intersectLayer`)**: Quadratic intersection against the parabolic Earth-curved `[cloudBase - 360, cloudTop + 160]` shell.
- **IMC Blind Near-Field Whiteout (`imcCoreStrength > 0.05`)**: 18-step quadratically spaced loop (`uImcNearStart..210 m`) with dynamic billow shafts, shadow tap, lightning scatter, and wingtip strobe/nav light scatter (`uPortWingPos`, `uStbdWingPos`, `uStrobePulse`).
- **Main Raymarch Loop (`MARCH_ITERS = 132`)**:
  - Adaptive stride from `17 m..210 m` (`fineStep`), accelerating up to `4.1×` through empty air (`emptyRun`) and skipping empty regions (`field.r < 0.268`).
  - **Boundary Bracketing**: If a coarse step hits dense cloud (`stepLen > 2 * fineStep && dens > 0.065`), resets `emptyRun = 0` and `Continue()`s at fine stride.
  - **4-Octave `moisture()`**: Combines coarse `field.r` with LOD-gated 3D `detail3DTexture` octaves (`1/2970`, `1/946`, `1/269`, `1/78` m⁻¹) using curl-warped UVs.
  - **3-Lobe `cloudPhase()` + `cloudRadiance()`**:
    - 1st order: Forward peak `HG(0.83)` (capped at `4.85`) + `HG(0.44)` + back-scatter `HG(-0.33)`.
    - 2nd order: Broad `HG(0.30)` mixed with isotropic (`0.079577`).
    - 3rd order: Isotropic deep ambient (`0.216`) + top/base sky ambient + ground bounce.
  - **Aerial Extinction & In-Scatter**: Applies distance-dependent Rayleigh/Mie extinction and horizon tinting per cloud sample.
- **Crepuscular Shafts & Rain Curtains (`cloud-shafts.ts`)**: Post-cloud integration (`7` taps clear, `19` taps rainy) along clear air segments (`airStart..airEnd`) sampling `volume.sunlight(p)` and tilted rain curtains (`rain(p)`).

| 3-Lobe HG Forward Scattering & Silver Lining (`clear-alpine`) | Looking Up Through Cloud Deck from `1500 m` (`golden-cumulus`) |
| :---: | :---: |
| ![ClearAlpine Cumulus Silver Lining](images/03_weather_clear_alpine.png) | ![Below Cloud Deck](images/12_clouds_below_deck.png) |

---

## 7. Temporal Resolve (`cloud-raymarch-pass.ts`, `cloud-resolve-shader.ts`, `cloud-history.ts`)

- **Resolve Resolution**: Full viewport up to `MAX_CLOUD_RESOLVE_EDGE = 2304` px, using ping-pong `HalfFloat` color + `R8` normalized `logDistance` targets.
- **Balanced 8× Subpixel Jitter**: Cycles through `SUBPIXEL[8]` (`1/16` pixel offsets) while keeping motion reprojection anchored to pixel centers.
- **5-Tap Catmull-Rom History**: Collapses positive cubic weights into hardware bilinear taps while preserving negative lobes to avoid smearing wispy cloud edges.
- **Spatial Denoise & Variance Clipping**: 3×3 bilateral depth-aware spatial filter + Karis luminance weighting in `YCoCg` space with variance AABB clipping (`gamma = 1.88`, tightened to `0.75` on foreground depth edges or lightning/strobe flashes).
- **Wind-Advected Reprojection**: Reprojects `cameraPos + rd * hitDist + windAdvectStep` through `uPrevViewProj`, rejecting disoccluded pixels via `priorLogDist` comparison and resetting history on cuts (`position > 120 m`, `turn > 0.45 rad`, weather/camera/region change, or sun jump).

---

## 8. Lightning, Precipitation & Windshield Rain

### 8.1 Lightning (`src/atmosphere/weather/leader.ts`, `lightning-pass.ts`, `weather-lighting.ts`)
- **Discharge Waveform (`sampleStormFlash`)**: 11-second cycle with pseudo-random onset, `-64 ms` leader ramp, primary return stroke (`exp(-7.9*t)`), and `148 ms` secondary return stroke (`0.425 * exp(-19 * |t - 0.148|)`).
- **Fractal Leader (`buildDischarge`)**: Xorshift32-seeded recursive midpoint subdivision across 3 branch depths (`8 / 6 / 4` subdivisions), generating cloud-to-cloud or cloud-to-ground channels (`ground = !imc && alt < 6600m`).
- **3-Layer Rendering**:
  1. **In-Cloud Volumetric Glow** (`lightningScatter` inside raymarcher along `uLightningAxis`).
  2. **Additive/Max-Blend Channel Pass** (`lightning-pass.ts` into half-res `Lightning.RadianceAndDistance`).
  3. **Post-History Atmospheric Corona** (`cloud-composite-shader.ts`, so flashes never ghost in temporal cloud history).

### 8.2 3D Rain & In-Cloud Vapor (`precipitation.ts`, `flight-precipitation.ts`)
- **Rain Volume**: `1400` instanced camera-aligned streaks in a `48 × 24 × 48 m` periodic wrapping box (`RAIN_SCROLL_WRAP_MULT = 8` quantized speeds) lit by sky ambient, sun, lightning, and wingtip strobes.
- **IMC Vapor Shreds**: `112` instanced soft-oval procedural noise billboards in a `64 × 38 × 72 m` periodic box when `localInCloudSmooth >= 0.12`.

### 8.3 Procedural Cockpit Windshield Rain (`windshield-rain.ts`)
Evaluated in the final composite pass in cockpit view using spherical cockpit angles `g = (atan2(dirL.x, -dirL.z), atan2(dirL.y, horizLen))`:
- **Sliding Beads**: Searches a `3×3` upstream Voronoi grid (`CELL_RAD = 0.026`) along airflow `normalize(g.x * 0.64, 1)` with impact growth (`0..0.04`), aerodynamic wobble, quadratic acceleration, tear-drop stretching, expanding splash rings, and wet wakes.
- **Streamline Rivulets & Micro-Mist**: Evaluates `detail3DTexture` along `perpCoord = g.x * exp(-0.64 * g.y)` plus a dense `MIST_CELL_RAD = 0.0072` mist layer.
- **Dual Refraction & Shading**: Refracts **both** `sceneColorNode` and `resolvedCloudTex`, adding dark total-internal-reflection rims, Fresnel sky reflection, lower caustic, and dual-lobe solar + strobe specular highlights.

| Volumetric Lightning Scatter & Rain Curtains | Procedural Spherical-Angle Windscreen Rain (`overcast-rain`) |
| :---: | :---: |
| ![Lightning Scatter and Rain Curtains](images/15_lightning_strike.png) | ![Procedural Windscreen Rain](images/16_cockpit_rain_overcast.png) |
