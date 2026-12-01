#pragma once

#include <SDL3/SDL.h>

#include <array>

namespace siren
{
    /// Keyboard, mouse and gamepad state for the current frame, built from SDL3 events.
    /// "Down" means held this frame; "Pressed" means it went down this frame.
    class Input
    {
    public:
        Input() = default;
        ~Input();
        Input( const Input & ) = delete;
        Input &operator=( const Input & ) = delete;

        /// Called by the engine once per frame, before events are polled.
        void beginFrame();
        /// Called by the engine for every SDL event.
        void handleEvent( const SDL_Event &event );

        bool isKeyDown( SDL_Scancode key ) const { return mKeys[key]; }
        bool wasKeyPressed( SDL_Scancode key ) const { return mKeys[key] && !mPrevKeys[key]; }

        bool  isMouseButtonDown( Uint8 button ) const;  ///< SDL_BUTTON_LEFT, ...
        float mouseDeltaX() const { return mMouseDeltaX; }
        float mouseDeltaY() const { return mMouseDeltaY; }
        /// Mouse wheel notches this frame: positive = away from you (scroll up).
        float mouseWheel() const { return mMouseWheel; }

        bool hasGamepad() const { return mGamepad != nullptr; }
        /// Stick and trigger axes in [-1, 1] (triggers in [0, 1]). 0 when no gamepad.
        float gamepadAxis( SDL_GamepadAxis axis ) const;
        bool  isGamepadButtonDown( SDL_GamepadButton button ) const;

    private:
        std::array<bool, SDL_SCANCODE_COUNT> mKeys{};
        std::array<bool, SDL_SCANCODE_COUNT> mPrevKeys{};
        Uint32                               mMouseButtons = 0;  ///< bit mask, SDL_BUTTON_MASK(n)
        float                                mMouseDeltaX = 0.0f;
        float                                mMouseDeltaY = 0.0f;
        float                                mMouseWheel = 0.0f;
        SDL_Gamepad                         *mGamepad = nullptr;  ///< first connected pad only
    };
}  // namespace siren
