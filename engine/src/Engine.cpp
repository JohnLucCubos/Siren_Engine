#include "siren/Engine.h"

#include "FreeCamera.h"
#include "ImGuiRenderer.h"

#include <Compositor/OgreCompositorManager2.h>
#include <OgreAbiUtils.h>
#include <OgreArchiveManager.h>
#include <OgreCamera.h>
#include <OgreHlmsManager.h>
#include <OgreHlmsPbs.h>
#include <OgreHlmsPbsDatablock.h>
#include <OgreHlmsUnlit.h>
#include <OgreItem.h>
#include <OgreLight.h>
#include <OgreResourceGroupManager.h>
#include <OgreRoot.h>
#include <OgreSceneManager.h>
#include <OgreSceneNode.h>
#include <OgreSubItem.h>
#include <OgreSubMesh2.h>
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
        const char *kDefaultMaterial = "Siren/Default";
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
        mFreeCamera.reset();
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
        // Roughly where you'd stand to look at a 1.7 m tall character placed at the origin.
        mCamera->setPosition( Ogre::Vector3( 0, 1.2f, 3.5f ) );
        mCamera->lookAt( Ogre::Vector3( 0, 0.9f, 0 ) );
        mCamera->setNearClipDistance( 0.1f );
        mCamera->setFarClipDistance( 1000.0f );
        mCamera->setAutoAspectRatio( true );

        // Compositor = Ogre-Next's description of how a frame is drawn. The basic workspace
        // clears the screen and renders every render queue (3D scene first, ImGui last).
        Ogre::CompositorManager2 *compositor = mRoot->getCompositorManager2();
        compositor->createBasicWorkspaceDef( kWorkspaceName, Ogre::ColourValue( 0.08f, 0.09f, 0.12f ) );
        compositor->addWorkspace( mSceneManager, mRenderWindow->getTexture(), mCamera, kWorkspaceName,
                                  true );

        initScene();
        if( mConfig.freeCamera )
            mFreeCamera = std::make_unique<FreeCamera>( mCamera );
    }

    namespace
    {
        // Each Hlms reads its shader templates from a main folder plus shared "library"
        // folders. getDefaultPaths() names them; we load them from Ogre-Next's media folder.
        template <typename THlms>
        THlms *createHlms()
        {
            const Ogre::String    mediaRoot = Ogre::String( SIREN_OGRE_MEDIA_DIR ) + "/";
            Ogre::ArchiveManager &archives = Ogre::ArchiveManager::getSingleton();

            Ogre::String       mainFolder;
            Ogre::StringVector libraryFolders;
            THlms::getDefaultPaths( mainFolder, libraryFolders );

            Ogre::Archive   *mainArchive = archives.load( mediaRoot + mainFolder, "FileSystem", true );
            Ogre::ArchiveVec libraryArchives;
            for( const Ogre::String &folder : libraryFolders )
                libraryArchives.push_back( archives.load( mediaRoot + folder, "FileSystem", true ) );

            return OGRE_NEW THlms( mainArchive, &libraryArchives );
        }
    }  // namespace

    void Engine::registerHlms()
    {
        // Hlms = Ogre-Next's material system. It builds shaders from template files that
        // ship with Ogre-Next (Samples/Media/Hlms).
        //   Unlit: flat colour/texture, no lighting. Used by ImGui.
        //   PBS:   physically based shading (metallic/roughness). Used by every 3D mesh.
        Ogre::HlmsManager *hlmsManager = mRoot->getHlmsManager();
        hlmsManager->registerHlms( createHlms<Ogre::HlmsUnlit>() );
        hlmsManager->registerHlms( createHlms<Ogre::HlmsPbs>() );
    }

    void Engine::initScene()
    {
        // Fallback material: plain light grey, non-metal, medium rough. Until imported
        // materials arrive (next PR), every mesh uses it, which also makes the lighting
        // easy to judge on its own.
        auto *pbs = static_cast<Ogre::HlmsPbs *>( mRoot->getHlmsManager()->getHlms( Ogre::HLMS_PBS ) );
        auto *material = static_cast<Ogre::HlmsPbsDatablock *>(
            pbs->createDatablock( kDefaultMaterial, kDefaultMaterial, Ogre::HlmsMacroblock(),
                                  Ogre::HlmsBlendblock(), Ogre::HlmsParamVec() ) );
        material->setWorkflow( Ogre::HlmsPbsDatablock::MetallicWorkflow );
        material->setDiffuse( Ogre::Vector3( 0.8f, 0.8f, 0.8f ) );
        material->setRoughness( 0.5f );
        material->setMetalness( 0.0f );

        // Sun: one directional light from the upper front left. PBR lights are in physical
        // units, and Ogre-Next's samples use a power of PI for a sunny-day look.
        Ogre::Light *sun = mSceneManager->createLight();
        Ogre::SceneNode *sunNode = mSceneManager->getRootSceneNode()->createChildSceneNode();
        sunNode->attachObject( sun );
        sun->setType( Ogre::Light::LT_DIRECTIONAL );
        sun->setPowerScale( Ogre::Math::PI );
        sun->setDirection( Ogre::Vector3( -1.0f, -1.0f, -1.0f ).normalisedCopy() );

        // Hemisphere ambient: a cool sky colour from above and a warm ground bounce from
        // below, so the parts the sun doesn't reach aren't pitch black.
        mSceneManager->setAmbientLight( Ogre::ColourValue( 0.3f, 0.5f, 0.7f ) * 0.1f,
                                        Ogre::ColourValue( 0.6f, 0.45f, 0.3f ) * 0.065f,
                                        -sun->getDirection() + Ogre::Vector3::UNIT_Y * 0.2f );
    }

    void Engine::addAssetFolder( const std::string &path )
    {
        // Ogre finds resources by file name through "resource groups". Each asset folder gets
        // its own group, because initialising a group is what parses its *.material.json
        // files, and a group is only initialised once: a folder added later to an already
        // initialised group would have its materials ignored. Meshes and textures are still
        // found by name across all groups (spawnMesh uses AUTODETECT).
        Ogre::ResourceGroupManager &resources = Ogre::ResourceGroupManager::getSingleton();
        const std::string group = "Siren/Assets/" + std::to_string( mAssetFolderCount++ );
        resources.createResourceGroup( group );
        resources.addResourceLocation( path, "FileSystem", group );
        // true = parse with the "C" locale, so 0.5 isn't read as 0 on PCs that use ',' for decimals.
        resources.initialiseResourceGroup( group, true );
        spdlog::info( "Asset folder added: {} (resource group {})", path, group );
    }

    void Engine::spawnMesh( const std::string &meshName, float x, float y, float z )
    {
        // An Item is Ogre-Next's drawable instance of a v2 mesh. The mesh data is loaded once
        // and shared; each Item adds a transform and per-instance material choices.
        // SCENE_DYNAMIC: the object may move. Static objects are cheaper, but nothing in M1
        // needs that yet.
        // bUseMeshMat = false: don't let Ogre look the materials up itself. It would log a
        // "Can't assign material" error for each one that isn't loaded; we pick them below.
        Ogre::Item *item = mSceneManager->createItem(
            meshName, Ogre::ResourceGroupManager::AUTODETECT_RESOURCE_GROUP_NAME, Ogre::SCENE_DYNAMIC,
            false );

        // Each submesh names a material. Use it if it's loaded, otherwise the fallback.
        Ogre::HlmsManager *hlmsManager = mRoot->getHlmsManager();
        size_t fallbackCount = 0;
        for( size_t i = 0; i < item->getNumSubItems(); ++i )
        {
            Ogre::SubItem *subItem = item->getSubItem( i );
            const Ogre::String &wanted = subItem->getSubMesh()->getMaterialName();
            Ogre::HlmsDatablock *material = hlmsManager->getDatablockNoDefault( wanted );
            if( !material )
            {
                material = hlmsManager->getDatablock( kDefaultMaterial );
                ++fallbackCount;
            }
            subItem->setDatablock( material );
        }

        Ogre::SceneNode *node = mSceneManager->getRootSceneNode( Ogre::SCENE_DYNAMIC )
                                    ->createChildSceneNode( Ogre::SCENE_DYNAMIC );
        node->attachObject( item );
        node->setPosition( x, y, z );

        spdlog::info( "Spawned {} ({} submeshes, {} using the fallback material)", meshName,
                      item->getNumSubItems(), fallbackCount );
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
            if( mFreeCamera )
                mFreeCamera->update( dt, mInput, mWindow );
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
            if( mFreeCamera )
            {
                const Ogre::Vector3 &p = mCamera->getPosition();
                ImGui::Separator();
                ImGui::Text( "Camera: %.2f %.2f %.2f   speed %.2f m/s", p.x, p.y, p.z, mFreeCamera->speed() );
                ImGui::TextDisabled( "Hold right mouse: look   WASD: move   Q/E: down/up" );
                ImGui::TextDisabled( "Shift: 4x faster   Wheel (while looking): speed" );
            }
        }
        ImGui::End();
    }
}  // namespace siren
