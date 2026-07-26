#include "emulator.hpp"

#include <algorithm>
#include <chrono>
#include <thread>

using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;

namespace
{
    // The delay and sound timers are hardware driven: they always count down at
    // exactly 60 Hz regardless of how fast instructions are being executed, and
    // the display is refreshed at the same rate. The interpreter itself had no
    // fixed instruction rate, but ~700 per second is the accepted figure for the
    // original COSMAC VIP.
    constexpr double CPU_HZ = 700.0;
    constexpr double TIMER_HZ = 60.0;
    constexpr double CPU_PERIOD = 1.0 / CPU_HZ;
    constexpr double TIMER_PERIOD = 1.0 / TIMER_HZ;

    // If the process stalls (debugger breakpoint, window being dragged, machine
    // going to sleep) clamp the elapsed time instead of running thousands of
    // catch-up cycles in one burst.
    constexpr double MAX_DELTA = 0.25;
}

Emulator::Emulator()
{
    cpu.Reset();
}

bool Emulator::LoadROM(const std::string& path)
{
    return cpu.LoadROM(path);
}

void Emulator::StepCPU(double delta)
{
    cpuAccumulator += delta;

    // Run whole instructions only, keeping the leftover fraction of a cycle in
    // the accumulator so the average rate stays at CPU_HZ.
    while (cpuAccumulator >= CPU_PERIOD)
    {
        cpu.Clock();
        cpuAccumulator -= CPU_PERIOD;
    }
}

bool Emulator::StepTimers(double delta)
{
    timerAccumulator += delta;

    bool ticked = false;

    // Subtract the period rather than resetting to zero: the remainder carries
    // into the next tick, so the timers stay locked to 60 Hz. The loop also lets
    // them catch up if a frame ran long.
    while (timerAccumulator >= TIMER_PERIOD)
    {
        cpu.UpdateTimers();
        timerAccumulator -= TIMER_PERIOD;
        ticked = true;
    }

    return ticked;
}

void Emulator::WaitForNextTick() const
{
    // Sleep until the next instruction or timer tick is actually due instead of
    // busy-spinning a core. Oversleeping is harmless: the accumulators absorb it
    // on the following iteration.
    double untilNext = std::min(CPU_PERIOD - cpuAccumulator,
                                TIMER_PERIOD - timerAccumulator);

    if (untilNext > 0.0)
        std::this_thread::sleep_for(Seconds(untilNext));
}

void Emulator::Run()
{
    auto previous = Clock::now();

    while (renderer.PollEvents(cpu.keypad))
    {
        auto now = Clock::now();
        double delta = std::min(Seconds(now - previous).count(), MAX_DELTA);
        previous = now;

        StepCPU(delta);

        bool frameDue = StepTimers(delta);

        // The buzzer sounds for exactly as long as the sound timer is non-zero.
        // Gating it here rather than inside UpdateTimers() keeps the CPU free of
        // any dependency on the host's audio.
        audio.SetPlaying(cpu.soundTimer > 0);

        // The display is refreshed on the same 60 Hz tick as the timers.
        if (frameDue)
            renderer.Draw(cpu.display);

        WaitForNextTick();
    }
}
