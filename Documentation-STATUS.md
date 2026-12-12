# GMC Engine 1.0 verification status

| System | 1.0 status |
|---|---|
| Core lifecycle and logging | Implemented; host tested |
| Math and camera matrices | Implemented; host tested |
| ECS registry | Implemented; host tested |
| Scene hierarchy and transforms | Implemented; host tested |
| Scene save/load | Implemented for names + local transforms; host tested |
| Procedural cube/plane/UV sphere meshes | Implemented; host tested |
| AABB and basic gravity integration | Implemented; host tested; not a full physics solver |
| Job pool and future tasks | Implemented; host tested |
| Input queue and key/touch state | Implemented; host tested |
| Typed event bus | Implemented; host tested |
| Asset metadata + recursive scanner | Implemented; host tested; no decoding/import pipeline |
| Android NativeActivity/EGL/OpenGL ES demo | Source included; APK/device not verified |
| Vulkan | Capability probe only; no renderer |
| Desktop editor | CLI preview only; no graphical editor |
| Production rendering / PBR / shadows | Not implemented |
| Full physics / audio / animation / networking / AI / gameplay scripting | Not implemented |

Host verification command: `cmake --build build -j2 && ctest --test-dir build --output-on-failure`.
