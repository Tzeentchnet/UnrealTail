# UnrealTail changelog

## 1.1.0 — 2026-12-26

### Added

- Experimental cloud column interleaving for stable views with at least 1,048,576 raw pixels. Enable it with `r.Tailfin.Interleave 1`. It defaults to off and restores full sampling during turns, camera cuts, lightning and nearby fog. [Compare the screenshots and GPU timings](README.md#cloud-sampling-comparison).
- Eight `Tailfin.Rendering` automation tests and repeatable [offscreen capture checks](docs/Plugin_Audit.md#how-to-check-changes) for multi-world rendering, split screen, weather transitions and GPU performance.
- A [UE 5.9 porting assessment](docs/UE59_Port_Guide.md). The project still targets UE 5.8.

### Changed

- Starting in `SkyClear` skips cloud cascade and history allocation. Returning to clear skies releases each view’s history and keeps existing cascades for reuse.
- Dense IMC now uses an 18-step near march above 0.85 core strength, skipping cascade bakes and temporal resolve. Set `r.Tailfin.DenseIMC 0` to use the full renderer.
- Stateless views retain no cloud history or windscreen film. Persistent views release cached state after more than 60 idle frames.

### Fixed

- Weather rendering is scoped to its Unreal world, preventing duplicate composites across Play In Editor sessions.
- Split-screen cameras now track cloud history, sky color, cloud contact, windscreen wetness and wing light positions independently. The first player still drives shared lighting.
- Camera cuts, large rolls and changes in raw or resolve size now invalidate only the affected view’s cloud history.
- Changing weather through the preset setter now initializes cloud contact and glass wetness consistently with editing the property.
- Lightning ribbons stay aligned with their flashes when the atmosphere actor moves, rotates or scales nonuniformly.

### Performance

On UE 5.8.4 with D3D12 and an RTX 5070, alternating columns reduced median GPU time for the three Tailfin passes from 2.735 ms to 1.646 ms at 1080p. The [benchmark and image comparisons](docs/Plugin_Audit.md#alternating-cloud-columns) cover six timing samples per mode on one GPU.

## 1.0 — Initial port (2026-12-18)

- Ported Tailfin’s procedural sky, aerial perspective and dual-cascade volumetric clouds to Unreal Engine 5.8 using C++ and HLSL.
- Added six weather presets, five time-of-day presets, lightning, wingtip strobes, cockpit vapor and windscreen rain.
- Included a test scene, [reference screenshots](README.md#visual-showcase) and a [guide to integrating Unreal’s sky and atmosphere](docs/Unreal_Standard_Atmosphere_Integration.md).
