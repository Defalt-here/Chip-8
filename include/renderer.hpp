#pragma once

#include <SDL2/SDL.h>
#include <array>

class Renderer
{
public:

    Renderer();
    ~Renderer();

    void Draw(const std::array<bool,64*32>& framebuffer);

    // Drains the event queue. Returns false once the user has asked to quit.
    bool PollEvents();

private:

    SDL_Window* window;
    SDL_Renderer* renderer;
};