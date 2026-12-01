add_executable(siren_sandbox main.cpp)
target_link_libraries(siren_sandbox PRIVATE Siren::Engine)
target_compile_options(siren_sandbox PRIVATE /W4 /permissive- /utf-8)
# Where siren-import writes converted meshes (see tools/siren-import/README.md).
target_compile_definitions(siren_sandbox PRIVATE
    SIREN_SANDBOX_MODELS_DIR="${CMAKE_SOURCE_DIR}/media/models")
siren_copy_runtime_dlls(siren_sandbox)

# Run from the exe folder so Ogre.log and the DLLs sit together.
set_target_properties(siren_sandbox PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:siren_sandbox>")
