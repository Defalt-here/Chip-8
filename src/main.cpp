#include "audio.hpp"
#include "cpu.hpp"
#include "renderer.hpp"
#include <algorithm>
#include <chrono>
#include <thread>

using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

// CHIP-8 timing. The delay and sound timers are hardware driven: they always
// count down at exactly 60 Hz regardless of how fast instructions are being
// executed, and the display is refreshed at the same rate. The interpreter
// itself had no fixed instruction rate, but ~700 instructions per second is the
// accepted figure for the original COSMAC VIP.
constexpr double CPU_HZ = 700.0;
constexpr double TIMER_HZ = 60.0;
constexpr double CPU_PERIOD = 1.0 / CPU_HZ;
constexpr double TIMER_PERIOD = 1.0 / TIMER_HZ;

// If the process stalls (debugger breakpoint, window being dragged, machine
// going to sleep) we clamp the elapsed time instead of running thousands of
// catch-up cycles in one burst.
constexpr double MAX_DELTA = 0.25;

int main()
{
    CPU cpu;
    Renderer renderer;

    // Declared after the renderer so it is destroyed first: the renderer's
    // destructor calls SDL_Quit(), which would pull the audio device out from
    // under us the other way round.
    Audio audio;

    cpu.Reset();
    cpu.LoadROM("roms/Pong.ch8");

    auto previous = Clock::now();
    double cpuAccumulator = 0.0;
    double timerAccumulator = 0.0;

    while (renderer.PollEvents(cpu.keypad))
    {
        auto now = Clock::now();
        double delta = std::min(Seconds(now - previous).count(), MAX_DELTA);
        previous = now;

        cpuAccumulator += delta;
        timerAccumulator += delta;

        // Run whole instructions only, keeping the leftover fraction of a cycle
        // in the accumulator so the average rate stays at CPU_HZ.
        while (cpuAccumulator >= CPU_PERIOD)
        {
            cpu.Clock();
            cpuAccumulator -= CPU_PERIOD;
        }

        // Subtract the period rather than resetting to zero: the remainder
        // carries into the next tick, so the timers stay locked to 60 Hz
        // instead of drifting down to whatever rate this loop happens to spin
        // at. The `while` also lets them catch up if a frame ran long.
        bool frameDue = false;

        while (timerAccumulator >= TIMER_PERIOD)
        {
            cpu.UpdateTimers();
            timerAccumulator -= TIMER_PERIOD;
            frameDue = true;
        }

        // The buzzer sounds for exactly as long as the sound timer is
        // non-zero. Gating it here rather than inside UpdateTimers() keeps the
        // CPU free of any dependency on the host's audio.
        audio.SetPlaying(cpu.soundTimer > 0);

        // The display is refreshed on the same 60 Hz tick as the timers.
        if (frameDue)
            renderer.Draw(cpu.display);

        // Sleep until the next instruction or timer tick is actually due
        // instead of busy-spinning a core. Oversleeping is harmless: the
        // accumulators absorb it on the following iteration.
        double untilNext = std::min(CPU_PERIOD - cpuAccumulator,
                                    TIMER_PERIOD - timerAccumulator);

        if (untilNext > 0.0)
            std::this_thread::sleep_for(Seconds(untilNext));
    }

    return 0;
}
