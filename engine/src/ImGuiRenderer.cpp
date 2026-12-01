#include "ImGuiRenderer.h"

#include <OgreHlmsManager.h>
#include <OgreHlmsUnlit.h>
#include <OgreHlmsUnlitDatablock.h>
#include <OgreId.h>
#include <OgreMovableObject.h>
#include <OgreRenderQueue.h>
#include <OgreRenderSystem.h>
#include <OgreRenderable.h>
#include <OgreRoot.h>
#include <OgreSceneManager.h>
#include <OgreSceneNode.h>
#include <OgreStagingTexture.h>
#include <OgreTextureBox.h>
#include <OgreTextureGpu.h>
#include <OgreTextureGpuManager.h>
#include <Vao/OgreIndexBufferPacked.h>
#include <Vao/OgreVaoManager.h>
#include <Vao/OgreVertexArrayObject.h>
#include <Vao/OgreVertexBufferPacked.h>

#include <imgui.h>

#include <algorithm>
#include <cstring>

namespace siren
{
    namespace
    {
        /// Our vertex format. ImGui gives 2D pixel positions; we store them already in
        /// normalised device coordinates (-1..1) so Ogre can draw them with no camera.
        struct Vertex
        {
            float  x, y, z;
            float  u, v;
            ImU32  colour;  // RGBA bytes, matches Ogre's VET_UBYTE4_NORM
        };
        static_assert( sizeof( Vertex ) == 24 );

        const char *kMaterialName = "Siren/ImGui";
        const char *kFontTextureName = "Siren/ImGuiFont";
    }  // namespace

    /// One ImGui draw command = one Ogre object that draws a slice of the shared buffers.
    /// It is both the MovableObject (something in the scene that gets culled and queued)
    /// and the Renderable (the thing with geometry + material that is actually drawn).
    class ImGuiRenderer::DrawCommand final : public Ogre::MovableObject, public Ogre::Renderable
    {
    public:
        explicit DrawCommand( Ogre::SceneManager *sceneManager ) :
            Ogre::MovableObject( Ogre::Id::generateNewId<Ogre::MovableObject>(),
                                 &sceneManager->_getEntityMemoryManager( Ogre::SCENE_DYNAMIC ),
                                 sceneManager, ImGuiRenderer::kRenderQueue )
        {
            setLocalAabb( Ogre::Aabb::BOX_INFINITE );  // never culled
            setCastShadows( false );
            // Vertices are already in -1..1 screen space: skip view and projection matrices.
            setUseIdentityProjection( true );
            setUseIdentityView( true );
            mRenderables.push_back( this );
        }

        /// Points this object at (new) shared buffers. Must be called before setDatablock,
        /// because Ogre reads the vertex layout when a material is assigned.
        void setVao( Ogre::VertexArrayObject *vao )
        {
            mVao = vao;
            mVaoPerLod[Ogre::VpNormal].clear();
            mVaoPerLod[Ogre::VpShadow].clear();
            if( vao )
            {
                mVaoPerLod[Ogre::VpNormal].push_back( vao );
                mVaoPerLod[Ogre::VpShadow].push_back( vao );
            }
        }
        Ogre::VertexArrayObject *vao() const { return mVao; }

        // Ogre::MovableObject
        const Ogre::String &getMovableType() const override
        {
            static const Ogre::String type = "SirenImGui";
            return type;
        }

        // Ogre::Renderable
        const Ogre::LightList &getLights() const override { return queryLights(); }
        void getRenderOperation( Ogre::v1::RenderOperation &, bool ) override
        {
            OGRE_EXCEPT( Ogre::Exception::ERR_NOT_IMPLEMENTED, "ImGui draws only use the v2 path",
                         "ImGuiRenderer::DrawCommand::getRenderOperation" );
        }
        void getWorldTransforms( Ogre::Matrix4 *xform ) const override
        {
            *xform = Ogre::Matrix4::IDENTITY;
        }
        bool getCastsShadows() const override { return false; }

    private:
        Ogre::VertexArrayObject *mVao = nullptr;
    };

    ImGuiRenderer::ImGuiRenderer( Ogre::Root *root, Ogre::SceneManager *sceneManager ) :
        mRoot( root ),
        mSceneManager( sceneManager ),
        mVaoManager( root->getRenderSystem()->getVaoManager() )
    {
        // Draw in submission order: ImGui relies on later commands covering earlier ones.
        Ogre::RenderQueue *queue = mSceneManager->getRenderQueue();
        queue->setRenderQueueMode( kRenderQueue, Ogre::RenderQueue::FAST );
        queue->setSortRenderQueue( kRenderQueue, Ogre::RenderQueue::DisableSort );

        ImGuiIO &io = ImGui::GetIO();
        io.BackendRendererName = "siren_ogre_next";
        // We add each command's VtxOffset ourselves, so large meshes (>64k vertices) work.
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;

        createFontTexture();
        createMaterial();
        createBuffers( 8192u, 16384u );
    }

    ImGuiRenderer::~ImGuiRenderer()
    {
        // Destroy in reverse order of dependencies: objects use the buffers and the material.
        destroyBuffers();  // also destroys each draw command's VAO
        for( auto &cmd : mDrawCommands )
        {
            Ogre::SceneNode *node = cmd->getParentSceneNode();
            node->detachObject( cmd.get() );
            mSceneManager->destroySceneNode( node );
        }
        mDrawCommands.clear();

        if( mDatablock )
            mRoot->getHlmsManager()->getHlms( Ogre::HLMS_UNLIT )->destroyDatablock( kMaterialName );
        if( mFontTexture )
            mRoot->getRenderSystem()->getTextureGpuManager()->destroyTexture( mFontTexture );
    }

    void ImGuiRenderer::createFontTexture()
    {
        ImGuiIO       &io = ImGui::GetIO();
        unsigned char *pixels = nullptr;
        int            width = 0;
        int            height = 0;
        io.Fonts->GetTexDataAsRGBA32( &pixels, &width, &height );

        Ogre::TextureGpuManager *textureManager = mRoot->getRenderSystem()->getTextureGpuManager();
        mFontTexture = textureManager->createTexture(
            kFontTextureName, Ogre::GpuPageOutStrategy::Discard, Ogre::TextureFlags::ManualTexture,
            Ogre::TextureTypes::Type2D );
        mFontTexture->setResolution( static_cast<Ogre::uint32>( width ),
                                     static_cast<Ogre::uint32>( height ) );
        mFontTexture->setPixelFormat( Ogre::PFG_RGBA8_UNORM );
        mFontTexture->setNumMipmaps( 1u );
        mFontTexture->scheduleTransitionTo( Ogre::GpuResidency::Resident );

        // GPU textures can't be written directly: copy into a staging texture, then upload.
        Ogre::StagingTexture *staging = textureManager->getStagingTexture(
            mFontTexture->getWidth(), mFontTexture->getHeight(), 1u, 1u, Ogre::PFG_RGBA8_UNORM );
        staging->startMapRegion();
        Ogre::TextureBox box = staging->mapRegion( mFontTexture->getWidth(),
                                                   mFontTexture->getHeight(), 1u, 1u,
                                                   Ogre::PFG_RGBA8_UNORM );
        const size_t rowBytes = static_cast<size_t>( width ) * 4u;
        for( Ogre::uint32 y = 0; y < box.height; ++y )
            std::memcpy( box.at( 0, y, 0 ), pixels + y * rowBytes, rowBytes );
        staging->stopMapRegion();
        staging->upload( box, mFontTexture, 0 );
        textureManager->removeStagingTexture( staging );

        // We only have one texture, so draw commands ignore ImGui's texture ids.
        io.Fonts->SetTexID( static_cast<ImTextureID>( 1 ) );
    }

    void ImGuiRenderer::createMaterial()
    {
        Ogre::HlmsMacroblock macroblock;
        macroblock.mDepthCheck = false;  // UI is always on top
        macroblock.mDepthWrite = false;
        macroblock.mCullMode = Ogre::CULL_NONE;

        Ogre::HlmsBlendblock blendblock;
        blendblock.setBlendType( Ogre::SBT_TRANSPARENT_ALPHA );

        auto *unlit =
            static_cast<Ogre::HlmsUnlit *>( mRoot->getHlmsManager()->getHlms( Ogre::HLMS_UNLIT ) );
        auto *datablock = static_cast<Ogre::HlmsUnlitDatablock *>( unlit->createDatablock(
            kMaterialName, kMaterialName, macroblock, blendblock, Ogre::HlmsParamVec() ) );
        datablock->setTexture( 0, mFontTexture );
        mDatablock = datablock;
    }

    void ImGuiRenderer::createBuffers( size_t numVertices, size_t numIndices )
    {
        const Ogre::VertexElement2Vec layout = {
            Ogre::VertexElement2( Ogre::VET_FLOAT3, Ogre::VES_POSITION ),
            Ogre::VertexElement2( Ogre::VET_FLOAT2, Ogre::VES_TEXTURE_COORDINATES ),
            Ogre::VertexElement2( Ogre::VET_UBYTE4_NORM, Ogre::VES_DIFFUSE ),
        };
        // BT_DYNAMIC_DEFAULT: rewritten by the CPU every frame. Ogre keeps one copy per
        // frame in flight internally, so we never overwrite data the GPU is still reading.
        mVertexBuffer = mVaoManager->createVertexBuffer( layout, numVertices,
                                                         Ogre::BT_DYNAMIC_DEFAULT, nullptr, false );
        mIndexBuffer = mVaoManager->createIndexBuffer( Ogre::IndexBufferPacked::IT_32BIT, numIndices,
                                                       Ogre::BT_DYNAMIC_DEFAULT, nullptr, false );
        mVertexCapacity = numVertices;
        mIndexCapacity = numIndices;

        // Existing draw commands need new VAOs that point at the new buffers.
        for( auto &cmd : mDrawCommands )
        {
            cmd->setVao( createVao() );
            cmd->setDatablock( mDatablock );
        }
    }

    Ogre::VertexArrayObject *ImGuiRenderer::createVao()
    {
        // Every draw command gets its own VAO (so it can have its own index range),
        // but they all share the same two buffers.
        Ogre::VertexBufferPackedVec vertexBuffers;
        vertexBuffers.push_back( mVertexBuffer );
        return mVaoManager->createVertexArrayObject( vertexBuffers, mIndexBuffer,
                                                     Ogre::OT_TRIANGLE_LIST );
    }

    void ImGuiRenderer::destroyBuffers()
    {
        for( auto &cmd : mDrawCommands )
        {
            if( cmd->vao() )
                mVaoManager->destroyVertexArrayObject( cmd->vao() );
            cmd->setVao( nullptr );
        }
        if( mVertexBuffer )
            mVaoManager->destroyVertexBuffer( mVertexBuffer );
        if( mIndexBuffer )
            mVaoManager->destroyIndexBuffer( mIndexBuffer );
        mVertexBuffer = nullptr;
        mIndexBuffer = nullptr;
    }

    void ImGuiRenderer::ensureCapacity( size_t numVertices, size_t numIndices )
    {
        if( numVertices <= mVertexCapacity && numIndices <= mIndexCapacity )
            return;
        // Grow with headroom so we don't reallocate every frame while a window opens.
        const size_t newVertices = std::max( mVertexCapacity, numVertices + numVertices / 2u );
        const size_t newIndices = std::max( mIndexCapacity, numIndices + numIndices / 2u );
        destroyBuffers();
        createBuffers( newVertices, newIndices );
    }

    ImGuiRenderer::DrawCommand *ImGuiRenderer::getDrawCommand( size_t index )
    {
        while( mDrawCommands.size() <= index )
        {
            auto cmd = std::make_unique<DrawCommand>( mSceneManager );
            cmd->setVao( createVao() );
            cmd->setDatablock( mDatablock );
            mSceneManager->getRootSceneNode( Ogre::SCENE_DYNAMIC )
                ->createChildSceneNode( Ogre::SCENE_DYNAMIC )
                ->attachObject( cmd.get() );
            mDrawCommands.push_back( std::move( cmd ) );
        }
        return mDrawCommands[index].get();
    }

    void ImGuiRenderer::update( const ImDrawData *drawData )
    {
        size_t usedCommands = 0;

        if( drawData && drawData->TotalVtxCount > 0 && drawData->DisplaySize.x > 0.0f &&
            drawData->DisplaySize.y > 0.0f )
        {
            ensureCapacity( static_cast<size_t>( drawData->TotalVtxCount ),
                            static_cast<size_t>( drawData->TotalIdxCount ) );

            auto *vertices = static_cast<Vertex *>(
                mVertexBuffer->map( 0, static_cast<size_t>( drawData->TotalVtxCount ) ) );
            auto *indices = static_cast<Ogre::uint32 *>(
                mIndexBuffer->map( 0, static_cast<size_t>( drawData->TotalIdxCount ) ) );

            // Pixel position -> -1..1. Y is flipped: ImGui's y goes down, NDC's y goes up.
            const float left = drawData->DisplayPos.x;
            const float top = drawData->DisplayPos.y;
            const float scaleX = 2.0f / drawData->DisplaySize.x;
            const float scaleY = 2.0f / drawData->DisplaySize.y;

            Ogre::uint32 vertexBase = 0;  // where this list's vertices start in our buffer
            Ogre::uint32 indexBase = 0;   // where this list's indices start in our buffer

            for( const ImDrawList *list : drawData->CmdLists )
            {
                for( const ImDrawVert &src : list->VtxBuffer )
                {
                    *vertices++ = Vertex{ ( src.pos.x - left ) * scaleX - 1.0f,
                                          1.0f - ( src.pos.y - top ) * scaleY,
                                          0.0f,
                                          src.uv.x,
                                          src.uv.y,
                                          src.col };
                }

                for( const ImDrawCmd &cmd : list->CmdBuffer )
                {
                    if( cmd.UserCallback )
                        continue;  // not supported yet (we don't use any)

                    // ImGui indices are relative to the list (+ VtxOffset); ours are global.
                    const Ogre::uint32 offset = vertexBase + cmd.VtxOffset;
                    for( unsigned i = 0; i < cmd.ElemCount; ++i )
                        indices[indexBase + cmd.IdxOffset + i] =
                            offset + list->IdxBuffer[static_cast<int>( cmd.IdxOffset + i )];

                    DrawCommand *drawCommand = getDrawCommand( usedCommands++ );
                    drawCommand->vao()->setPrimitiveRange( indexBase + cmd.IdxOffset, cmd.ElemCount );
                    drawCommand->setVisible( true );
                }

                vertexBase += static_cast<Ogre::uint32>( list->VtxBuffer.Size );
                indexBase += static_cast<Ogre::uint32>( list->IdxBuffer.Size );
            }

            mVertexBuffer->unmap( Ogre::UO_UNMAP_ALL );
            mIndexBuffer->unmap( Ogre::UO_UNMAP_ALL );
        }

        // Hide pooled objects that this frame didn't use.
        for( size_t i = usedCommands; i < mDrawCommands.size(); ++i )
            mDrawCommands[i]->setVisible( false );
    }
}  // namespace siren
