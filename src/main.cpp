#include "cpu.hpp"
#include "renderer.hpp"
int main()
{
    CPU cpu;
    Renderer renderer;
    cpu.Reset();
    cpu.LoadTestProgram({

        0x60, 0x0A, // V0 = A (10)

        0xF0, 0x29, // I = sprite address for digit A

        0x61, 0x05, // V1 = 5 (x coordinate)

        0x62, 0x05, // V2 = 5 (y coordinate)

        0xD1, 0x25, // Draw 5-byte sprite at (V1, V2)

        0x00, 0x00 // Stop (your testing sentinel)
    });
    // cpu.LoadROM("roms/IBM.ch8");
    while (renderer.PollEvents(cpu.keypad))
    {
        cpu.Clock();
        renderer.Draw(cpu.display);
    }

    return 0;
}