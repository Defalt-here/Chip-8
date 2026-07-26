#pragma once

#include <SDL2/SDL.h>
#include <atomic>

// The CHIP-8 has exactly one sound: a fixed tone that plays for as long as the
// sound timer is non-zero. There is no pitch or volume control, so all this has
// to do is gate a square wave on and off.
class Audio
{
public:

    Audio();
    ~Audio();

    // Turns the tone on or off. Cheap enough to call every frame with the same
    // value, which is exactly how the main loop uses it.
    void SetPlaying(bool playing);

private:

    // SDL pulls samples from a helper thread, so this trampoline is the only
    // place the audio thread enters the class.
    static void FeedCallback(void* userdata, uint8_t* stream, int len);
    void Feed(float* stream, int samples);

    SDL_AudioDeviceID device = 0;

    // Written by the main thread, read by the audio thread.
    std::atomic<bool> gate{false};

    // Touched by the audio thread only.
    double phase = 0.0;
    float amplitude = 0.0f;
};
