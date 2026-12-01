add_library(siren_engine STATIC
    include/siren/Engine.h
    include/siren/Input.h
    src/Engine.cpp
    src/Input.cpp
    src/ImGuiRenderer.h
    src/ImGuiRenderer.cpp
    src/FreeCamera.h
    src/FreeCamera.cpp
)
add_library(Siren::Engine ALIAS siren_engine)

target_include_directories(siren_engine PUBLIC include PRIVATE src)

# SDL3 and ImGui appear in our public headers / are used by games directly, so they are PUBLIC.
# Ogre-Next stays PRIVATE: games talk to Siren, not to Ogre, for now.
target_link_libraries(siren_engine
    PUBLIC  SDL3::SDL3 imgui::imgui spdlog::spdlog
    PRIVATE OgreNext::Main OgreNext::HlmsUnlit OgreNext::HlmsPbs)

# Where the Hlms shader templates live, and which Vulkan plugin DLL to load at runtime.
target_compile_definitions(siren_engine PRIVATE
    SIREN_OGRE_MEDIA_DIR="${OgreNext_MEDIA_DIR}")

target_compile_options(siren_engine PRIVATE /W4 /permissive- /utf-8)

# Games call this to copy every runtime DLL next to their .exe after building.
function(siren_copy_runtime_dlls target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:${target}>
            "$<IF:$<CONFIG:Debug>,${OgreNext_VULKAN_DLL_DEBUG},${OgreNext_VULKAN_DLL_RELEASE}>"
            $<TARGET_FILE_DIR:${target}>
        COMMAND_EXPAND_LISTS)
endfunction()
