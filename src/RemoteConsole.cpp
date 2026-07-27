#include "RemoteConsole.hpp"

#include <grp.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;

namespace
{
    // Long enough to absorb a frame split across two reads, short enough that a
    // console which stops transmitting does not stall the event loop and leave
    // the window unresponsive.
    constexpr unsigned LINK_TIMEOUT_MS = 50;

    // The loop is driven by the console's frame rate, not its own. This only
    // stops it spinning a core while waiting for the next packet.
    constexpr auto IDLE_SLEEP = std::chrono::milliseconds(1);
}

namespace
{
    // Fewer retries than a targeted connect. A probe runs once per candidate
    // device, and at the full retry count a machine with a few unrelated USB
    // serial adapters would sit there for seconds before finding anything.
    constexpr unsigned PROBE_ATTEMPTS = 2;

    // Distinguishes "no board here" from "board here, but you are not allowed
    // to open it" -- the second is the common first-run failure on a machine
    // where the user has not been added to the port's group yet, and it is
    // indistinguishable from the first unless it is reported specially.
    void ReportIfUnreadable(const std::string& path)
    {
        if (access(path.c_str(), R_OK | W_OK) == 0 || errno != EACCES)
            return;

        struct stat info;
        const char* groupName = "its owning";

        if (stat(path.c_str(), &info) == 0)
            if (const struct group* g = getgrgid(info.st_gid))
                groupName = g->gr_name;

        // stderr, and after draining stdout, so this lands in the right place
        // relative to the caller's own failure message rather than after it.
        std::fflush(stdout);
        std::fprintf(stderr, "permission denied -- try: sudo usermod -aG %s $USER\n", groupName);
    }
}

bool RemoteConsole::Connect(const char* portName, unsigned baud)
{
    if (!link.Open(portName, baud))
    {
        ReportIfUnreadable(portName);
        return false;
    }

    if (!link.Handshake())
        return false;

    link.SetTimeout(LINK_TIMEOUT_MS);
    port = portName;

    return true;
}

bool RemoteConsole::ConnectAuto(unsigned baud)
{
    const std::vector<std::string> ports = ConsoleLink::ListPorts();

    if (ports.empty())
    {
        std::printf("No USB serial devices found -- is the console plugged in?\n");
        return false;
    }

    for (const std::string& candidate : ports)
    {
        std::printf("  %s ... ", candidate.c_str());
        std::fflush(stdout);

        if (!link.Open(candidate.c_str(), baud))
        {
            ReportIfUnreadable(candidate);
            std::printf("cannot open\n");
            continue;
        }

        // The handshake is the identification: anything that answers HELLO with
        // a well-formed HELLO is a console, and nothing else on a serial port
        // will do that by accident.
        if (!link.Handshake(PROBE_ATTEMPTS))
        {
            std::printf("no console\n");
            link.Close();
            continue;
        }

        std::printf("console found\n");

        link.SetTimeout(LINK_TIMEOUT_MS);
        port = candidate;

        return true;
    }

    return false;
}

bool RemoteConsole::SendROM(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);

    if (!file)
        return false;

    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    file.seekg(0, std::ios::beg);

    if (size <= 0 || static_cast<std::size_t>(size) > ROM_BYTES)
        return false;

    std::vector<uint8_t> rom(static_cast<std::size_t>(size));

    if (!file.read(reinterpret_cast<char*>(rom.data()), size))
        return false;

    // The console treats a ROM packet as an implicit reset, so this is also
    // what starts it running.
    return link.WritePacket(ROM, rom.data(), rom.size());
}

void RemoteConsole::SendKeypad(const std::array<uint8_t,16>& keys)
{
    const uint16_t mask = PackKeypad(keys.data());

    if (mask == lastSentKeys)
        return;

    if (link.WritePacket(KEYPAD, reinterpret_cast<const uint8_t*>(&mask), sizeof(mask)))
        lastSentKeys = mask;
}

bool RemoteConsole::Poll()
{
    PacketHeader header;
    std::size_t size = 0;

    while (link.Available() >= sizeof(PacketHeader))
    {
        if (!link.ReadPacket(header, payload, sizeof(payload), size))
            break;

        switch (header.type)
        {
            case FRAMEBUFFER:
                if (size == FRAMEBUFFER_BYTES)
                {
                    UnpackFramebuffer(payload, display.data());
                    displayDirty = true;
                    ++framesReceived;
                }
                break;

            // The console owns the sound timer, so it decides when the buzzer
            // is on; this end only obeys.
            case BEEP:
                if (size == 1 && audio)
                    audio->SetPlaying(payload[0] != 0);
                break;

            default:
                break;
        }
    }

    return link.IsOpen();
}

void RemoteConsole::Run()
{
    std::array<uint8_t,16> keys{};

    // Video first, then audio: ~Renderer calls SDL_Quit(), so the audio device
    // has to be opened after it and closed before it.
    renderer.emplace();
    audio.emplace();

    auto lastReport = Clock::now();
    unsigned reportedAt = 0;

    bool userQuit = false;

    for (;;)
    {
        if (!renderer->PollEvents(keys))
        {
            userQuit = true;
            break;
        }

        SendKeypad(keys);

        if (!Poll())
            break;

        // Only redraw when a new framebuffer actually arrived. Redrawing on
        // every iteration would burn the CPU repainting an unchanged picture.
        if (displayDirty)
        {
            renderer->Draw(display);
            displayDirty = false;
        }

        const auto now = Clock::now();

        if (now - lastReport >= std::chrono::seconds(1))
        {
            const double secs = std::chrono::duration<double>(now - lastReport).count();

            std::printf("  %.1f fps from the console\n", (framesReceived - reportedAt) / secs);
            std::fflush(stdout);

            reportedAt = framesReceived;
            lastReport = now;
        }

        std::this_thread::sleep_for(IDLE_SLEEP);
    }

    std::printf("\n%s after %u frames.\n",
                userQuit ? "Closed by user" : "Link lost", framesReceived);

    if (framesReceived == 0)
        std::printf("The console handshook but never sent a frame.\n");
}
