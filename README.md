# Siren_Engine
A Game Engine written in C++ and CMake following Agentic Engineering workflows. Engine to be developed using Ogre-Next, SDL3, Jolt, Vulkan, ColibriGUI, ImGui, Live2D Cubism SDK for Native, and Wwise SDK.

## Layout

| Folder | What |
|---|---|
| `engine/` | `Siren::Engine` library (window, Vulkan renderer, ImGui, input). See [engine/README.md](engine/README.md) |
| `sandbox/` | Test app that runs the engine |
| `tools/siren-import/` | Offline FBX → `.mesh` converter. See [tools/siren-import/README.md](tools/siren-import/README.md) |
| `cmake/` | `FindOgreNext.cmake`: finds your separately built Ogre-Next and its OgreMeshTool |

## Building (Windows 11, Visual Studio 2022)

Prerequisites:
1. **Vulkan SDK** (core install).
2. **Ogre-Next 3.x** built with the Vulkan render system, including its `INSTALL` target, so `build/sdk` exists. Build Debug for Debug builds of Siren and Release for Release builds (the C runtimes must match).
3. **Git** on `PATH`: CMake downloads ufbx (the FBX reader) from GitHub on first configure.
4. **vcpkg**, with the `VCPKG_ROOT` environment variable set. The copy bundled with Visual Studio works. SDL3, Dear ImGui and spdlog are installed automatically from `vcpkg.json` on first configure, at the versions pinned by `builtin-baseline` (vcpkg release 2026.10.16: SDL3 3.4.18, ImGui 1.92.9, spdlog 1.17.0). To update them, change `builtin-baseline` to a newer vcpkg commit.
5. Environment variable **`OGRE_NEXT_DIR`** = your Ogre-Next checkout, e.g. `C:\Dev\Ogre-next-build\Ogre\ogre-next`.

Then, from a Developer Command Prompt:

```bat
cmake --preset vs2022
cmake --build --preset debug
build\vs2022\sandbox\Debug\siren_sandbox.exe
```

Or open the folder in Visual Studio, pick the `vs2022` preset, and run `siren_sandbox`.
