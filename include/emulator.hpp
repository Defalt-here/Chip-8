#pragma once

#include "audio.hpp"
#include "cpu.hpp"
#include "renderer.hpp"

#include <string>

// Owns the machine and drives it in real time. The CPU steps at roughly 700
// instructions per second while the timers, the buzzer and the display all run
// on the hardware 60 Hz tick, and the two rates are kept independent of however
// fast this process happens to spin.
class Emulator
{
public:

    Emulator();

    bool LoadROM(const std::string& path);

    // Runs until the user closes the window or presses Escape.
    void Run();

private:

    // Each returns after consuming `delta` seconds of work at its own fixed
    // rate; StepTimers reports whether a 60 Hz tick actually elapsed.
    void StepCPU(double delta);
    bool StepTimers(double delta);

    void WaitForNextTick() const;

    CPU cpu;
    Renderer renderer;

    // Declared after the renderer so it is destroyed first: ~Renderer calls
    // SDL_Quit(), which would pull the device out from under the audio thread
    // if the two were the other way round.
    Audio audio;

    // Leftover fractions of a period carry across iterations so neither rate
    // drifts down to the loop's own frequency.
    double cpuAccumulator = 0.0;
    double timerAccumulator = 0.0;
};
