#include "siren/Engine.h"

#include "ImGuiRenderer.h"

#include <Compositor/OgreCompositorManager2.h>
#include <OgreAbiUtils.h>
#include <OgreArchiveManager.h>
#include <OgreCamera.h>
#include <OgreHlmsManager.h>
#include <OgreHlmsUnlit.h>
#include <OgreRoot.h>
#include <OgreStringConverter.h>
#include <OgreWindow.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <spdlog/spdlog.h>

#include <stdexcept>

namespace siren
{
    namespace
    {
        // OGRE_BUILD_SUFFIX is "_d" in Debug builds, so we load the plugin that matches our build.
        const char *kVulkanPlugin = "RenderSystem_Vulkan" OGRE_BUILD_SUFFIX;
        const char *kVulkanRenderSystem = "Vulkan Rendering Subsystem";
        const char *kWorkspaceName = "Siren/MainWorkspace";
    }  // namespace

    Engine::Engine( const EngineConfig &config ) : mConfig( config )
    {
        initSdl();
        initOgre();
        initImGui();
        spdlog::info( "Siren engine started ({}x{}, Vulkan)", mConfig.width, mConfig.height );
    }

    Engine::~Engine()
    {
        // Tear down in reverse order of creation. ImGui's renderer owns Ogre objects,
        // so it must go before Ogre::Root.
        mImGuiRenderer.reset();
        if( ImGui::GetCurrentContext() )
        {
            ImGui_ImplSDL3_Shutdown();
            ImGui::DestroyContext();
        }
        OGRE_DELETE mRoot;  // also destroys the render window, scene manager and camera
        if( mWindow )
            SDL_DestroyWindow( mWindow );
        SDL_Quit();
    }

    void Engine::initSdl()
    {
        if( !SDL_Init( SDL_INIT_VIDEO | SDL_INIT_GAMEPAD ) )
            throw std::runtime_error( std::string( "SDL_Init failed: " ) + SDL_GetError() );

        // SDL owns the window; Ogre draws into it. HIGH_PIXEL_DENSITY gives a sharp
        // image on high-DPI screens instead of a stretched low-res one.
        mWindow = SDL_CreateWindow( mConfig.title.c_str(), mConfig.width, mConfig.height,
                                    SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY );
        if( !mWindow )
            throw std::runtime_error( std::string( "SDL_CreateWindow failed: " ) + SDL_GetError() );
    }

    void Engine::initOgre()
    {
        // No plugins.cfg / ogre.cfg: we pick the plugin and settings in code.
        const Ogre::AbiCookie abiCookie = Ogre::generateAbiCookie();
        mRoot = OGRE_NEW Ogre::Root( &abiCookie, "", "", "Ogre.log" );

        mRoot->loadPlugin( kVulkanPlugin, false, nullptr );
        Ogre::RenderSystem *renderSystem = mRoot->getRenderSystemByName( kVulkanRenderSystem );
        if( !renderSystem )
            throw std::runtime_error( "Ogre-Next Vulkan render system not available" );
        mRoot->setRenderSystem( renderSystem );
        mRoot->initialise( false );  // false: we create the window ourselves below

        // Hand SDL's native window (HWND) to Ogre so Vulkan renders into it.
        void *hwnd = SDL_GetPointerProperty( SDL_GetWindowProperties( mWindow ),
                                             SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr );
        if( !hwnd )
            throw std::runtime_error( "Could not get the Win32 window handle from SDL" );

        int pixelWidth = 0;
        int pixelHeight = 0;
        SDL_GetWindowSizeInPixels( mWindow, &pixelWidth, &pixelHeight );

        Ogre::NameValuePairList params;
        params["externalWindowHandle"] =
            Ogre::StringConverter::toString( reinterpret_cast<uintptr_t>( hwnd ) );
        params["gamma"] = "Yes";  // sRGB back buffer: correct colours for PBR later on
        params["vsync"] = mConfig.vsync ? "Yes" : "No";
        mRenderWindow = mRoot->createRenderWindow( mConfig.title, static_cast<Ogre::uint32>( pixelWidth ),
                                                   static_cast<Ogre::uint32>( pixelHeight ), false,
                                                   &params );

        registerHlms();

        mSceneManager = mRoot->createSceneManager( Ogre::ST_GENERIC, 1u, "Siren/Scene" );
        mCamera = mSceneManager->createCamera( "Siren/MainCamera" );
        mCamera->setPosition( Ogre::Vector3( 0, 2, 10 ) );
        mCamera->lookAt( Ogre::Vector3( 0, 0, 0 ) );
        mCamera->setNearClipDistance( 0.1f );
        mCamera->setFarClipDistance( 1000.0f );
        mCamera->setAutoAspectRatio( true );

        // Compositor = Ogre-Next's description of how a frame is drawn. The basic workspace
        // clears the screen and renders every render queue (3D scene first, ImGui last).
        Ogre::CompositorManager2 *compositor = mRoot->getCompositorManager2();
        compositor->createBasicWorkspaceDef( kWorkspaceName, Ogre::ColourValue( 0.08f, 0.09f, 0.12f ) );
        compositor->addWorkspace( mSceneManager, mRenderWindow->getTexture(), mCamera, kWorkspaceName,
                                  true );
    }

    void Engine::registerHlms()
    {
        // Hlms = Ogre-Next's material system. It builds shaders from template files that
        // ship with Ogre-Next (Samples/Media/Hlms). M0 only needs Unlit (used by ImGui);
        // PBS (lit 3D materials) gets added in M1.
        const Ogre::String mediaRoot = Ogre::String( SIREN_OGRE_MEDIA_DIR ) + "/";
        Ogre::ArchiveManager &archives = Ogre::ArchiveManager::getSingleton();

        Ogre::String      mainFolder;
        Ogre::StringVector libraryFolders;
        Ogre::HlmsUnlit::getDefaultPaths( mainFolder, libraryFolders );

        Ogre::Archive    *mainArchive = archives.load( mediaRoot + mainFolder, "FileSystem", true );
        Ogre::ArchiveVec libraryArchives;
        for( const Ogre::String &folder : libraryFolders )
            libraryArchives.push_back( archives.load( mediaRoot + folder, "FileSystem", true ) );

        auto *unlit = OGRE_NEW Ogre::HlmsUnlit( mainArchive, &libraryArchives );
        mRoot->getHlmsManager()->registerHlms( unlit );
    }

    void Engine::initImGui()
    {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::StyleColorsDark();
        ImGui::GetIO().IniFilename = nullptr;  // don't write imgui.ini next to the exe (yet)

        // SDL3 backend = ImGui input (mouse, keyboard, gamepad nav). "Other" = we bring
        // our own renderer (ImGuiRenderer) instead of ImGui's Vulkan/OpenGL ones.
        ImGui_ImplSDL3_InitForOther( mWindow );
        mImGuiRenderer = std::make_unique<ImGuiRenderer>( mRoot, mSceneManager );
    }

    void Engine::pollEvents()
    {
        SDL_Event event;
        while( SDL_PollEvent( &event ) )
        {
            ImGui_ImplSDL3_ProcessEvent( &event );
            mInput.handleEvent( event );

            switch( event.type )
            {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                mQuit = true;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                // Tell Ogre so it recreates the swapchain at the new size.
                mRenderWindow->windowMovedOrResized();
                break;
            case SDL_EVENT_WINDOW_MINIMIZED:
                mMinimized = true;
                break;
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_MAXIMIZED:
                mMinimized = false;
                break;
            default:
                break;
            }
        }
    }

    void Engine::run( const FrameCallback &onFrame )
    {
        Uint64 previous = SDL_GetPerformanceCounter();
        const double frequency = static_cast<double>( SDL_GetPerformanceFrequency() );

        while( !mQuit )
        {
            mInput.beginFrame();
            pollEvents();

            const Uint64 now = SDL_GetPerformanceCounter();
            const float  dt = static_cast<float>( static_cast<double>( now - previous ) / frequency );
            previous = now;

            if( mInput.wasKeyPressed( SDL_SCANCODE_ESCAPE ) )
                mQuit = true;
            if( mInput.wasKeyPressed( SDL_SCANCODE_F1 ) )
                mShowDebugPanel = !mShowDebugPanel;

            // A minimised window has a 0x0 swapchain: skip rendering instead of drawing into it.
            if( mMinimized )
            {
                SDL_Delay( 16 );
                continue;
            }

            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            if( mShowDebugPanel )
                drawDebugPanel( dt );
            if( onFrame )
                onFrame( dt );
            ImGui::Render();
            mImGuiRenderer->update( ImGui::GetDrawData() );

            if( !mRoot->renderOneFrame() )
                mQuit = true;
        }
    }

    void Engine::drawDebugPanel( float dt )
    {
        ImGui::SetNextWindowPos( ImVec2( 10, 10 ), ImGuiCond_FirstUseEver );
        if( ImGui::Begin( "Siren debug (F1)" ) )
        {
            const ImGuiIO &io = ImGui::GetIO();
            ImGui::Text( "FPS: %.1f (%.2f ms avg)", io.Framerate, 1000.0f / io.Framerate );
            ImGui::Text( "Last frame: %.2f ms", dt * 1000.0f );
            ImGui::Text( "Gamepad: %s", mInput.hasGamepad() ? "connected" : "none" );
        }
        ImGui::End();
    }
}  // namespace siren
