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

// The original COSMAC VIP keypad was a 4x4 hex grid, so the left-hand block of
// a QWERTY keyboard stands in for it:
//
//     1 2 3 C        1 2 3 4
//     4 5 6 D   <--  Q W E R
//     7 8 9 E        A S D F
//     A 0 B F        Z X C V
void Renderer::SetKey(std::array<uint8_t,16>& keypad, SDL_Keycode key, bool pressed)
{
    switch(key)
    {
        case SDLK_1: keypad[0x1] = pressed; break;
        case SDLK_2: keypad[0x2] = pressed; break;
        case SDLK_3: keypad[0x3] = pressed; break;
        case SDLK_4: keypad[0xC] = pressed; break;

        case SDLK_q: keypad[0x4] = pressed; break;
        case SDLK_w: keypad[0x5] = pressed; break;
        case SDLK_e: keypad[0x6] = pressed; break;
        case SDLK_r: keypad[0xD] = pressed; break;

        case SDLK_a: keypad[0x7] = pressed; break;
        case SDLK_s: keypad[0x8] = pressed; break;
        case SDLK_d: keypad[0x9] = pressed; break;
        case SDLK_f: keypad[0xE] = pressed; break;

        case SDLK_z: keypad[0xA] = pressed; break;
        case SDLK_x: keypad[0x0] = pressed; break;
        case SDLK_c: keypad[0xB] = pressed; break;
        case SDLK_v: keypad[0xF] = pressed; break;

        default: break;
    }
}

bool Renderer::PollEvents(std::array<uint8_t,16>& keypad)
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
                // Auto-repeat re-sends KEYDOWN for a key that is already held;
                // writing the same 1 again is harmless.
                SetKey(keypad,event.key.keysym.sym,true);
                break;

            case SDL_KEYUP:
                SetKey(keypad,event.key.keysym.sym,false);
                break;

        }
    }

    return true;
}

void Renderer::Draw(const std::array<bool,64*32>& display)
{
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);

    SDL_SetRenderDrawColor(renderer,50, 255, 50, 255);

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