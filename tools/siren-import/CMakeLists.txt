# siren-import: offline asset converter (FBX -> Ogre-Next .mesh).
# It does not link Ogre. It writes Ogre's XML mesh format and then runs Ogre's own
# OgreMeshTool to turn that XML into the binary v2 .mesh the engine loads.
add_executable(siren_import
    main.cpp
    FbxLoader.h
    FbxLoader.cpp
    OgreXmlWriter.h
    OgreXmlWriter.cpp
    MaterialWriter.h
    MaterialWriter.cpp
)
set_target_properties(siren_import PROPERTIES OUTPUT_NAME siren-import)
target_link_libraries(siren_import PRIVATE ufbx)
target_compile_options(siren_import PRIVATE /W4 /permissive- /utf-8)

# Bake the OgreMeshTool path in as the default, so `siren-import in.fbx out/` just works.
# It can still be overridden on the command line with --meshtool.
if(OgreNext_MESHTOOL)
    target_compile_definitions(siren_import PRIVATE SIREN_OGRE_MESHTOOL="${OgreNext_MESHTOOL}")
else()
    message(WARNING "OgreMeshTool not found under ${OGRE_NEXT_DIR}/build. "
                    "siren-import will need --meshtool <path> to write .mesh files.")
endif()
