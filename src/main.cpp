#include "emulator.hpp"

#include <cstdio>

// Usage: chip8 [rom]
int main(int argc, char** argv)
{
    const char* rom = (argc > 1) ? argv[1] : "roms/AstroDodge.ch8";

    Emulator emulator;

    if (!emulator.LoadROM(rom))
    {
        std::fprintf(stderr, "could not load ROM: %s\n", rom);
        return 1;
    }

    emulator.Run();

    return 0;
}
