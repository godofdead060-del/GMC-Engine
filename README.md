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

## Model Context Protocol (MCP)

GMC includes a JSON-RPC 2.0 MCP protocol library with a server registry, a client core,
resource listing/reading, tool discovery/calls, and approval gates for destructive tools.

### Workspace MCP server

The host build produces `gmc_mcp_server`. Run it with the desired project directory as
its working directory and connect an MCP host to its standard input/output using the
MCP stdio transport. It currently exposes read-only tools:

- `gmc.engine.info` — server and workspace information.
- `gmc.workspace.list_files` — bounded recursive workspace listing.
- `gmc.workspace.read_text` — reads workspace text files up to 256 KiB.

The server rejects absolute paths and canonical paths outside its workspace. It does not
write or delete project files.

### MCP client library

Use `gmc::mcp::StdioProcess` to launch an MCP server executable without invoking a shell,
then bind `gmc::mcp::Client` to `process.Request`. The process adapter uses stdin/stdout
JSON-RPC lines, has bounded response waits, and passes executable arguments separately.
`MakeLineTransport` is also available when the host already owns the pipes.

The client supports initialization, tool/resource discovery, tool calls and resource reads.
Connection configuration UI, remote Streamable HTTP transport, and external-tool permission
UI are not yet integrated into the Android editor. Android deployments should use only MCP
server processes explicitly available within the app's permitted execution environment.

### Embedding engine actions

Engine hosts can register tool handlers with `gmc::mcp::Server::RegisterTool`.
Handlers marked destructive are denied unless the host installs an approval callback.
The current standalone workspace server is read-only; it is not yet a live scene-control
endpoint for an already-running editor session.

## Remaining integration work

- Finish and verify GPU skinning on every renderer, and test imported animated characters with real assets.
- Connect terrain generation/sculpt/paint tools to a usable editor workflow, including save/load.
- Add audio asset loading and editor controls; add a Linux output backend.
- Expand numeric visual graphs into an event/action graph with an editor UI, persistence and runtime execution.
- Complete relocatable desktop and Android distribution workflows, including dependency/resource checks and release signing guidance.
- Run Windows, Linux and Android CI, then perform physical-device runtime tests.

## Quality and release policy

CI runs host builds/tests and an Android ARM64 debug APK build. A CI pass is not a substitute for manual runtime validation. Version labels describe milestones and do not claim parity with Unity or Unreal Engine. The project will only mark a feature complete after its implementation and relevant tests are verified.
