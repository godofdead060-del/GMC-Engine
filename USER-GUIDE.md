# GMC Engine 1.0 — Usable Host Build

This package includes a working **text-mode project/scene editor** and the C++ engine source. It is not a graphical 3D editor and does not yet render meshes to the screen.

## Run the included Linux executable

From the extracted folder:

```sh
./build/gmc_editor
```

The binary in `build/` is built for Linux x86-64 (glibc). It is not an Android APK, Windows EXE, or Android/ARM executable.

## Build on Android with Termux

Keep Termux installed. Install the build tools:

```sh
pkg update
pkg install clang cmake ninja make
```

Extract this ZIP, enter the `GMC-Engine-1.0` folder, and run:

```sh
chmod +x build_host.sh
./build_host.sh
./build/gmc_editor
```

This builds a native Termux executable for your phone. The Android APK target is separate and requires a compatible Android SDK/NDK; no APK is included in this package.

## Editor commands

```text
help
project My Project
entity add Player
entity add Camera
entity list
entity move 0 0 1 5
entity delete 1
mesh cube
mesh plane
mesh sphere
scene save scenes/level1.gmcscene
scene load scenes/level1.gmcscene
assets scan assets
stats
quit
```

Entity IDs are shown when entities are created. `entity move` changes local position. The mesh commands generate and validate procedural geometry data; they do not display that geometry in a GPU viewport.

## Current capabilities

- C++23 engine lifecycle and logging
- ECS entities/components
- Scene/world entities and transforms
- Versioned scene save/load for entity names and local transforms
- Procedural cube, plane, and UV-sphere mesh generation
- Camera/math helpers
- Basic gravity integration and AABB broadphase
- Worker job pool
- Keyboard/touch input state foundation
- Typed event bus
- Asset file scanner/catalog
- Android NativeActivity/EGL source foundation

## Not yet included

- GUI/visual scene editor or live 3D viewport
- GPU mesh upload, materials, PBR, lighting or shadows
- Full rigid-body/contact physics
- Production asset decoding/import
- Audio, skeletal animation, navigation, networking or gameplay AI
- Verified Android APK or Windows executable

## Verification

The Linux host build completed successfully and CTest passed 1/1. A smoke test exercised project naming, entity creation, transform editing, mesh generation, scene save/load, listing, and statistics.

The included Linux binary is supplied for immediate use on compatible Linux x86-64 systems. For the Vivo Y200e, build from source in Termux using the commands above.
