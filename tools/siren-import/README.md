# siren-import

Offline converter: **FBX → Ogre-Next v2 `.mesh`**. Run it on your PC when an asset changes; the game only loads the `.mesh`.

```bat
siren-import <input.fbx> <output-folder> [--name <name>] [--meshtool <OgreMeshTool.exe>] [--keep-xml]
```

Example, from the repo root after building:

```bat
build\vs2022\tools\siren-import\Debug\siren-import.exe C:\Art\crate.fbx media\models
```

This writes `media\models\crate.mesh`, `crate.material.json` and the textures it uses (copied and renamed `crate_<file>`).

## How it works

1. **ufbx** reads the FBX (`FbxLoader.cpp`). The scene is converted to the engine's convention: right-handed, Y up, 1 unit = 1 metre.
2. Every mesh in the file is flattened into world space and its faces are triangulated. Triangles are grouped by material, so each material becomes one submesh (one draw call). Duplicate vertices are merged into an index buffer.
3. The result is written as Ogre's text format, `.mesh.xml` (`OgreXmlWriter.cpp`).
4. Ogre's own **OgreMeshTool** turns the XML into a binary v2 `.mesh`, generating tangents for normal mapping and packing the vertex data for the GPU.
5. Each material's PBR inputs (base colour, normal, roughness, metalness and their textures) are written to `<name>.material.json` (`MaterialWriter.cpp`), and the textures are copied next to it.

## Decisions

| Decision | Why |
|---|---|
| Offline tool, not a runtime loader | FBX parsing is slow and the files are large. The game ships only GPU-ready `.mesh` files, and no FBX code. |
| Write XML, let OgreMeshTool make the binary | The binary `.mesh` format is internal to Ogre and changes between versions. OgreMeshTool always matches your Ogre-Next build, and siren-import needs no Ogre headers, DLLs or render system. The cost is one extra process per file, which doesn't matter offline. |
| Bake node transforms into vertices | Right for static props and levels. Skinned characters will keep their bind pose (PR 4). |
| Material names are prefixed with the mesh name (`crate/Metal`) | Ogre's material names are global, so two files that both have a "Metal" material would clash. |
| Full-float positions and UVs (`-O qs`, no `p`/`u`) | Half floats save memory but lose precision on big meshes such as level geometry. |
| Textures are found by trying the absolute path, then the path relative to the FBX, then the bare file name next to the FBX | FBX files keep the path from the artist's PC, which is often wrong on yours. |
| Base colour is white when there's a texture | The colour is multiplied by the texture, and exporters often leave a grey 0.8 there, which would darken it. |
| Alpha test (cut at 50%) when the base colour texture has an alpha channel | Cut-outs like hair strands and lashes are common, and alpha testing needs no sorting. Real blending (glass, soft edges) can come later. |
| ufbx fetched from GitHub at tag `v0.21.2` | ufbx is not in vcpkg. It is two files with an MIT / public-domain licence, so it's safe for a commercial release. |

## Requirements

- `OgreMeshTool.exe` from your Ogre-Next build (it is built by default). CMake looks in `%OGRE_NEXT_DIR%\build\sdk\bin\Release`, then `build\bin\Release`, then the Debug folders, and bakes the path into siren-import. Use `--meshtool` to point somewhere else.
- `plugins_tools.cfg` must sit next to `OgreMeshTool.exe` (Ogre's build puts it there). OgreMeshTool uses it to load Ogre's "NULL" render system, which lets it build meshes without a GPU.

## Not yet

Skeletons (`.skeleton`) come in PR 4. Textures are copied as they are (PNG etc.), not converted to compressed GPU formats such as BC7, which would load faster and use less video memory.
