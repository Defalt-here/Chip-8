#include "cpu.hpp"
#include "renderer.hpp"
int main()
{
    CPU cpu;
    Renderer renderer;
    cpu.RunUntilEnd();
    cpu.LoadROM("roms/IBM.ch8");

    while(renderer.PollEvents())
    {
        cpu.Clock();
        renderer.Draw(cpu.display);
    }

    return 0;
}