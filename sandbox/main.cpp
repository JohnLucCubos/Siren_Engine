// Siren sandbox: the smallest app that runs the engine.
// Shows the engine's debug panel plus a panel that echoes input, to check M0 works.
//
//   siren_sandbox.exe [mesh name...]
// Loads each named mesh (e.g. ShioriN.mesh) from the repo's media/models folder, which is
// where siren-import writes them. Several meshes are placed side by side, 2 m apart.

#include <siren/Engine.h>

#include <imgui.h>
#include <spdlog/spdlog.h>

#include <exception>

int main( int argc, char **argv )
{
    try
    {
        siren::Engine engine( { .title = "Siren Sandbox" } );

        if( argc > 1 )
            engine.addAssetFolder( SIREN_SANDBOX_MODELS_DIR );
        for( int i = 1; i < argc; ++i )
            engine.spawnMesh( argv[i], 2.0f * static_cast<float>( i - 1 ), 0.0f, 0.0f );

        engine.run(
            [&engine]( float )
            {
                const siren::Input &input = engine.input();

                ImGui::SetNextWindowPos( ImVec2( 10, 120 ), ImGuiCond_FirstUseEver );
                if( ImGui::Begin( "Input test" ) )
                {
                    ImGui::Text( "W A S D: %d %d %d %d", input.isKeyDown( SDL_SCANCODE_W ),
                                 input.isKeyDown( SDL_SCANCODE_A ),
                                 input.isKeyDown( SDL_SCANCODE_S ),
                                 input.isKeyDown( SDL_SCANCODE_D ) );
                    ImGui::Text( "Mouse L/R: %d %d", input.isMouseButtonDown( SDL_BUTTON_LEFT ),
                                 input.isMouseButtonDown( SDL_BUTTON_RIGHT ) );
                    ImGui::Text( "Left stick: %.2f %.2f", input.gamepadAxis( SDL_GAMEPAD_AXIS_LEFTX ),
                                 input.gamepadAxis( SDL_GAMEPAD_AXIS_LEFTY ) );
                    ImGui::Text( "Gamepad A (south): %d",
                                 input.isGamepadButtonDown( SDL_GAMEPAD_BUTTON_SOUTH ) );
                    ImGui::TextDisabled( "Esc quits, F1 toggles the debug panel" );
                }
                ImGui::End();
            } );
    }
    catch( const std::exception &e )
    {
        spdlog::critical( "Fatal error: {}", e.what() );
        return 1;
    }
    return 0;
}
