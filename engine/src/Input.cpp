#include "siren/Input.h"

#include <spdlog/spdlog.h>

#include <algorithm>

namespace siren
{
    Input::~Input()
    {
        if( mGamepad )
            SDL_CloseGamepad( mGamepad );
    }

    void Input::beginFrame()
    {
        mPrevKeys = mKeys;
        mMouseDeltaX = 0.0f;
        mMouseDeltaY = 0.0f;
        mMouseWheel = 0.0f;
    }

    void Input::handleEvent( const SDL_Event &event )
    {
        switch( event.type )
        {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if( event.key.scancode < SDL_SCANCODE_COUNT )
                mKeys[event.key.scancode] = event.key.down;
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            mMouseButtons |= SDL_BUTTON_MASK( event.button.button );
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            mMouseButtons &= ~SDL_BUTTON_MASK( event.button.button );
            break;
        case SDL_EVENT_MOUSE_MOTION:
            mMouseDeltaX += event.motion.xrel;
            mMouseDeltaY += event.motion.yrel;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            mMouseWheel += event.wheel.y;
            break;

        case SDL_EVENT_GAMEPAD_ADDED:
            if( !mGamepad )
            {
                mGamepad = SDL_OpenGamepad( event.gdevice.which );
                if( mGamepad )
                    spdlog::info( "Gamepad connected: {}", SDL_GetGamepadName( mGamepad ) );
            }
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if( mGamepad && SDL_GetGamepadID( mGamepad ) == event.gdevice.which )
            {
                spdlog::info( "Gamepad disconnected" );
                SDL_CloseGamepad( mGamepad );
                mGamepad = nullptr;
            }
            break;

        default:
            break;
        }
    }

    bool Input::isMouseButtonDown( Uint8 button ) const
    {
        return ( mMouseButtons & SDL_BUTTON_MASK( button ) ) != 0;
    }

    float Input::gamepadAxis( SDL_GamepadAxis axis ) const
    {
        if( !mGamepad )
            return 0.0f;
        const float value = static_cast<float>( SDL_GetGamepadAxis( mGamepad, axis ) ) / 32767.0f;
        return std::clamp( value, -1.0f, 1.0f );
    }

    bool Input::isGamepadButtonDown( SDL_GamepadButton button ) const
    {
        return mGamepad && SDL_GetGamepadButton( mGamepad, button );
    }
}  // namespace siren
