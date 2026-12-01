# FindOgreNext.cmake
#
# Finds an Ogre-Next build made with Ogre-Next's own build scripts.
# Ogre-Next is not in vcpkg, so we point at it with OGRE_NEXT_DIR, which is
# the Ogre-Next source checkout (the folder that contains build/sdk).
#
# Expected layout (made by building the INSTALL target):
#   ${OGRE_NEXT_DIR}/build/sdk/include/OGRE/OgreRoot.h
#   ${OGRE_NEXT_DIR}/build/sdk/lib/{Debug,Release}/OgreMain[_d].lib
#   ${OGRE_NEXT_DIR}/build/sdk/bin/{Debug,Release}/OgreMain[_d].dll
#   ${OGRE_NEXT_DIR}/Samples/Media/Hlms   (shader templates)
#
# Defines:
#   OgreNext::Main        imported shared library (OgreMain)
#   OgreNext::HlmsUnlit   imported shared library (unlit material system, used by ImGui)
#   OgreNext::HlmsPbs     imported shared library (PBR material system, used for 3D meshes)
#   OgreNext_VULKAN_DLL_DEBUG / _RELEASE   Vulkan render system plugin DLL (loaded at runtime)
#   OgreNext_MEDIA_DIR    folder that holds the Hlms shader templates
#   OgreNext_MESHTOOL     OgreMeshTool.exe (turns .mesh.xml into binary .mesh), if it was built

set(OGRE_NEXT_DIR "$ENV{OGRE_NEXT_DIR}" CACHE PATH "Ogre-Next source checkout (contains build/sdk)")
set(_ogre_sdk "${OGRE_NEXT_DIR}/build/sdk")

# Ogre-Next can be built with its new project name ("OgreNext*" / "OGRE-Next"); accept both.
find_path(OgreNext_INCLUDE_DIR OgreRoot.h
    PATHS "${_ogre_sdk}/include/OGRE" "${_ogre_sdk}/include/OGRE-Next"
    NO_DEFAULT_PATH)

set(OgreNext_MEDIA_DIR "${OGRE_NEXT_DIR}/Samples/Media")

# _siren_find_ogre_lib(<name> <base names...>)
# Creates OgreNext::<name> from the Debug (_d) and Release builds that exist.
function(_siren_find_ogre_lib name)
    set(bases ${ARGN})
    set(tgt OgreNext::${name})
    add_library(${tgt} SHARED IMPORTED GLOBAL)
    set_target_properties(${tgt} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${OgreNext_INCLUDE_DIR}")

    foreach(cfg DEBUG RELEASE)
        if(cfg STREQUAL "DEBUG")
            set(sfx "_d")
            set(dir "Debug")
        else()
            set(sfx "")
            set(dir "Release")
        endif()
        list(TRANSFORM bases APPEND "${sfx}" OUTPUT_VARIABLE names)
        find_library(OgreNext_${name}_LIB_${cfg} NAMES ${names}
            PATHS "${_ogre_sdk}/lib/${dir}" NO_DEFAULT_PATH)
        list(TRANSFORM names APPEND ".dll" OUTPUT_VARIABLE dll_names)
        find_file(OgreNext_${name}_DLL_${cfg} NAMES ${dll_names}
            PATHS "${_ogre_sdk}/bin/${dir}" NO_DEFAULT_PATH)

        if(OgreNext_${name}_LIB_${cfg} AND OgreNext_${name}_DLL_${cfg})
            set_property(TARGET ${tgt} APPEND PROPERTY IMPORTED_CONFIGURATIONS ${cfg})
            set_target_properties(${tgt} PROPERTIES
                IMPORTED_IMPLIB_${cfg}   "${OgreNext_${name}_LIB_${cfg}}"
                IMPORTED_LOCATION_${cfg} "${OgreNext_${name}_DLL_${cfg}}")
        endif()
    endforeach()

    # RelWithDebInfo / MinSizeRel use the Release Ogre build.
    set_target_properties(${tgt} PROPERTIES
        MAP_IMPORTED_CONFIG_RELWITHDEBINFO "RELEASE;DEBUG"
        MAP_IMPORTED_CONFIG_MINSIZEREL "RELEASE;DEBUG")
endfunction()

if(OgreNext_INCLUDE_DIR)
    _siren_find_ogre_lib(Main OgreMain OgreNextMain)
    _siren_find_ogre_lib(HlmsUnlit OgreHlmsUnlit OgreNextHlmsUnlit)
    set_property(TARGET OgreNext::HlmsUnlit APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES
        "${OgreNext_INCLUDE_DIR}/Hlms/Unlit" "${OgreNext_INCLUDE_DIR}/Hlms/Common")
    _siren_find_ogre_lib(HlmsPbs OgreHlmsPbs OgreNextHlmsPbs)
    set_property(TARGET OgreNext::HlmsPbs APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES
        "${OgreNext_INCLUDE_DIR}/Hlms/Pbs" "${OgreNext_INCLUDE_DIR}/Hlms/Common")

    find_file(OgreNext_VULKAN_DLL_DEBUG NAMES RenderSystem_Vulkan_d.dll
        PATHS "${_ogre_sdk}/bin/Debug" NO_DEFAULT_PATH)
    find_file(OgreNext_VULKAN_DLL_RELEASE NAMES RenderSystem_Vulkan.dll
        PATHS "${_ogre_sdk}/bin/Release" NO_DEFAULT_PATH)

    # OgreMeshTool is built by default (OGRE_BUILD_TOOLS). Prefer Release: it is a tool, not
    # something we debug, and it runs much faster. It needs plugins_tools.cfg next to it.
    find_program(OgreNext_MESHTOOL NAMES OgreMeshTool OgreMeshTool_d
        PATHS "${_ogre_sdk}/bin/Release" "${OGRE_NEXT_DIR}/build/bin/Release"
              "${_ogre_sdk}/bin/Debug" "${OGRE_NEXT_DIR}/build/bin/Debug"
        NO_DEFAULT_PATH)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(OgreNext
    REQUIRED_VARS OgreNext_INCLUDE_DIR
    FAIL_MESSAGE "Ogre-Next not found. Set OGRE_NEXT_DIR to your Ogre-Next checkout and build its INSTALL target so build/sdk exists.")

if(OgreNext_FOUND AND NOT OgreNext_Main_LIB_DEBUG AND NOT OgreNext_Main_LIB_RELEASE)
    message(FATAL_ERROR "Found Ogre-Next headers but no OgreMain library under ${_ogre_sdk}/lib.")
endif()
if(OgreNext_FOUND AND NOT EXISTS "${OgreNext_MEDIA_DIR}/Hlms")
    message(FATAL_ERROR "Ogre-Next Hlms shader templates not found at ${OgreNext_MEDIA_DIR}/Hlms.")
endif()
