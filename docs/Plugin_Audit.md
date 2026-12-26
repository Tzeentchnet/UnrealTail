# TailfinAtmosphere plugin audit

**2026-12-26 · `plugin_audit`** — All eight rendering tests passed on UE 5.8.4 with D3D12. The [capture results](#visual-and-gpu-checks) cover world isolation, camera history, lighting, clear-sky allocation and dense IMC. The [column experiment](#alternating-cloud-columns) compares two sampling modes at higher resolutions.

## Implementation progress

| Area | Behavior at `ac2091b` | What changed |
| --- | --- | --- |
| World ownership | Multiple worlds could submit weather to the same view. | The [subsystem](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereSubsystem.cpp#L21) passes its world to the [view extension](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp#L108), which now derives from [`FWorldSceneViewExtension`](https://dev.epicgames.com/documentation/unreal-engine/API/Runtime/Engine/FWorldSceneViewExtension). The [actor](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereActor.cpp#L254) only uses an editor viewport as a fallback when it belongs to the same world. |
| Cloud history | Cameras shared color and distance textures. Resizing one could clear every camera’s history. | The [history cache](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCloudHistory.h) stores each persistent view’s latest color and distance textures, raw and resolve sizes, camera transform, wind offset, reset sequence and next jitter sample together. Resizing one view leaves the others intact. |
| History lifetime | Stateless views shared key zero. Unused entries had no age limit. | [Stateless views](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp#L238) use spatial resolve with zero subpixel offset and retain no history. The cache retires entries after more than 60 idle frames. |
| Camera cuts and motion | The forward-vector check missed roll. Camera cuts and raw-only size changes could reuse old pixels. | [Validation](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCloudHistory.h#L64) rejects UE camera cuts, changes to either size and full orientation changes over 0.45 radians, including roll. The existing reset-sequence and 120 m movement checks remain. |
| Clear skies | A fresh `SkyClear` view allocated cloud cascades and history targets. | The [render pass](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp#L475) binds a neutral texture until clouds are enabled. Returning to clear weather drops that view’s history and keeps existing cascades for reuse. |
| Dense IMC | Even in whiteout, the renderer baked cascades, wrote metadata and ran temporal resolve. | With clouds enabled and core strength above 0.85, the [view extension](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp#L244) selects a [near-only shader](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudRaymarchPS.usf#L361). It samples each of the 18 segments at its midpoint and sends raw color and transmittance directly to the composite. |
| Local weather | The first camera supplied all views with the same sky, cloud contact, rain and wing positions. | Each view evaluates [camera weather](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCameraWeather.cpp) from its position and orientation. The [view cache](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinViewWeather.h) keeps cloud smoothing and glass film independent. A cut starts fresh, key zero retains nothing and entries expire after more than 60 idle frames. |
| Preset changes | The setter consumed the change before the next tick could initialize cloud contact and wetness. | The setter updates the style immediately. [StepAtmosphere](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereActor.cpp) records the transition for both paths and increments a weather sequence that each camera observes independently. |
| Lightning transforms | Moving the atmosphere actor could displace the ribbon from its flash. | [Ribbon generation](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinLightning.cpp) converts world positions and normals into mesh space, accounting for rotation and nonuniform scale. The point light remains in world space. |

The first player camera remains the reference for directional and sky lighting, the shared lightning strike and `GetRainIntensity()`. The fallback is the active editor viewport in that world, then the actor. Aircraft velocity, cockpit mode and wing offsets are shared settings. Scene, planar and reflection captures remain excluded.

## Findings and verification

### Completed checks

The `UnrealTailEditor` Win64 Development build succeeded with UE 5.8.4. The [view tests](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/Tests/TailfinViewTests.cpp) and [weather tests](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/Tests/TailfinWeatherTests.cpp) passed offscreen with D3D12 on 2026-12-26 with exit code 0. To repeat them, run `Automation RunTests Tailfin.Rendering` in the editor console with rendering enabled.

| Test | What passed |
| --- | --- |
| `Tailfin.Rendering.WorldFilter` | Each extension accepted its own game world and rejected the other world. |
| `Tailfin.Rendering.TwoPIEWorlds` | Two standalone Play In Editor worlds ran in one process. The test counted exactly one composite for each single-player viewport, with clouds disabled in the clear world and enabled in the storm world. |
| `Tailfin.Rendering.CloudHistory` | Opposite views kept separate textures and sample indices. After a cut with an FOV change, a roll or a raw resize, the cache accepted history again on the next stable frame. It also handled stateless views, resolve resizing, resets, teleports, expiry and removal. |
| `Tailfin.Rendering.DenseIMC` | The full march applies at 0.85. At 0.851 the dense path applies and CPU contact below the deck is 0.96. Disabling clouds overrides both. |
| `Tailfin.Rendering.Interleave` | Checked the raw pixel threshold, motion, zoom, skipped frames, flash and fog guards. Even and odd widths covered every column over two samples with the expected jitter. |
| `Tailfin.Rendering.ViewWeather` | Two view keys sampled overcast from inside and below the deck with opposite cockpit axes and wing offsets. Cutting one above the deck cleared its wetness while the other retained its film. Repeat draws, stateless views, idle expiry and a delayed preset change also passed. |
| `Tailfin.Rendering.PresetChange` | From `SkyClear` to `ImcStorm`, both setter and property edit produced 0.96 cloud contact, 0.82 glass wetness and one history reset on the first 50 ms step. The next step continued wetting the glass. |
| `Tailfin.Rendering.LightningTransform` | Seed 0 preserved its flash center and all ribbon world positions and normals after translating the actor 1 km, rotating it and applying nonuniform scale. |

The standard game capture completed all 17 shots at 960 × 540. The six presets, five sun positions, deck views, hybrid sky and both wet cockpit views rendered. The initial run caught the flash without a visible ribbon in shot 15. Holding the forced strike for four frames in the test scene made the bolt visible in the [updated lightning capture](images/15_lightning_strike.png). Normal gameplay timing is unchanged.

### Visual and GPU checks

- [x] **Local weather** — In the [1,280 × 720 split-screen capture](images/18_split_screen_weather.png), the upper view stayed in cloud with droplets at 4,400 m. The lower view showed rain below the deck at 1,200 m, then a dry windscreen and cloud tops after a cut to 9,000 m.
- [x] **Lightning alignment** — Seed 0 followed the same visible branch path before and after the 1 km translation and rotation. Both captures logged the point light at UE coordinates (−275650.195, −308354.517, 270000.000) cm. The first ribbon was fainter. The check establishes placement only.
- [x] **Two worlds** — The PIE test above observed each `Tailfin.CloudComposite` submission after drawing the corresponding viewport with `SkyClear` or `Thunderstorm`.
- [x] **Split screen** — Two opposite 1,280 × 360 views looked out from above and below the deck. On [frame 120](images/19_split_screen_resize.png) the lower view narrowed to 640 × 360. Its sample index went from 23 to 0 to 1 while the upper view advanced from 23 to 24 to 25. Frames 118–123 showed no visible crossover. The upper view’s mean absolute RGB change on resize was 0.274 on an 8-bit scale. Adjacent changes ranged from 0.250 to 0.273.
- [x] **Dense IMC** — [Frame 30](images/20_dense_imc_cockpit.png) showed rain and fog up to both cockpit struts with no visible bright fringe. The raw march continues behind geometry within 2.5 m. The full-resolution composite masks that geometry. The initial IMC view used zero cascade and history bytes. Entering IMC later kept already allocated cascades and released each view’s history. Both views returned to samples 0 and 1 after disabling the shortcut with the weather frozen, then again on leaving IMC for overcast.
- [x] **Wing lights** — In dense IMC, frames 183 and 203 held wind and camera poses fixed for 20 frames each, first with strobes off and then at full pulse. Both views brightened to the left and right of center. For visibility, the test put the lights 32 m ahead, 14 m to either side and 2 m up. This checks camera-relative placement with test offsets. Default aircraft placement remains unverified.
- [x] **Shared lighting** — Moving only player two from 1,200 to 9,000 m left the directional and sky light intensities at 3.004507 and 0.869155. Moving player one from 9,000 to 1,200 m changed them to 0.144364 and 0.601013.
- [x] **Camera changes** — A stationary 90° roll without a cut, a 90° to 65° FOV cut and a raw resize from 947 × 533 to 640 × 360 at fixed 1,280 × 720 resolve each changed `uHistoryValid` from 1 to 0 to 1 across consecutive frames. Each restarted jitter at samples 0 and 1.
- [x] **Clear-sky allocation** — From the first loading draw, `SkyClear` held zero cascade and history bytes. `GoldenCumulus` allocated **78.75 MiB** for the four cascades and retained **8.44 MiB** for the latest color and distance pair. Returning to clear weather released the pair and retained all four cascades.

The first attempt drew the map’s default clouds before the first actor tick. The frame capture now publishes its initial clear snapshot with a zero-time tick during startup. The figures above use D3D12 pooled render targets’ `ComputeMemorySize()` after each composite submission. They exclude transient targets, older frames in flight, static textures and allocations Unreal may keep in its pool. The original **77.125 MiB** cascade estimate counted texels only.

### GPU measurements

Three fresh game processes ran on an RTX 5070 (driver 621.40) at 1,280 × 720 with 100% screen percentage, a fixed 60 Hz simulation and render-thread lag disabled. Each number sums the named Tailfin passes in one UE `ProfileGPU` report, in milliseconds.

| Phase | Run 1 | Run 2 | Run 3 | Median |
| --- | ---: | ---: | ---: | ---: |
| Initial clear, composite only | 0.024 | 0.024 | 0.024 | 0.024 |
| Dense IMC with wet cockpit, near march and composite | 0.245 | 0.244 | 0.245 | 0.245 |
| First Golden Cumulus frame, including four bakes | 2.774 | 2.635 | 3.081 | 2.774 |
| Steady Golden Cumulus, march, resolve and composite | 1.313 | 1.359 | 1.274 | 1.313 |
| Return to clear, composite only | 0.025 | 0.024 | 0.024 | 0.024 |
| Split-screen IMC, near march and composite | 0.152 | 0.153 | 0.155 | 0.153 |
| Split-screen IMC, full march, resolve and composite | 0.250 | 0.249 | 0.250 | 0.250 |

The last two rows sum both views with the same frozen camera poses, wind and strobe. The near march saved **0.097 ms (39%)** at the median. Across all pixels and RGB channels, frames 203 and 223 differed by an average of 2.01 levels on an 8-bit scale. The 95th percentile absolute difference was 6. The comparison covers static views. Motion quality, total frame latency, CPU setup time, peak VRAM and performance at 4K remain unmeasured.

### Alternating cloud columns

Compare the [full](images/21_clouds_full.png) and [interleaved](images/22_clouds_interleaved.png) PNGs [side by side](../README.md#cloud-sampling-comparison) or open the [slider](cloud-comparison.html) locally. Both show `column_040.png` from the first pair of runs, just before the turn. The camera was at 1,800 m with a 90° FOV and jitter sample 32. The two images differ by 0.367 levels on average across all 8-bit RGB channels. The 95th percentile absolute difference is 2. Look along the lit cloud edges on the left.

The experiment is off by default. With `r.Tailfin.Interleave 1`, the [view extension](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp) can march even and odd columns on successive frames. Each view uses its own sample index. The [sampling grid](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCloudHistory.h) packs color and metadata together at half width. At an odd width the even pass gets the extra column. The resolve still writes a full color and distance pair, so changing sampling mode preserves the view’s history.

The raw grid must contain at least 1,048,576 pixels. At 16:9, the default cap gives 1,280 × 720 and leaves full sampling active. A view needs valid history from the preceding frame, unchanged FOV, a turn below 0.001 radians and travel of at most 10 m since that frame. Lightning, a strobe pulse, local cloud contact above 0.05 or IMC core strength above 0.05 keeps full sampling active through the following frame. The dense IMC shortcut still takes priority.

**Results on 2026-12-26.** On the same RTX 5070, UE 5.8.4 and D3D12 rendered Golden Cumulus at 1,920 × 1,080 with a 1,421 × 799 raw grid. Two pairs of fresh processes ran at a fixed 60 Hz simulation step, first full then interleaved, then in reverse order. Each process recorded three steady GPU reports with a stationary camera before the flight. The table gives medians in milliseconds. Total includes raymarch, resolve and composite.

| Sampling | First pair total | Reverse pair total | Raymarch, all six samples | Total, all six samples |
| --- | ---: | ---: | ---: | ---: |
| Full width | 2.761 | 2.729 | 2.504 | 2.735 |
| Alternating 711 and 710 columns | 1.815 | 1.611 | 1.406 | 1.646 |

The median saving across the three passes was **1.09 ms (40%)**. The slowest full and interleaved samples took 4.358 and 4.533 ms respectively, including spikes in resolve or composite. These short runs measure steady cloud rendering on one GPU. They do not establish a frame-rate gain or worst-case performance.

Both pairs produced the same comparison metrics. Across frames 31–40, including eight forward steps of 1.8 m, the mean absolute RGB difference was 0.353 levels out of 255, with a 95th percentile of 2. The mean absolute difference between the two runs’ frame-to-frame RGB changes was 0.190 levels. The six 1° turns restored full width with valid history, so some prior differences persisted (mean 0.327 levels). The FOV cut at frame 50 rejected history. The lightning and in-cloud captures both used full width. Longer flights, moving foreground edges and other GPUs remain untested.

The initial windowed runs were limited to 888 × 500. All 23 PNG pairs were byte-identical at that size, below the activation threshold. The 1,280 × 720 frame audit also passed with the option enabled. Use `-ForceRes` to keep the high-resolution comparison above the threshold.

To compare both modes, run the [same flight](../Source/UnrealTail/Private/TailfinFrameAudit.cpp) twice from the project root. Use separate output folders. The [checker](../Scripts/verify_tailfin_columns.py) reads both logs. Add `--pixels` with Pillow and NumPy installed to measure absolute RGB differences from the PNGs.

```powershell
$editor = 'E:\EpicGames\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
foreach ($mode in 0, 1) {
    & $editor "$PWD\UnrealTail.uproject" -game -CaptureTailfinColumns -TailfinTraceViews `
        -RenderOffscreen -ResX=1920 -ResY=1080 -ForceRes -windowed -unattended -NoSound `
        -UseFixedTimeStep -FPS=60 "-abslog=$PWD\Saved\Logs\Columns-$mode.log" `
        "-ExecCmds=r.ProfileGPU.ShowUI 0,r.ProfileGPU.Root Tailfin*,r.ProfileGPU.UnicodeOutput 0,r.ScreenPercentage 100,r.OneFrameThreadLag 0,r.Tailfin.Interleave $mode"
    if ($LASTEXITCODE -ne 0) { throw "Column capture failed for mode $mode" }
}
python -B Scripts/verify_tailfin_columns.py Saved/Logs/Columns-0.log Saved/Logs/Columns-1.log
```

## Upstream feature comparison

This source review compares UnrealTail `ac2091b` (plugin 1.0, UE 5.8) with [Tailfin `31aee65`](https://github.com/felixpy/tailfin/commit/31aee650c0a4a16f78adfc728ffda0a5c0cc295b). The port’s initial commit gives no upstream SHA, so differences may reflect later upstream development. The review covers the plugin’s C++ and HLSL, Tailfin’s TypeScript and TSL, the Unity renderer source and vendor documentation for the Unreal products.

| Area | Tailfin at the pinned revision | UnrealTail at the audited revision |
| --- | --- | --- |
| [Weather and solar presets][presets] | Six styles and five sun positions. [Changing styles][system] copies target values before smoothing. | All 114 scalar values and five angle pairs match [the C++ tables](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinWeatherPresets.cpp). Both switch immediately. Golden Cumulus can ease into up to 3 km of extra height as coverage rises. |
| [Sky][sky] and [environment lighting][rig] | Procedural sky, celestial bodies, aerial perspective and a filtered sky environment. | [HLSL sky and haze](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCommon.ush) can each be disabled for UE integration. The actor drives a directional light, SkyLight and lightning point light. [Hybrid setup](Unreal_Standard_Atmosphere_Integration.md) preserves the engine sky. |
| [Volume][volume] and [window movement][window] | Near 256 × 256 × 56 at 160 m horizontal spacing, far 208 × 208 × 32 at 1,200 m. Wrapped addressing retains overlapping field cells and a smaller, sun-dependent lighting region. | Same dimensions and 16-cell snapping. A center change dispatches [full field and light bakes](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudVolumeCS.usf) for the affected cascade. Stationary, unchanged cascades are reused. |
| [Scattering][scatter] and [motion][motion] | An 18-step sun bake plus a diffuse grid at one quarter of each dimension. Time-varying shear, lift and erosion feed cloud sampling and [history reprojection][resolve]. | An 18-step sun bake stores four transmittance terms. [CloudRadiance](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudRaymarchPS.usf#L127) estimates ambient and ground bounce locally. History follows horizontal wind without the evolving deformation field. |
| [Sampling][sampling], [resolve][pass] and [quality][quality] | Four budgets plus automatic selection. Stable raw frames of at least 1,048,576 pixels can alternate columns. Dense IMC above 0.85 core strength bypasses the [main march][march] and temporal resolve. | Manual controls default to upstream High (0.74 scale, 1,280 raw and 2,304 resolve edge caps). Full raw grid, up to 132 main steps and a separate 18-step IMC loop. At `ac2091b`, cloud-enabled views always scheduled [temporal resolve](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudResolvePS.usf). |
| [Camera history][history] and [airframe depth][depth] | Quaternion turn checks and history rebasing. Marches behind the aircraft, then estimates foreground mist in the [composite][composite]. | Origin shifts reset history. Opaque depth limits the march. The [composite](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudCompositePS.usf#L268) fades clouds over 2.5–5.8 m for all geometry. A moving wing can leave a gap in history. |
| [Shadows and reflections][volume] | Exposes surface light transmission and cloud reflection samplers. | Cloud self-lighting and shafts are present. One camera transmission estimate changes the entire directional light. No spatial cloud-shadow output for terrain. Scene, reflection and planar captures skip the extension. |
| [Rain and vapor][rain] | Instanced exterior streaks and wisps alongside glass droplets and cockpit vapor. | The CPU computes exterior scroll, opacity and velocity but the render snapshot omits them. Rain curtains, three cockpit vapor shells and windscreen refraction are separate working shader paths. |
| [Lightning][bolt] and [wing lights][wing] | Separate lightning radiance target and aircraft-relative wing offsets. | Procedural ribbons, a point light, in-cloud scatter and a post-resolve corona. Reduced flashes suppress the ribbon channel. Wing offsets follow the camera pose, so a chase camera can move them off the aircraft. |

**Density query caveat.** Like [Tailfin’s contact sensor][uniforms], [`SampleCloudDensityOnCpu`](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCloudNoise.cpp#L643) returns a normalized estimate with two detail scales. It returns 0.96 for active dense IMC before checking altitude. [`CloudMoisture`](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudRaymarchPS.usf#L60) can add two finer scales and applies a density multiplier. Use the CPU result for gameplay thresholds. A test for visible cloud occupancy above or below the deck needs a separate altitude check.

## Features to adapt

These are proposals, ordered by what to test first. The [README bibliography](../README.md#credits--references) identifies the implementation and research sources.

### First experiments

- **Restore exterior precipitation.** Sky Creator uses Niagara for rain and snow. For UnrealTail, make Niagara optional and feed the existing rain and vapor velocities, opacities, origin and minimum camera distances to camera-local emitters. Keep particles out of the cockpit, preserve the current glass shader and test a crosswind during an origin shift.
- **Anchor effects to the aircraft.** Add an optional aircraft component or wing sockets. Use its transform for strobes and a custom stencil for airframe pixels across march, resolve and composite. Preserve depth clipping for terrain. Bank past a bright cloud and compare trailing pixels behind a wing with a frame rendered without history.

### Larger changes

| Goal and precedent | Suggested UE experiment | Acceptance check |
| --- | --- | --- |
| Smoother cascade movement — Tailfin [cloud windows][window] | Wrap voxel addresses, refresh exposed strips and expand relighting along the light path. Keep full rebuilds for changed shape or teleports. | Compare a one-snap flight against a forced full rebuild at low sun. Check the seam and peak bake time. |
| Automatic quality — Tailfin [flight budgets][quality] | Expose the four budgets as UE scalability presets. Allow an optional controller to step down under sustained GPU load and wait for sustained headroom before stepping back up. Keep manual controls for cinematics. | Fly into a storm and back. Track frame time, history resets and how often the budget switches near a threshold. |
| Terrain shadows and water reflections — Epic’s Beer shadow maps and [Unity URP’s light cookie and probe controls](https://github.com/jiaozi158/UnityVolumetricCloudsURP/blob/26c59bd371cc2af7b70741f6aea01adfdc8cc7bc/Assets/VolumetricClouds/VolumetricCloudsURP.cs#L309) | Project a low-resolution light-space transmission map through an opt-in directional Light Function. The current bake runs after scene lighting, so schedule it earlier or use a previous-frame texture. Preserve existing light functions and avoid counting camera attenuation twice. Give captures a separate low-cost path without cockpit effects or main-view history. | Fly across a shadow boundary above water. Two distant terrain patches should receive different light, and a probe update should leave the main history intact. |
| Authored fronts — [Sky Creator](https://dmkarpukhin.com/docs/sky-creator/) and [Ultra Dynamic Weather](https://ultradynamicsky.com/Documentation/V8/8-1) | Keep the six enums as defaults. Add editable preset assets, a Blueprint transition with duration and an alpha track for Sequencer. Blend local wind and rain in spline or radial volumes. Use a world-space mask shared by CPU and GPU for cloud fronts visible at a distance. | Cross the same front in both directions. Check local rain against the visible boundary and verify that a second view stays independent. |
| Better light and clearer diagnostics — Cloud Lab, Bouthors et al. and Hillaire | Add field slices and a direct-light-only view before trying Tailfin’s coarse diffuse cache. Compare fixed-exposure sunset and above-deck views with the UE sky and Tailfin sky separately. Apply aerial perspective once. | Record shadow-side luminance and added bake cost. Inspect the horizon for doubled haze. |
| Faster clear-air traversal — Schneider’s Nubis³ | Compare the current field threshold and adaptive steps with a conservative empty-space grid. Include the maximum erosion and motion offsets in bounds. The warped density field alone cannot guarantee a safe skip distance. | Compare thin backlit wisps against a fine-step reference and include grid generation in the timing. |

## How to check changes

Run the [frame sequence](../Source/UnrealTail/Private/TailfinFrameAudit.cpp) from the project root in PowerShell with a Development editor build. Adjust the engine path for your installation. Keep the fixed time step to align the strobe, and disable one-frame thread lag so the GPU reports capture the intended transitions.

```powershell
$editor = 'E:\EpicGames\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$log = Join-Path $PWD 'Saved\Logs\TailfinFrames.log'
& $editor "$PWD\UnrealTail.uproject" -game -CaptureTailfinFrames -TailfinTraceViews `
    -RenderOffscreen -ResX=1280 -ResY=720 -windowed -unattended -NoSound `
    -UseFixedTimeStep -FPS=60 "-abslog=$log" `
    '-ExecCmds=r.ProfileGPU.ShowUI 0,r.ProfileGPU.Root Tailfin*,r.ProfileGPU.UnicodeOutput 0,r.ScreenPercentage 100,r.OneFrameThreadLag 0'
python Scripts/verify_tailfin_frames.py $log
```

The [Python checker](../Scripts/verify_tailfin_frames.py) uses the standard library and exits with an error on an unexpected transition, view count, lighting sample or GPU pass list. Inspect the twelve PNGs in the logged folder under `Saved/AuditCaptures`. Frame 30 shows the dense IMC cockpit. Frames 118–123 cover resizing, 142 and 158 show the altitude changes, and 183 and 203 compare wing lighting. Compare 203 with 223 for the same strobe on the full renderer. Start with the default `r.Tailfin.DenseIMC 1`. The sequence switches it to 0 at frame 204 and back to 1 at frame 224. The checker reads the log only. Visual checks still require the images.

Run `UnrealEditor-Cmd.exe "<project-path>\UnrealTail.uproject" -game -CaptureTailfinAudit -RenderOffscreen -ResX=1280 -ResY=720 -unattended -NoSound` for the [four audit shots](../Source/UnrealTail/Private/TailfinTestSceneActor.cpp#L546). The output goes to a timestamped folder in `Saved/AuditCaptures`. Supply `-ScreenshotDir="<absolute-output-folder>"` to override it.

1. Compare seed 0 before and after the atmosphere actor moves 1 km and rotates. Check the two `Tailfin strike` log lines for the point light coordinates and mesh visibility. The test scene holds the forced strike for four frames before requesting each screenshot. Wind continues between shots.
2. Compare the two halves of the split screen. Player one remains at 4,400 m. Player two faces the opposite way, first at 1,200 m and then at 9,000 m after a camera cut. Only the second view should lose its wet glass.

For the standard 17 shots, use `-game -CaptureTailfinScreenshots -ScreenshotDir="<absolute-output-folder>"` with a fresh folder. The [existing images](images/) cover presets, sky modes, lightning and cockpit views. Still images cannot establish temporal stability. Record consecutive frames for the motion tests above and inspect `Tailfin.BakeNearField`, `Tailfin.BakeNearLight`, `Tailfin.CloudRaymarch`, `Tailfin.CloudResolve` and `Tailfin.CloudComposite` in a GPU capture. Keep input size, exposure, camera path and weather fixed, and report steady frames separately from cascade crossings and preset switches.

[presets]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/config/weather.presets.ts
[system]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/atmosphere-system.ts
[sky]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/sky-shader.ts
[rig]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/atmosphere-rig.ts
[volume]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-volume.ts
[window]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-window.ts
[scatter]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-scattering.ts
[motion]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-motion.ts
[resolve]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-resolve-shader.ts
[sampling]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-sampling.ts
[pass]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-raymarch-pass.ts
[quality]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/engine/core/flight-quality.ts
[march]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-raymarch-shader.ts
[history]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-history.ts
[depth]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-depth.ts
[composite]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/clouds/cloud-composite-shader.ts
[rain]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/weather/flight-precipitation.ts
[bolt]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/weather/lightning-pass.ts
[wing]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/wing-lights.ts
[uniforms]: https://github.com/felixpy/tailfin/blob/31aee650c0a4a16f78adfc728ffda0a5c0cc295b/src/atmosphere/atmosphere-uniforms.ts
