# Games Master Creator (GMC) Engine 1.0

GMC Engine 1.0 is the first integrated foundation release in the planned 1.0 → 1.5 → 2.0 → … → 6.5/6.6 development path. It is a C++ engine foundation and Android rendering prototype, **not yet a finished commercial or AAA engine**.

## Included in 1.0

- C++23 engine lifecycle with clamped frame delta, frame counter, and lifecycle callbacks.
- Typed event bus and cross-platform logging.
- Math library: vectors, quaternions, transforms, column-major matrices, perspective projection, and look-at view matrix.
- ECS registry with generation-checked entities, typed component storage, component add/get/remove, and entity enumeration.
- Scene/world system with entity names, transforms, parent-child relationships, cycle prevention, world transform composition, and child detachment on parent deletion.
- Versioned text scene persistence for entity names and local transforms (`.gmcscene`).
- Camera view/projection helper.
- Procedural indexed cube, plane, and UV-sphere mesh generation, vertex normals/UVs, mesh validation, and bounds calculation.
- Physics foundation: AABB overlap, gravity/velocity integration, static-body handling, simple floor response, and O(n²) broadphase pair generation.
- Worker pool with idle waiting, failure tracking, and future-returning tasks.
- Input event queue and per-frame key/touch state.
- Asset metadata catalog and recursive directory scanner that classifies common model/texture/audio/shader extensions.
- Android NativeActivity + EGL/OpenGL ES 3 demo pipeline remains in source; desktop host build and tests are available.

## Build on Linux / Termux host

```sh
cmake -S . -B build -G Ninja \
  -DGMC_BUILD_TESTS=ON \
  -DGMC_BUILD_DESKTOP_EDITOR=ON \
  -DGMC_ENABLE_VULKAN=OFF
cmake --build build -j2
ctest --test-dir build --output-on-failure
./build/gmc_editor
```

A successful host build tests portable C++ systems. It does not prove an Android APK or Android-device renderer works.

## Android build

Requires a compatible Android SDK, Android NDK, CMake, and Gradle installation. The NativeActivity/EGL source is included, but this release has **not** been verified by building an APK or running on a physical Android device. Vulkan is only a device capability probe; there is no Vulkan renderer yet.

## Explicit limitations

This release does not include a GUI editor, production mesh/texture/model importer, GPU mesh upload/render path, PBR materials, real-time lighting/shadows, full rigid-body/contact solver, character controller, navmesh, audio playback/mixer, skeletal animation, networking, AI runtime, or C#/Python gameplay scripting. Physics is intentionally a small deterministic foundation, not a replacement for a mature physics engine. Asset scanning records metadata only; it does not decode or import assets. Scene serialization currently stores names and local transforms, not arbitrary ECS components or hierarchy relationships.

## Release policy

The project will move through meaningful integrated releases (1.0, 1.5, 2.0, 2.5 … 6.5/6.6). Version labels describe milestones, not a claim that GMC already matches Unity or Unreal.
