#pragma once

#include "protocol.hpp"

#include <cstdint>
#include <cstddef>
#include <chrono>
#include <string>
#include <vector>

// Blocking, framed serial link to the ESP32 console.
//
// Open() puts the port into a known raw 8N1 state. It cannot be skipped: a tty
// inherits whatever line settings the last program left on it (baud rate,
// canonical mode, echo, flow control), so an unconfigured port reads garbage.
class ConsoleLink
{
public:
    // 921600, not the usual 115200, because the framebuffer sets the floor: a
    // 261-byte frame at 60 Hz is 15,660 B/s, and 115200 with 8N1 framing only
    // carries 11,520 B/s -- a hard ceiling of about 44 fps. Measured 92,042 B/s
    // here, within 0.2% of the theoretical line rate, so the headroom is real.
    static constexpr unsigned DEFAULT_BAUD = 921600;
    static constexpr unsigned DEFAULT_TIMEOUT_MS = 1000;

    // Per-attempt window for the HELLO exchange. The reply is six bytes off an
    // idle board, so anything this slow means nothing is listening.
    static constexpr unsigned HANDSHAKE_TIMEOUT_MS = 250;
    static constexpr unsigned HANDSHAKE_ATTEMPTS = 5;

    ConsoleLink();
    ~ConsoleLink();

    ConsoleLink(const ConsoleLink&) = delete;
    ConsoleLink& operator=(const ConsoleLink&) = delete;

    bool Open(const char* port, unsigned baud = DEFAULT_BAUD);
    void Close();

    // Every serial device that could plausibly be a console, in a stable order.
    // Which name the board lands on is a property of the machine it is plugged
    // into, not of the board: ttyUSB1 here can be ttyUSB0 or ttyACM0 on someone
    // else's PC, so a hard-coded path is the first thing to break when the
    // hardware moves. Callers probe these rather than assume one.
    static std::vector<std::string> ListPorts();

    bool IsOpen() const { return fd >= 0; }

    void SetTimeout(unsigned milliseconds) { timeoutMs = milliseconds; }

    bool ReadByte(uint8_t& byte);
    bool WriteByte(uint8_t byte);

    // Transfer exactly `size` bytes, resuming across short reads/writes and
    // EINTR. False means the timeout expired or the port errored.
    bool Read(uint8_t* buffer, std::size_t size);
    bool Write(const uint8_t* buffer, std::size_t size);

    // Scan forward to the next PACKET_SYNC, then read one whole frame.
    // `payloadSize` receives the number of payload bytes written to `payload`.
    // The whole operation -- resync scan included -- must finish inside one
    // timeout window, so set the timeout above the sender's packet interval.
    bool ReadPacket(PacketHeader& header,
                    uint8_t* payload,
                    std::size_t capacity,
                    std::size_t& payloadSize);

    bool WritePacket(PacketType type, const uint8_t* payload, std::size_t size);

    // Send HELLO and wait for the console to send one back, retrying a few
    // times. The board is not reset when the port opens, so it may be mid-frame
    // or midway through a previous session; retrying past that is cheaper than
    // making the caller guess how long to wait.
    bool Handshake(unsigned attempts = HANDSHAKE_ATTEMPTS);

    // Bytes already buffered by the kernel. Lets a caller on a fixed-rate loop
    // decide whether reading is worth it instead of blocking to find out.
    std::size_t Available() const;

    // Drop anything already buffered in either direction.
    void Flush();

private:
    using Clock = std::chrono::steady_clock;

    bool ReadUntil(uint8_t* buffer, std::size_t size, Clock::time_point deadline);

    int fd;
    unsigned timeoutMs;
};
