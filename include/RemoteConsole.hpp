#pragma once

#include "ConsoleLink.hpp"
#include "audio.hpp"
#include "protocol.hpp"
#include "renderer.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>

// Front end for an ESP32 that is running the interpreter itself. This process
// contributes no emulation at all: it ships key state out and draws whatever
// framebuffers come back.
//
// That asymmetry is deliberate. Because nothing is emulated locally, a link
// that stops working freezes the picture instead of being papered over by a
// local CPU quietly carrying on.
class RemoteConsole
{
public:

    // Opens a known port and completes the HELLO exchange.
    bool Connect(const char* port, unsigned baud = ConsoleLink::DEFAULT_BAUD);

    // Tries every serial device until one answers the handshake. This is what
    // makes the board portable between machines: the console identifies itself
    // by replying, so nobody has to know what the port is called here.
    bool ConnectAuto(unsigned baud = ConsoleLink::DEFAULT_BAUD);

    const std::string& Port() const { return port; }

    // Ships a ROM to the console, which resets and begins running it.
    bool SendROM(const std::string& path);

    // Runs until the user closes the window or presses Escape.
    void Run();

private:

    // Sent only on change; a held key would otherwise re-transmit every
    // iteration and compete with the framebuffer for the link.
    void SendKeypad(const std::array<uint8_t,16>& keys);

    // Drains every packet already buffered, without ever waiting for one.
    // Returns false if the console has gone away.
    bool Poll();

    ConsoleLink link;

    // Built by Run(), not by the constructor. Creating the window up front
    // means a failed connect flashes an SDL window on screen before printing
    // "no console found", which is a confusing first impression on a machine
    // where the port or its permissions are not set up yet.
    //
    // Renderer is declared before Audio so it is destroyed *after* it:
    // ~Renderer calls SDL_Quit(), which would pull the device out from under
    // the audio thread if the two were the other way round.
    std::optional<Renderer> renderer;
    std::optional<Audio> audio;

    std::array<bool, 64*32> display{};

    // Reused across calls rather than being a local: at 3.5 KB it is a large
    // thing to build a stack frame around several hundred times a second.
    uint8_t payload[MAX_PAYLOAD_BYTES];

    std::string port;
    uint16_t lastSentKeys = 0;
    bool displayDirty = false;
    unsigned framesReceived = 0;
};
