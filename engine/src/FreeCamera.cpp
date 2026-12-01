#include "FreeCamera.h"

#include "siren/Input.h"

#include <OgreCamera.h>
#include <OgreMath.h>
#include <OgreQuaternion.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace siren
{
    namespace
    {
        constexpr float kMouseSensitivity = 0.003f;  // radians per pixel of mouse movement
        constexpr float kMaxPitch = 1.553f;          // 89 degrees: never straight up/down, where yaw breaks
        constexpr float kFastMultiplier = 4.0f;
    }  // namespace

    FreeCamera::FreeCamera( Ogre::Camera *camera ) : mCamera( camera )
    {
        // Recover yaw and pitch from the current view direction, so taking control
        // doesn't make the view jump. Ogre cameras look down their local -Z axis.
        const Ogre::Vector3 dir = camera->getDirection();
        mYaw = std::atan2( -dir.x, -dir.z );
        mPitch = std::asin( std::clamp( dir.y, -1.0f, 1.0f ) );
    }

    void FreeCamera::update( float dt, const Input &input, SDL_Window *window )
    {
        const ImGuiIO &io = ImGui::GetIO();

        // Look: only start when the click wasn't on an ImGui window. Relative mouse mode
        // hides the cursor and reports raw movement, so you can keep turning past the
        // edge of the screen.
        const bool rightHeld = input.isMouseButtonDown( SDL_BUTTON_RIGHT );
        if( rightHeld && !mLooking && !io.WantCaptureMouse )
        {
            mLooking = true;
            SDL_SetWindowRelativeMouseMode( window, true );
        }
        else if( !rightHeld && mLooking )
        {
            mLooking = false;
            SDL_SetWindowRelativeMouseMode( window, false );
        }

        if( mLooking )
        {
            mYaw -= input.mouseDeltaX() * kMouseSensitivity;
            mPitch -= input.mouseDeltaY() * kMouseSensitivity;
            mPitch = std::clamp( mPitch, -kMaxPitch, kMaxPitch );

            // Speed: each wheel notch changes it by 20%, so it works for both a room and a level.
            if( input.mouseWheel() != 0.0f )
                mSpeed = std::clamp( mSpeed * std::pow( 1.2f, input.mouseWheel() ), 0.25f, 200.0f );
        }

        // Yaw around world up first, then pitch around the camera's own right axis.
        // Keeping yaw and pitch as two angles (instead of rotating the camera a little
        // every frame) means the horizon never tilts.
        const Ogre::Quaternion orientation =
            Ogre::Quaternion( Ogre::Radian( mYaw ), Ogre::Vector3::UNIT_Y ) *
            Ogre::Quaternion( Ogre::Radian( mPitch ), Ogre::Vector3::UNIT_X );
        mCamera->setOrientation( orientation );

        if( io.WantCaptureKeyboard && !mLooking )
            return;  // typing in ImGui: don't fly around

        Ogre::Vector3 move = Ogre::Vector3::ZERO;  // in camera space: -Z forward, +X right, +Y up
        if( input.isKeyDown( SDL_SCANCODE_W ) ) move.z -= 1.0f;
        if( input.isKeyDown( SDL_SCANCODE_S ) ) move.z += 1.0f;
        if( input.isKeyDown( SDL_SCANCODE_A ) ) move.x -= 1.0f;
        if( input.isKeyDown( SDL_SCANCODE_D ) ) move.x += 1.0f;
        if( input.isKeyDown( SDL_SCANCODE_Q ) ) move.y -= 1.0f;
        if( input.isKeyDown( SDL_SCANCODE_E ) ) move.y += 1.0f;
        if( move.isZeroLength() )
            return;

        move.normalise();  // diagonal movement isn't faster than straight
        float speed = mSpeed;
        if( input.isKeyDown( SDL_SCANCODE_LSHIFT ) || input.isKeyDown( SDL_SCANCODE_RSHIFT ) )
            speed *= kFastMultiplier;

        // Forward/right follow where you look (including up/down); Q/E stay world up/down,
        // which feels more natural than the camera's tilted "up".
        const Ogre::Vector3 horizontal = orientation * Ogre::Vector3( move.x, 0.0f, move.z );
        const Ogre::Vector3 vertical( 0.0f, move.y, 0.0f );
        mCamera->setPosition( mCamera->getPosition() + ( horizontal + vertical ) * speed * dt );
    }
}  // namespace siren
