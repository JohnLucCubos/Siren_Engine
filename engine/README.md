# engine (`Siren::Engine`)

Static library that owns the window, renderer, debug UI and input, and runs the main loop.

## Interface

```cpp
siren::Engine engine( { .title = "My game", .width = 1280, .height = 720 } );
engine.run( [&]( float dt ) {
    if( engine.input().isKeyDown( SDL_SCANCODE_W ) ) { /* move */ }
    ImGui::Text( "hello" );   // ImGui calls are allowed in the callback
} );
```

- `Engine`: creates everything in its constructor, tears it down in its destructor. `run()` loops until the window closes, Esc is pressed or `requestQuit()` is called. F1 toggles the debug panel (FPS, frame time, gamepad).
- `addAssetFolder(path)` / `spawnMesh("crate.mesh", x, y, z)`: load a mesh made by siren-import and place it in the world.
- **Free camera** (`EngineConfig::freeCamera`, on by default): hold right mouse to look, WASD to move, Q/E down/up, Shift for 4x speed, mouse wheel while looking to change speed. The debug panel shows the camera position and speed.
- `Input`: keyboard, mouse and first gamepad, refreshed each frame from SDL3 events. `isKeyDown` = held, `wasKeyPressed` = went down this frame.

## Files

| File | What it does |
|---|---|
| `include/siren/Engine.h`, `src/Engine.cpp` | SDL3 window, Ogre-Next Root + Vulkan render system, compositor workspace, main loop |
| `include/siren/Input.h`, `src/Input.cpp` | Input state from SDL3 events |
| `src/FreeCamera.*` | Debug fly camera (private) |
| `src/ImGuiRenderer.*` | Draws Dear ImGui through Ogre-Next (private) |

## Decisions (M0)

- **SDL3 owns the window, Ogre draws into it.** We pass SDL's HWND to Ogre as `externalWindowHandle`. SDL then handles input, resizing and gamepads, and Ogre only renders.
- **No `plugins.cfg` / `ogre.cfg`.** The Vulkan plugin is loaded in code, so there is no config dialog and nothing to ship next to the exe besides DLLs.
- **Ogre is a private dependency.** Games only see `Engine` and `Input` for now. Scene/ECS access comes in later milestones.
- **Own ImGui renderer.** Ogre-Next has no official ImGui backend. `ImGuiRenderer` copies ImGui's vertices into one dynamic buffer each frame (already in -1..1 screen space) and draws each ImGui command as an Ogre renderable with an Unlit, alpha-blended material, in render queue 200 with sorting off so ImGui's order is kept.
- **Single-threaded, variable timestep.** The fixed-step update loop from the spec comes with gameplay (M2).
- **Minimised window skips rendering** (a 0x0 swapchain is invalid in Vulkan).

## Decisions (M1)

- **HLMS PBS for every 3D mesh.** Metallic/roughness PBR, the same model Blender, Substance and Unreal use, so material values carry over between tools.
- **Fallback material `Siren/Default`.** A plain grey non-metal. Any submesh whose material isn't loaded uses it instead of Ogre's default white, and the log says how many did.
- **Lighting:** one directional sun (power PI, as in Ogre-Next's samples) plus hemisphere ambient (cool sky above, warm ground below). No shadows yet: they need a shadow node in the compositor.
- **Free camera stores yaw and pitch as two angles** and rebuilds the orientation each frame (yaw around world up, then pitch). Rotating the camera a little every frame instead slowly tilts the horizon. Pitch stops at ±89° because straight up or down has no defined yaw.
- **Free camera input is ignored while ImGui uses it**: looking only starts when the right click isn't on an ImGui window, and keys are ignored while an ImGui text box has focus.
- **One resource group per asset folder.** Initialising a group is what parses its `*.material.json`, and a group is only initialised once, so each folder gets its own. Meshes and textures are still found by file name across all groups, which is why siren-import prefixes texture names with the model name.
- **Materials come from `<model>.material.json`**, written by siren-import in Ogre-Next's Hlms JSON format and parsed by Ogre itself. The fallback material only covers submeshes with no matching entry.

## Known limitations

- ImGui clip rectangles are ignored, so content can spill out of a scrolled window.
- ImGui uses the legacy font-atlas path (one texture, built once), not ImGui 1.92's dynamic textures.
- No shadows and no environment map yet, so metals look flat.
- Hlms shader templates are read from your Ogre-Next checkout (`SIREN_OGRE_MEDIA_DIR`), so the exe only runs on the machine that built it. Copying media next to the exe comes with the resource manager.
