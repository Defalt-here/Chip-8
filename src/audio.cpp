#include "audio.hpp"

#include <cstdio>

namespace
{
    constexpr int SAMPLE_RATE = 44100;
    constexpr int BUFFER_SAMPLES = 512;   // ~12 ms of latency, well under a frame.

    // The VIP's buzzer was a plain square wave somewhere in the middle of the
    // register; 440 Hz is the usual choice and is easy on the ears.
    constexpr double TONE_HZ = 440.0;

    // A full-scale square wave is unpleasantly loud, so keep well below 1.0.
    constexpr float VOLUME = 0.15f;

    // Slamming the amplitude from 0 to VOLUME in a single sample produces an
    // audible click on every beep. Ramping over ~3 ms is short enough to still
    // feel instant but long enough for the step to disappear.
    constexpr float RAMP_STEP = VOLUME / (0.003f * SAMPLE_RATE);
}

Audio::Audio()
{
    // Renderer already brought SDL up for video; this only adds the audio
    // subsystem to whatever is running.
    if(SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
    {
        std::fprintf(stderr,"audio disabled: %s\n",SDL_GetError());
        return;
    }

    SDL_AudioSpec want{};

    want.freq     = SAMPLE_RATE;
    want.format   = AUDIO_F32SYS;
    want.channels = 1;
    want.samples  = BUFFER_SAMPLES;
    want.callback = &Audio::FeedCallback;
    want.userdata = this;

    SDL_AudioSpec have{};

    // Passing 0 for the allowed-changes mask makes SDL convert behind our back
    // if the hardware disagrees, so `have` always matches what we asked for and
    // the constants above stay valid.
    device = SDL_OpenAudioDevice(nullptr,0,&want,&have,0);

    if(device == 0)
    {
        std::fprintf(stderr,"audio disabled: %s\n",SDL_GetError());
        return;
    }

    // Leave the device running for the whole session and gate with `amplitude`
    // instead. Pausing would cut the ramp off mid-way and click.
    SDL_PauseAudioDevice(device,0);
}

Audio::~Audio()
{
    if(device != 0)
        SDL_CloseAudioDevice(device);

    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Audio::SetPlaying(bool playing)
{
    gate.store(playing,std::memory_order_relaxed);
}

void Audio::FeedCallback(void* userdata,uint8_t* stream,int len)
{
    static_cast<Audio*>(userdata)->Feed(reinterpret_cast<float*>(stream),
                                        len / static_cast<int>(sizeof(float)));
}

void Audio::Feed(float* stream,int samples)
{
    const float target = gate.load(std::memory_order_relaxed) ? VOLUME : 0.0f;

    for(int i=0;i<samples;i++)
    {
        if(amplitude < target)
            amplitude = (amplitude + RAMP_STEP > target) ? target : amplitude + RAMP_STEP;
        else if(amplitude > target)
            amplitude = (amplitude - RAMP_STEP < target) ? target : amplitude - RAMP_STEP;

        stream[i] = (phase < 0.5) ? amplitude : -amplitude;

        phase += TONE_HZ / SAMPLE_RATE;

        if(phase >= 1.0)
            phase -= 1.0;
    }
}
