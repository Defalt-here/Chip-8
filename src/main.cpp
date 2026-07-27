#include "RemoteConsole.hpp"
#include "emulator.hpp"

#include <cstdio>
#include <cstring>
#include <iostream>

// Usage: chip8 [rom] [port]
//
//   chip8 game.ch8                 desktop emulator; the CPU runs here
//   chip8 game.ch8 auto            find the console and let it run the CPU
//   chip8 game.ch8 /dev/ttyUSB1    same, but skip the search
//
// "auto" is the one to prefer when the board moves between machines: the port
// name is a property of the PC, not of the console.
int main(int argc, char** argv)
{
    const char* rom  = (argc > 1) ? argv[1] : "roms/AstroDodge.ch8";
    const char* port = (argc > 2) ? argv[2] : nullptr;

    if (port != nullptr)
    {
        const bool search = std::strcmp(port, "auto") == 0;

        RemoteConsole console;

        if (search)
            std::cout << "Searching for the console...\n";

        const bool connected = search ? console.ConnectAuto()
                                      : console.Connect(port);

        if (!connected)
        {
            std::fprintf(stderr,
                         "No console found%s%s. Is it plugged in and flashed?\n",
                         search ? "" : " on ",
                         search ? "" : port);
            return 1;
        }

        if (!console.SendROM(rom))
        {
            std::fprintf(stderr, "could not send ROM: %s\n", rom);
            return 1;
        }

        std::cout << "Console on " << console.Port() << " -- running " << rom << ".\n";

        console.Run();

        return 0;
    }

    Emulator emulator;

    if (!emulator.LoadROM(rom))
    {
        std::fprintf(stderr, "could not load ROM: %s\n", rom);
        return 1;
    }

    emulator.Run();

    return 0;
}
