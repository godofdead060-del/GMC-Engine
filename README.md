# Games Master Creator (GMC) Engine

GMC Engine is an actively developed C++ game-engine project with an Android editor/runtime prototype and a desktop editor. It is **not yet a finished commercial or AAA engine**. Features described below are implemented foundations; platform integration and verification are tracked separately.

## Current foundations

- C++23 engine lifecycle, logging, typed events, profiling, ECS, scene hierarchy and versioned project/scene/prefab persistence.
- Desktop editor built with raylib and Android editor built with Dear ImGui + OpenGL ES 3.
- Procedural meshes, OBJ/STL/PLY and glTF/GLB importing, material/texture metadata, and texture decoding through stb, WebP and KTX2/Basis Universal.
- Skeletal data import, joint hierarchy, inverse-bind matrices, animation clips, interpolation, CPU preview on desktop and skinning shader/palette support in the Android renderer.
- Terrain mesh generation and sculpt/paint brush primitives. These are engine APIs, not yet a complete terrain-authoring UI.
- WAV PCM/float decoding, software audio mixing, and platform output on Windows and Android. Linux desktop output is not currently implemented.
- Numeric visual graph evaluation. This is not yet a full event-driven, node-editor visual scripting environment.
- Gameplay runtime with fixed-step updates, input, physics and transform/skeletal animation bindings.
- Android NativeActivity/EGL/OpenGL ES 3 build path and Windows/Linux host build/test paths.

## Build on Linux / Termux host

Requires CMake 3.25+, a C++23 compiler, Ninja (optional), and the desktop graphics development packages used by raylib.

```sh
cmake -S . -B build -G Ninja \
  -DGMC_BUILD_TESTS=ON \
  -DGMC_BUILD_DESKTOP_EDITOR=ON \
  -DGMC_ENABLE_VULKAN=OFF
cmake --build build -j2
ctest --test-dir build --output-on-failure
./build/gmc_editor
```

To stage a desktop installation:

```sh
cmake --install build --prefix package/stage
```

CMake also generates a ZIP package target when the desktop editor is enabled:

```sh
cmake --build build --target package
```

## Android build

Requires Android SDK, Android NDK, CMake and Gradle. The CI workflow builds an ARM64 debug APK using:

```sh
gradle :app:assembleDebug
```

A successful CI build proves compilation and packaging, not that every feature works on a physical phone. Device verification still requires installing and exercising the APK on supported hardware. Vulkan is currently a capability probe only; there is no Vulkan rendering backend.

## Remaining integration work

- Finish and verify GPU skinning on every renderer, and test imported animated characters with real assets.
- Connect terrain generation/sculpt/paint tools to a usable editor workflow, including save/load.
- Add audio asset loading and editor controls; add a Linux output backend.
- Expand numeric visual graphs into an event/action graph with an editor UI, persistence and runtime execution.
- Complete relocatable desktop and Android distribution workflows, including dependency/resource checks and release signing guidance.
- Run Windows, Linux and Android CI, then perform physical-device runtime tests.

## Quality and release policy

CI runs host builds/tests and an Android ARM64 debug APK build. A CI pass is not a substitute for manual runtime validation. Version labels describe milestones and do not claim parity with Unity or Unreal Engine. The project will only mark a feature complete after its implementation and relevant tests are verified.
