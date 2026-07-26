#pragma once

#include <SDL2/SDL.h>
#include <array>
#include <cstdint>

class Renderer
{
public:

    Renderer();
    ~Renderer();

    void Draw(const std::array<bool,64*32>& framebuffer);

    // Drains the event queue, mirroring the state of the 16 CHIP-8 keys into
    // `keypad`. Returns false once the user has asked to quit.
    bool PollEvents(std::array<uint8_t,16>& keypad);

private:

    // Maps a host keycode onto the CHIP-8 hex keypad. Unmapped keys are ignored.
    static void SetKey(std::array<uint8_t,16>& keypad, SDL_Keycode key, bool pressed);

    SDL_Window* window;
    SDL_Renderer* renderer;
};