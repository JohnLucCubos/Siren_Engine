#pragma once

#include "siren/Input.h"

#include <functional>
#include <memory>
#include <string>

struct SDL_Window;

namespace Ogre
{
    class Root;
    class Window;
    class SceneManager;
    class Camera;
}  // namespace Ogre

namespace siren
{
    class ImGuiRenderer;

    struct EngineConfig
    {
        std::string title = "Siren";
        int         width = 1280;
        int         height = 720;
        bool        vsync = true;
    };

    /// Owns the window, the Ogre-Next renderer (Vulkan), ImGui and input, and runs the main loop.
    ///
    /// Usage:
    ///     siren::Engine engine( { .title = "My game" } );
    ///     engine.run( []( float dt ) { /* game update + ImGui calls */ } );
    class Engine
    {
    public:
        using FrameCallback = std::function<void( float dtSeconds )>;

        explicit Engine( const EngineConfig &config = {} );
        ~Engine();
        Engine( const Engine & ) = delete;
        Engine &operator=( const Engine & ) = delete;

        /// Runs until the window closes, Esc is pressed or requestQuit() is called.
        /// onFrame runs once per frame, inside an ImGui frame, so it may call ImGui:: functions.
        void run( const FrameCallback &onFrame );
        void requestQuit() { mQuit = true; }

        Input       &input() { return mInput; }
        const Input &input() const { return mInput; }

    private:
        void initSdl();
        void initOgre();
        void registerHlms();
        void initImGui();
        void pollEvents();
        void drawDebugPanel( float dt );

        EngineConfig mConfig;
        Input        mInput;
        bool         mQuit = false;
        bool         mMinimized = false;
        bool         mShowDebugPanel = true;

        SDL_Window          *mWindow = nullptr;
        Ogre::Root          *mRoot = nullptr;
        Ogre::Window        *mRenderWindow = nullptr;
        Ogre::SceneManager  *mSceneManager = nullptr;
        Ogre::Camera        *mCamera = nullptr;
        std::unique_ptr<ImGuiRenderer> mImGuiRenderer;
    };
}  // namespace siren
