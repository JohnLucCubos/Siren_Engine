#pragma once

struct SDL_Window;

namespace Ogre
{
    class Camera;
}

namespace siren
{
    class Input;

    /// Debug "fly" camera, like the editor camera in Blender or Unreal:
    ///   hold right mouse  look around (cursor hidden while held)
    ///   W A S D           move forward / left / back / right
    ///   Q / E             move down / up
    ///   Shift             move 4x faster
    ///   mouse wheel       change the base speed
    /// It ignores the mouse and keys while ImGui is using them (e.g. typing in a text box).
    class FreeCamera
    {
    public:
        /// Starts looking wherever the camera currently looks.
        explicit FreeCamera( Ogre::Camera *camera );

        void update( float dt, const Input &input, SDL_Window *window );

        float speed() const { return mSpeed; }

    private:
        Ogre::Camera *mCamera;
        float         mYaw = 0.0f;    // radians, turn left/right around world up (Y)
        float         mPitch = 0.0f;  // radians, look up/down, kept within +-89 degrees
        float         mSpeed = 2.0f;  // metres per second, roughly a fast walk
        bool          mLooking = false;
    };
}  // namespace siren
