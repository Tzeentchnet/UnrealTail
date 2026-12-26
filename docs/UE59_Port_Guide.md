# Porting TailfinAtmosphere to Unreal Engine 5.9

**Recommendation** — Extend Unreal's Volumetric Cloud system with a Tailfin **Volume material** on one `UVolumetricCloudComponent`. Let Unreal trace, light, shadow and composite the cloud layer. Keep Tailfin's weather simulation, lightning geometry and camera-local flight effects. Keep the existing dual-cascade renderer selectable as the reference and fallback until the native path passes the flight tests below.

**Status as of 2026-12-26** — Source review only. The project still targets 5.8. No 5.9 build, shader compilation, editor run, asset conversion or performance measurement has taken place. The mode names, material and code changes below are proposals. The first prototype needs no engine patch.

## What the installed engines establish

Compared `Engine/Build/Build.version` and source in `E:\EpicGames\UE_5.8` (5.8.4, CL 58902052) and `E:\EpicGames\UE_5.9` (5.9.0, CL 61469031). The baseline is the `plugin_audit` working tree, including the per-view changes described in the [plugin audit](Plugin_Audit.md). A checkout of `ac2091b` alone omits those changes.

The public cloud component already exists in 5.8.4. Its header differs only in the license comment. The useful 5.9 changes include corrected cloud viewport bounds for shared targets and a Custom HLSL `Preamble` for material helpers. Epic's [5.9 release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes) call out split screen with `r.VolumetricRenderTarget=0` and one-shot cube captures. Include both in regression testing.

| Question | Evidence in the 5.9 installation, relative to `Engine/Source/Runtime/` |
| --- | --- |
| Where can a plugin extend clouds? | `Engine/Classes/Components/VolumetricCloudComponent.h` exposes layer, material, tracing, sample and capture controls. `Engine/Private/Components/VolumetricCloudComponent.cpp` implements the setters and names the default material. |
| Can two components represent near and far cascades? | `Renderer/Private/VolumetricCloudRendering.cpp`, `FScene::AddVolumetricCloud` and `RemoveVolumetricCloud`, selects one active proxy from a stack. Multiple components can displace each other. Combine density fields in one material. |
| Can the plugin replace the native marcher through the component? | The component supplies a material to `Engine/Private/VolumetricCloudProxy.cpp`. Tracing and reconstruction live in `Renderer/Private/VolumetricCloudRendering.cpp` and `VolumetricRenderTarget.cpp`. There is no marcher replacement callback on the component. |
| Does the flight overlay still have a hook? | `Engine/Public/SceneViewExtension.h` retains the view-aware subscription. `Renderer/Private/PostProcess/PostProcessing.cpp` still dispatches `BeforeDOF`. This is too late to supply density for clouds and shadows already rendered that frame. |

## 1. Establish a 5.9 reference first

1. Preserve the full 5.8 source, assets and audit tests in a separate working copy or snapshot. Keep 5.9 package saves and generated directories separate. In the port copy, change `EngineAssociation` in [UnrealTail.uproject](../UnrealTail.uproject) to `5.9`. Update the version descriptions there, in the [plugin descriptor](../Plugins/TailfinAtmosphere/TailfinAtmosphere.uplugin) and in [DefaultEngine.ini](../Config/DefaultEngine.ini). Keep DX12, SM6, sky atmosphere support, exposure and the test map fixed.
2. Check both [game](../Source/UnrealTail.Target.cs) and [editor](../Source/UnrealTailEditor.Target.cs) targets. Their `Latest` settings move from V7 / `Unreal5_8` to V8 / `Unreal5_9`. Fix missing includes explicitly. The V8 test-folder change concerns module-root `Tests`, and editor targets still include tests. Leave the plugin's `Private/Tests` in place and verify discovery under `WITH_DEV_AUTOMATION_TESTS`. See `Engine/Source/Programs/UnrealBuildTool/Configuration/Rules/TargetRules.cs`.
3. Preserve `PostConfigInit`, the [shader directory mapping](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereModule.cpp) and the `ProceduralMeshComponent` dependency. In [TailfinAtmosphere.Build.cs](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/TailfinAtmosphere.Build.cs), try removing the `Renderer/Private` include path in an isolated cleanup. The installed `ScreenPass.h`, `SystemTextures.h`, `SceneRenderTargetParameters.h` and `PostProcess/PostProcessMaterialInputs.h` are public. Verify with a non-unity build before accepting the cleanup.
4. In the [view extension][view], prefer `GetGlobalShaderMap(InView.GetShaderPlatform())` to follow 5.9's own cloud passes. The feature-level overload still exists. Check texture uploads, RDG extraction, view rectangles and `Inputs.OverrideOutput` against the installed headers if diagnostics arise.
5. First reproduce the [5.8 reference](UE58_Port_Guide.md) on 5.9 with the existing renderer. Capture the [hybrid UE sky shot](images/14_clouds_hybrid_ue_sky.png) as the closest control. The [existing hybrid mode](Unreal_Standard_Atmosphere_Integration.md) still draws Tailfin clouds. Merely disabling the sky dome leaves the custom cloud pipeline active.

## 2. Give each pass one owner

Add a proposed `ETailfinCloudRenderer` setting on [ATailfinAtmosphereActor][actor] and copy the **effective** mode into `FTailfinRenderSnapshot`. Default existing maps to `TailfinRDG`. Use `NativeVolume` for the prototype. Select the mode per world on the game thread so all cameras, shadow views and captures agree.

| Responsibility | `TailfinRDG` | `NativeVolume` |
| --- | --- | --- |
| Sky and aerial perspective | Existing actor settings | UE Sky Atmosphere. Force the effective Tailfin dome and aerial perspective flags off so the composite preserves scene color. |
| World clouds | Near/far field and light bakes, march, temporal resolve, cloud blend | One UE cloud component and material. UE owns history, shadow maps and cloud composition. |
| Simulation | Six presets, time of day, wind, origin, CPU contact and strike state | Same simulation and effective parameters. One dynamic material instance per world. |
| Camera effects | Existing composite | Keep per-view weather, glass, vapor and optional corona in a reduced `BeforeDOF` pass. Exclude scene, planar and reflection captures as today. |

**Separate the weather switch from the renderer switch.** [GetCloudParams][actor] uses `bCloudsVisible`, the clear preset and the coverage threshold to drive `Clouds.bCloudsEnabled`. Setting it false also zeros the effective coverage and density and changes [camera precipitation](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCameraWeather.cpp). Use this proposed decision instead.

```cpp
const bool bWeatherActive = Snap.Clouds.bCloudsEnabled;
const bool bDrawTailfinClouds = bWeatherActive && Snap.Renderer == ETailfinCloudRenderer::TailfinRDG;
const bool bDrawNativeClouds = bWeatherActive && Snap.Renderer == ETailfinCloudRenderer::NativeVolume;
```

- **Game thread** — Reuse an explicitly assigned level component or create one owned by the actor. Detect conflicts before activation. Restore borrowed settings on teardown and hide the owned component for clear weather or RDG mode. Resolve missing material or component failures before publishing the mode. Fall back to RDG only when the native layer is inactive. Log the reason once.
- **Render thread** — Keep `ViewWeather->Update` and its per-view state. Gate history lookup and storage, cascade allocation and updates, both bakes, march and resolve on `bDrawTailfinClouds`. Remove stale custom history on exit, invalidate previous cascade data on re-entry and advance `ResetSequence` on a mode switch. Keep `WeatherSequence` tied to actual weather transitions. A renderer switch alone should leave wet glass wet.
- **Composite** — [TailfinCloudCompositePS.usf][composite] nests the vapor shells inside the resolved-cloud branch. Split those conditions. Sample `ResolvedCloudTexture` only for RDG and keep the neutral `BlackAlphaOne` binding otherwise. Retain detail noise for vapor. Preserve scene alpha, depth occlusion, pre-exposure and per-view UV bounds. Skip the overlay entirely when it contributes nothing.

## 3. Prototype one native cloud layer

### First prove the engine integration

Use a copy of `/Game/Maps/TailfinAtmosphereTest`. The [test scene][scene] already finds or creates a Sky Atmosphere with a 6,371 km bottom radius, and the Tailfin actor supplies the directional light and Sky Light. Start with one of each and the installed `/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst`. Leave Engine Content untouched. Use the [Epic cloud material guide](https://dev.epicgames.com/documentation/unreal-engine/volumetric-cloud-material-in-unreal-engine?application_version=5.9) for the stock controls.

Start at midday with `GoldenCumulus` and coverage 0.50. For this stock-material check use a 2.8 km bottom and 5.6 km thickness. Confirm a single deck, moving shadows on terrain and clouds in a Sky Light capture with no cockpit effects. The stock noise will disagree with Tailfin's CPU sensor. Defer contact comparisons until the material uses Tailfin density.

The optional examples under `Engine/Plugins/Experimental/Volumetrics/Content/Tools/CloudCompositing` are useful for studying mask authoring. The component itself belongs to the Engine module. The prototype can leave that plugin disabled.

### Replace the density function

Create a plugin-owned master material, for example `/TailfinAtmosphere/Clouds/M_TailfinVolume`, with **Volume** domain and **Used with Volumetric Cloud** enabled. Reference the asset from cooked content. Create a `UMaterialInstanceDynamic` on the game thread, retain it in a transient `UPROPERTY`, and assign it with `SetMaterial` on the movable component. Reuse it across ticks. Update parameters after `StepAtmosphere` computes the effective style and wind. Avoid reassigning the material each frame.

| Input | Mapping to the component or material |
| --- | --- |
| Layer bounds | For Tailfin density, match the [cascade envelope][view]. Set `bottomM = CloudBase - 400` and `topM = CloudTop + 280`. Call `SetLayerBottomAltitude(bottomM / 1000)` and `SetLayerHeight((topM - bottomM) / 1000)`. Keep the unpadded base and top in metres in the material. This allows local base variation. |
| Evolving tops | [GoldenCumulus][presets] can gain 3,000 m as coverage rises. Reserve that upper envelope once if frequent height changes cause render-state rebuilds. Animate the true top in the material. Check sampling of thin decks after enlarging the shell. |
| Planet and distance | Sky Atmosphere supplies the center and radius when present. For the standalone fallback use `SetPlanetRadius(6371)`. To compare with Tailfin's camera-relative 115 km cap, set `TracingMaxDistanceMode` to `DistanceFromPointOfView` in Details or before registration and call `SetTracingMaxDistance(115)`. UE defaults to 50 km from layer entry. Check `TracingStartMaxDistance` separately for distant views. |
| Position and wind | For the test map, form horizontal metres as `(WorldXcm, -WorldYcm) * 0.01 + WindOffset * 64000`. Use **Cloud Sample Attributes → Altitude** in cm times 0.01 for the vertical coordinate. Assemble Tailfin `(east, altitude, south)`. UE already accounts for planetary curvature. Omit the camera-relative curvature term in `TailfinToWeather`. Apply origin shifts once and test large coordinates. |
| Weather and shaping | Pass `Snap.Clouds` values for effective coverage, density multiplier, sigma, overcast, storm darkening, hero clearance and anchor. Preserve the [preset][presets] bias and scale exactly once. Use a world-stable field shared by primary, shadow and capture samples. |
| Optical properties | Feed nonnegative `CloudMoisture * CloudSigma` to extinction in inverse metres. [CloudMoisture][march] already includes `CloudDensityMult`. Both marchers integrate over metres. Start with neutral scattering albedo and zero emissive. Tune phase and multiple scattering in **Volumetric Advanced Material Output** after matching optical thickness. |

For the worked `GoldenCumulus` case, the effective coverage is `0.50 × 0.92 + 0.24 = 0.70`. The padded shell starts at **2.40 km** and is **6.28 km** thick. Check these numbers before adjusting lighting.

1. Expose the deterministic [noise generator](../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinCloudNoise.cpp) outputs as linear, wrapping material textures. Use a 256² weather map and 96³ shape and 64³ detail volumes. Preserve RGBA channel order, especially alpha. Compare a few texels with the CPU bytes after cooking. Existing render-thread RHI textures cannot be passed directly to a material texture parameter.
2. Extract [EvalCloudField](../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCommon.ush) and the coarse moisture calculation into helpers with explicit parameters, textures and samplers. Include them through the plugin shader mapping in a Custom node. Keep global shader uniforms and scene-depth code out of the material. Begin with direct sampling. Validate the material in primary, shadow and capture permutations.
3. Compare density slices with the CPU estimate before adding fine erosion. `ImcStorm` intentionally reports 0.96 contact even outside the deck. Keep that gameplay contract separate from visible occupancy. Check the above-deck case explicitly.
4. Profile before adding acceleration. Start with conservative density always positive. Only skip samples where the bound covers all warp, erosion and wind offsets. The separate `r.VolumetricCloud.EmptySpaceSkipping` path is experimental. If direct evaluation costs too much, test a persistent world-space volume texture prepared before cloud rendering, with matching coordinates for all views. A per-camera bake from `BeforeDOF` cannot serve this role.

For unit checks see `Engine/Shaders/Private/VolumetricCloudMaterialPixelCommon.ush` (shell and altitude) and `VolumetricCloud.usf` (distance modes and `dtMeters`).

## 4. Integrate lighting and flight effects

| Area | Changes for native mode | Acceptance check |
| --- | --- | --- |
| Terrain shadows | Enable **Cast Cloud Shadows** on the atmosphere directional light. The actor currently sets `bCastVolumetricShadow`, a separate control. Bypass its camera-derived `ImcSunAtten` for the shared light. Start with Beer shadow maps by disabling **Ray March Volume Shadow** on the advanced output. Compare secondary tracing for flight through tall clouds. | Two ground patches under different cloud cover receive different light. Entering a cloud leaves distant sunlight stable. |
| Sky Light | Start with movable `SLS_CapturedScene`, `SetRealTimeCapture(true)` and cloud `SetVisibleInRealTimeSkyCaptures(true)`. Suppress manual `RecaptureSky()` in this mode. Remove the camera-derived `EnvScale`, contact tint and intensity adjustments from the shared Sky Light for the comparison. Test cloud ambient occlusion separately. | A reflective sphere shows the changing sky without glass or vapor. Moving one camera alone cannot darken the world for another. |
| Storms | Retain the ribbon, point light, reduced-flash behavior and optional corona. The current in-cloud flash is in [the custom march][march]. Try a bounded, density-weighted material emissive term driven by world strike position and time. Compare separately with experimental `r.VolumetricCloud.EnableLocalLightsSampling` (default 0). | Force seed 0. Compare strike alignment, brightness and temporal trails. Avoid counting both flash paths together. |
| Near-field flight | The 18-step IMC loop, wing strobes, rain curtains and custom shafts also live in the marcher. Prototype only missing near-field scattering in the overlay, with a depth cutoff and per-view wing offsets. Evaluate UE shafts first. A below-deck rain curtain needs its own treatment outside the shell. | Bank past a bright cloud. Check cockpit edges, visibility in dense IMC, wing glow and wet-to-dry transitions. Retain RDG for scenarios where these differences matter. |

See Epic's [Volumetric Cloud overview](https://dev.epicgames.com/documentation/unreal-engine/volumetric-cloud-component-in-unreal-engine) for shadowing and capture tradeoffs. The native phase function, multiple scattering and temporal reconstruction will differ from Tailfin's three-lobe lighting, precomputed light volumes and wind-reprojected history.

## 5. Validate later, after build approval

The following PowerShell commands are for a future run from the **5.9 port copy**. Run the editor build first. Check the log and stop on failure. After opening the test map, run `Automation RunTests Tailfin.Rendering` in the editor console with rendering enabled. Confirm all tests listed in the [audit](Plugin_Audit.md#completed-checks) are discovered and pass. They cover plugin state, transforms and routing across worlds. Native pixels and GPU costs require additional checks.

```powershell
$engine = 'E:\EpicGames\UE_5.9\Engine'
$project = (Resolve-Path .\UnrealTail.uproject).Path
& "$engine\Build\BatchFiles\Build.bat" UnrealTailEditor Win64 Development "-Project=$project" -WaitMutex
```

Run each mode separately and use fresh output directories. Before native captures, update [ApplyShot][scene] so its sky luminance and actor flag overrides respect the selected mode. It currently switches the sky luminance factor between `(1, 1, 1)` and `(4.5, 4.5, 4.8)` based on the shot's sky flag. Hold that factor constant across matched UE-sky comparisons. Log the effective mode for each shot to catch silent fallback.

```powershell
$editor = "$engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$run = Join-Path $PWD.Path ("Saved\UE59Checks\" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
& $editor $project -game -CaptureTailfinScreenshots "-ScreenshotDir=$run\Standard" -RenderOffscreen -ResX=960 -ResY=540 -unattended -NoSound
& $editor $project -game -CaptureTailfinAudit "-ScreenshotDir=$run\Audit" -RenderOffscreen -ResX=1280 -ResY=720 -unattended -NoSound
```

| Check | Passing evidence |
| --- | --- |
| Reference and switching | Compare 17 standard and four audit shots against 5.8 and then 5.9 RDG. Exercise both mode directions, clear → storm → clear, a missing material and actor destruction. No double sky, residual layer, stale cloud history or unexpected glass reset. |
| Multiple views | In two PIE worlds use clear and storm independently. Repeat [split screen](images/18_split_screen_weather.png) at 4,400 m and 1,200 → 9,000 m. Only the second glass clears. Repeat with the default volumetric target and `r.VolumetricRenderTarget=0`. Check all faces of a manually triggered `SceneCaptureCube` with `bCaptureEveryFrame=false`. |
| Motion and scale | Record consecutive frames across a roll, FOV cut, rapid climb through the base, origin shift, teleport, wind reversal and resize. Watch for swimming, trails, deck clipping and seams. Compare native contact to the CPU sensor at matched positions. |
| Rendering cost | At matched resolution, exposure, camera path, GPU and scalability, record median and p95 GPU time and peak memory. Separate steady flight, first cloud activation, preset changes and capture updates. Native frames should show no `Tailfin.Bake*`, `Tailfin.CloudRaymarch` or `Tailfin.CloudResolve`. Check retained allocations after switching as well as a cold native start. |
| Quality and packaging | Tune `SetViewSampleCountScale`, `SetReflectionViewSampleCountScale` and the shadow equivalents independently. The Tailfin raw and resolve edge caps apply only to RDG. Test a cooked Win64 game for missing plugin materials, volume textures and shader permutations. |

**Decision** — Promote the native mode only after the flight checks pass and measured cost fits the project's frame and memory budgets. Until then, preserve RDG as the default and record which features still require it. Roll back a native trial by selecting RDG, deactivating the native component and restoring the prior sky and lighting settings. Use the untouched 5.8 copy for an engine rollback.

## 6. Is there a useful Epic PR?

**One narrow candidate is runtime control of the tracing distance mode.** The installed `VolumetricCloudComponent.h` exposes `TracingMaxDistanceMode` as editor-editable and Blueprint-read-only. There is a `SetTracingMaxDistance` for the numeric distance, but no corresponding mode setter. The proxy copies the enum at creation and the shader implements both modes. A fixed mode chosen before registration is sufficient for this port.

Pursue a PR only if a reproducible use case needs to change the mode during play, such as switching between ground and high-altitude views with a short tracing budget.

1. Check Epic's current `release` branch for an existing fix. Reproduce in a minimal stock scene with no Tailfin dependency. Fix the distance and choose a view where entry into the layer consumes a substantial part of that distance.
2. Consider an exported `SetTracingMaxDistanceMode` following the component's existing change guard and render-state invalidation pattern. For Blueprint use, verify enum reflection and UHT compatibility. The installed enum uses plain `UENUM()`. Preserve existing defaults, serialization and shader behavior.
3. Test both directions on a registered movable component, a repeated identical value, unchanged legacy maps and Blueprint invocation if exposed. Include before/after captures and test results. Keep the Tailfin assets, presets, custom shaders and private renderer code out of the patch.
4. Follow [Epic's contribution instructions](https://dev.epicgames.com/documentation/en-us/unreal-engine/contributing-to-the-unreal-engine) in a separate Unreal Engine source fork. Compile and test against the current target branch before submission. Epic requires disclosure of AI tools used, human review and testing of generated code, and a contributor-written PR description.

No upstream change is required to try the material path. If the fixed mode works for the intended flights, keep the integration in the plugin.

[actor]: ../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereActor.cpp
[view]: ../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinAtmosphereViewExtension.cpp
[presets]: ../Plugins/TailfinAtmosphere/Source/TailfinAtmosphere/Private/TailfinWeatherPresets.cpp
[march]: ../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudRaymarchPS.usf
[composite]: ../Plugins/TailfinAtmosphere/Shaders/Private/TailfinCloudCompositePS.usf
[scene]: ../Source/UnrealTail/Private/TailfinTestSceneActor.cpp
