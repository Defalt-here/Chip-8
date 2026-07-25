#include "renderer.hpp"

Renderer::Renderer()
{
    SDL_Init(SDL_INIT_VIDEO);

    window = SDL_CreateWindow(
        "CHIP-8",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        64*16,
        32*16,
        0
    );

    renderer = SDL_CreateRenderer(window,-1,SDL_RENDERER_ACCELERATED);
}

Renderer::~Renderer()
{
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);

    SDL_Quit();
}

bool Renderer::PollEvents()
{
    SDL_Event event;

    while(SDL_PollEvent(&event))
    {
        switch(event.type)
        {
            // Raised by every backend (Wayland xdg-toplevel close, X11
            // WM_DELETE_WINDOW, macOS, Windows) when the WM asks us to go away.
            case SDL_QUIT:
                return false;

            case SDL_WINDOWEVENT:
                if(event.window.event == SDL_WINDOWEVENT_CLOSE &&
                   event.window.windowID == SDL_GetWindowID(window))
                {
                    return false;
                }
                break;

            case SDL_KEYDOWN:
                if(event.key.keysym.sym == SDLK_ESCAPE)
                {
                    return false;
                }
                break;
        }
    }

    return true;
}

void Renderer::Draw(const std::array<bool,64*32>& display)
{
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);

    SDL_SetRenderDrawColor(renderer,255,255,255,255);

    for(int y=0;y<32;y++)
    {
        for(int x=0;x<64;x++)
        {
            if(display[y*64+x])
            {
                SDL_Rect pixel;

                pixel.x = x*16;
                pixel.y = y*16;
                pixel.w = 16;
                pixel.h = 16;

                SDL_RenderFillRect(renderer,&pixel);
            }
        }
    }

    SDL_RenderPresent(renderer);
}