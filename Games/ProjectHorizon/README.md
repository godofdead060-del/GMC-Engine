# Project Horizon

Project Horizon is an original scalable-realistic open-world action-adventure game built on GMC Engine 1.0. It does not reuse GTA characters, story, locations, missions, music, or proprietary assets.

## Repository integration

- This game lives under `Games/ProjectHorizon`; the GMC engine remains in `Engine/` and `Editor/`.
- The game uses the existing GMC scene/ECS model and desktop raylib host.
- The first playable slice is a Windows desktop prototype. Android is the next platform integration milestone and must use the existing NativeActivity/EGL/OpenGL ES 3 path; it is not claimed complete by this milestone.
- No changes are made to the repository's `main` branch.

## Prototype controls

- WASD: walk / steer
- Shift: move faster
- Mouse right button + move: orbit camera
- E: enter / exit the prototype vehicle
- Escape: release mouse / close window

The prototype includes a blockout coastal-city district, a controllable player, an arcade prototype vehicle, play-area boundary constraints, a follow camera, a destination marker, and a minimal objective. Art is deliberately blockout geometry until the gameplay loop is verified.

## Build

Configure the repository with the existing desktop editor option enabled:

```sh
cmake -S . -B build -G Ninja -DGMC_BUILD_TESTS=ON -DGMC_BUILD_DESKTOP_EDITOR=ON -DGMC_ENABLE_VULKAN=OFF
cmake --build build --target project_horizon -j2
```

Run `build/Games/ProjectHorizon/project_horizon` (the exact executable location can vary by generator/platform).

## Current scope and honest status

This is a first playable greybox, not an AAA production build. It does not yet contain streamed world cells, vehicle rigid-body simulation, production character animation, NPC schedules, story missions, save slots, volumetric rendering, or Android gameplay. Those systems are scheduled below and must be tested before being marked complete.

## Architecture

- **Engine integration:** GMC ECS `World`, entity transforms, renderer/asset systems as they become available.
- **Game layer:** player controller, vehicle controller, interaction state, mission state, world-region definitions.
- **Platform layer:** desktop host now; Android host adapter later.
- **Rendering:** scalable quality tiers. Low: forward PBR + baked/cheap AO; Medium: dynamic shadows + screen-space AO; High: HDR environment lighting + planar water reflections + volumetric fog + post effects.
- **Assets:** original or properly licensed models, textures, audio and music only.

## Roadmap

1. **Playable greybox (current):** player movement, camera, enter/exit vehicle, district blockout, collision boundaries, objective marker.
2. **Gameplay foundation:** fixed-step controller, robust collision/physics integration, input abstraction, save/load and interaction system.
3. **Rendering foundation:** material pipeline and texture maps, HDRI/IBL, AO, shadow quality tiers, reflection probes/planar reflections.
4. **Environment:** modular buildings, roads, terrain, vegetation, water, weather, day/night, world-cell streaming.
5. **Characters and AI:** animation controller, navigation, schedules, conversations and reactive behaviour.
6. **Vehicles and traffic:** suspension, tire forces, vehicle damage, traffic routes and emergency response.
7. **Story and missions:** original protagonists, cinematic dialogue, mission graph, choices and endings.
8. **Audio and polish:** spatial audio, ambience, original soundtrack, profiling, accessibility and QA.
9. **Android:** touch controls, GLES3 renderer parity, memory/performance budgets, physical-device validation.
10. **Release hardening:** Windows/Android CI, packaging, asset provenance, performance and regression tests.

## Graphics feature implementation map

| Requested feature | Planned implementation |
|---|---|
| Displacement map | Height textures with tessellation where supported; adaptive CPU/GPU mesh displacement fallback |
| Clearcoat | Layered GGX clearcoat BRDF |
| Ambient occlusion | GTAO/SSAO with quality-tier fallback |
| HDRI sky | Equirectangular/cubemap environment and IBL prefiltering |
| Roughness map | glTF metallic-roughness workflow and separate roughness support |
| Planar reflection | Reflection camera + render target, selectively enabled for water/mirrors |
| Particle system | CPU baseline and GPU particle path where supported |
| Volumetric fog | Froxel/ray-marched path on capable hardware, height-fog fallback |
| Depth of field | Post-process camera CoC blur, high tier only |
| Colour grading | 3D LUT post-process, with exposure/white-balance controls |

## Performance principles

- Keep gameplay simulation independent of render quality.
- Use fixed-step simulation and interpolated rendering.
- Stream world cells around the player; unload distant cells safely.
- Use LOD/HLOD, instancing, occlusion culling and texture mipmaps.
- Android targets need explicit memory budgets and scalable settings.
- Expensive effects are opt-in quality tiers, never mandatory for gameplay.
