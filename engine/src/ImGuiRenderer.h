#pragma once

#include <OgrePrerequisites.h>

#include <memory>
#include <vector>

struct ImDrawData;

namespace Ogre
{
    class HlmsDatablock;
    class TextureGpu;
    class VertexBufferPacked;
    class IndexBufferPacked;
    class VertexArrayObject;
}  // namespace Ogre

namespace siren
{
    /// Draws Dear ImGui with Ogre-Next.
    ///
    /// Ogre-Next has no official ImGui backend, so this one uses plain Ogre-Next objects:
    /// - ImGui's font atlas becomes an Ogre texture on one HlmsUnlit (unlit, alpha blended) material.
    /// - Every frame, all ImGui vertices/indices are copied into one shared dynamic vertex and
    ///   index buffer, already converted to screen space (-1..1), so no camera matrix is needed.
    /// - Each ImGui draw command becomes one Ogre renderable that draws its slice of those
    ///   buffers. They live in their own render queue, drawn last, unsorted, so ImGui's order holds.
    ///
    /// Known M0 limitation: clip rectangles (scissor) are ignored, so text can spill out of a
    /// scrolled ImGui window. Fine for debug panels; to be fixed when we need it.
    class ImGuiRenderer
    {
    public:
        ImGuiRenderer( Ogre::Root *root, Ogre::SceneManager *sceneManager );
        ~ImGuiRenderer();
        ImGuiRenderer( const ImGuiRenderer & ) = delete;
        ImGuiRenderer &operator=( const ImGuiRenderer & ) = delete;

        /// Uploads this frame's ImGui geometry. Call after ImGui::Render(), before Ogre renders.
        void update( const ImDrawData *drawData );

        /// The render queue ImGui is drawn in (after the 3D scene).
        static constexpr Ogre::uint8 kRenderQueue = 200u;

    private:
        class DrawCommand;

        void createFontTexture();
        void createMaterial();
        void ensureCapacity( size_t numVertices, size_t numIndices );
        void createBuffers( size_t numVertices, size_t numIndices );
        void destroyBuffers();
        Ogre::VertexArrayObject *createVao();
        DrawCommand *getDrawCommand( size_t index );

        Ogre::Root          *mRoot;
        Ogre::SceneManager  *mSceneManager;
        Ogre::VaoManager    *mVaoManager;
        Ogre::TextureGpu    *mFontTexture = nullptr;
        Ogre::HlmsDatablock *mDatablock = nullptr;

        Ogre::VertexBufferPacked *mVertexBuffer = nullptr;
        Ogre::IndexBufferPacked  *mIndexBuffer = nullptr;
        size_t                    mVertexCapacity = 0;
        size_t                    mIndexCapacity = 0;

        /// Pool of renderables, one per ImGui draw command. Grows as needed, never shrinks.
        std::vector<std::unique_ptr<DrawCommand>> mDrawCommands;
    };
}  // namespace siren
