# sandbox

Smallest app that runs `Siren::Engine`. It opens a window, shows the engine's debug panel and an "Input test" panel that echoes WASD, mouse buttons and the gamepad's left stick and A button. Use it to check M0 works on your machine.

The post-build step copies the SDL3, Ogre-Next and Vulkan plugin DLLs next to `siren_sandbox.exe`.
