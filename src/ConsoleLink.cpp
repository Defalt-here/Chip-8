#include "ConsoleLink.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <chrono>
#include <thread>

namespace
{

// Bytes we are willing to discard while hunting for a frame boundary before
// declaring the stream lost. One full frame plus the ESP32 ROM boot log.
constexpr std::size_t MAX_RESYNC_SCAN = 1024;

speed_t ToSpeed(unsigned baud)
{
    switch (baud)
    {
        case 9600:   return B9600;
        case 19200:  return B19200;
        case 38400:  return B38400;
        case 57600:  return B57600;
        case 115200: return B115200;
        case 230400: return B230400;
        case 460800: return B460800;
        case 921600: return B921600;
        default:     return 0;
    }
}

} // namespace

std::vector<std::string> ConsoleLink::ListPorts()
{
    // USB-serial bridges only. Deliberately excludes ttyS*, which on a typical
    // PC is a dozen legacy 16550 ports that exist whether or not anything is
    // attached -- probing those is seconds of waiting for guaranteed silence.
    static const char* const PREFIXES[] = {
        "ttyUSB",             // CP210x, CH34x, FTDI on Linux
        "ttyACM",             // boards with native USB on Linux
        "cu.usbserial",       // the same bridges on macOS
        "cu.SLAB_USBtoUART",
        "cu.wchusbserial"
    };

    std::vector<std::string> ports;

    DIR* dir = opendir("/dev");

    if (dir == nullptr)
        return ports;

    while (const dirent* entry = readdir(dir))
    {
        for (const char* prefix : PREFIXES)
        {
            if (std::strncmp(entry->d_name, prefix, std::strlen(prefix)) == 0)
            {
                ports.push_back(std::string("/dev/") + entry->d_name);
                break;
            }
        }
    }

    closedir(dir);

    // readdir order is whatever the filesystem feels like, and a probe that
    // tries devices in a different order every run is miserable to debug.
    std::sort(ports.begin(), ports.end());

    return ports;
}

ConsoleLink::ConsoleLink()
    : fd(-1), timeoutMs(DEFAULT_TIMEOUT_MS)
{
}

ConsoleLink::~ConsoleLink()
{
    Close();
}

bool ConsoleLink::Open(const char* port, unsigned baud)
{
    Close();

    const speed_t speed = ToSpeed(baud);

    if (speed == 0)
        return false;

    // O_NONBLOCK so open() returns immediately instead of waiting on carrier
    // detect; we switch to blocking reads once the port is configured.
    fd = open(port, O_RDWR | O_NOCTTY | O_NONBLOCK);

    if (fd < 0)
        return false;

    termios tio;
    std::memset(&tio, 0, sizeof(tio));

    if (tcgetattr(fd, &tio) != 0)
    {
        Close();
        return false;
    }

    // A tty defaults to a line discipline meant for terminals: canonical mode
    // (read() returns only at a newline), echo, CR/LF translation, and XON/XOFF
    // flow control that swallows 0x11 and 0x13. All of that mangles binary
    // frames. cfmakeraw() clears the lot.
    cfmakeraw(&tio);

    cfsetispeed(&tio, speed);
    cfsetospeed(&tio, speed);

    tio.c_cflag |= CLOCAL | CREAD;              // ignore modem lines, enable receiver
    tio.c_cflag &= ~static_cast<tcflag_t>(CSTOPB);   // 1 stop bit
    tio.c_cflag &= ~static_cast<tcflag_t>(PARENB);   // no parity
    tio.c_cflag &= ~static_cast<tcflag_t>(CRTSCTS);  // no hardware flow control
    tio.c_cflag &= ~static_cast<tcflag_t>(HUPCL);    // don't drop DTR on close
    tio.c_cflag = (tio.c_cflag & ~static_cast<tcflag_t>(CSIZE)) | CS8;

    // VMIN=0/VTIME=1 gives read() a 100 ms cap. Read() loops on that until its
    // own deadline, which is how a stalled link times out instead of hanging.
    tio.c_cc[VMIN]  = 0;
    tio.c_cc[VTIME] = 1;

    if (tcsetattr(fd, TCSANOW, &tio) != 0)
    {
        Close();
        return false;
    }

    // Reads block from here on, governed by VMIN/VTIME above.
    if (fcntl(fd, F_SETFL, 0) != 0)
    {
        Close();
        return false;
    }

    // On a devkit the USB bridge wires DTR/RTS to EN and IO0, so opening the
    // port asserts them and reboots the ESP32. Drop both lines, then give the
    // board time to finish booting and discard the ROM log it prints at 115200
    // before any of our frames arrive.
    int lines = TIOCM_DTR | TIOCM_RTS;
    ioctl(fd, TIOCMBIC, &lines);

    std::this_thread::sleep_for(std::chrono::milliseconds(300));

    Flush();

    return true;
}

void ConsoleLink::Close()
{
    if (fd >= 0)
    {
        close(fd);
        fd = -1;
    }
}

void ConsoleLink::Flush()
{
    if (fd >= 0)
        tcflush(fd, TCIOFLUSH);
}

std::size_t ConsoleLink::Available() const
{
    if (fd < 0)
        return 0;

    int bytes = 0;

    if (ioctl(fd, FIONREAD, &bytes) != 0 || bytes < 0)
        return 0;

    return static_cast<std::size_t>(bytes);
}

bool ConsoleLink::ReadUntil(uint8_t* buffer, std::size_t size, Clock::time_point deadline)
{
    if (fd < 0)
        return false;

    std::size_t total = 0;

    while (total < size)
    {
        const ssize_t n = read(fd, buffer + total, size - total);

        if (n > 0)
        {
            total += static_cast<std::size_t>(n);
            continue;
        }

        if (n < 0 && errno == EINTR)
            continue;

        if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
            return false;

        // n == 0 means VTIME lapsed with an empty buffer.
        if (Clock::now() >= deadline)
            return false;
    }

    return true;
}

bool ConsoleLink::Read(uint8_t* buffer, std::size_t size)
{
    return ReadUntil(buffer, size, Clock::now() + std::chrono::milliseconds(timeoutMs));
}

bool ConsoleLink::Write(const uint8_t* buffer, std::size_t size)
{
    if (fd < 0)
        return false;

    std::size_t total = 0;

    while (total < size)
    {
        const ssize_t n = write(fd, buffer + total, size - total);

        if (n > 0)
        {
            total += static_cast<std::size_t>(n);
            continue;
        }

        if (n < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
            continue;

        return false;
    }

    return true;
}

bool ConsoleLink::ReadByte(uint8_t& byte)
{
    return Read(&byte, 1);
}

bool ConsoleLink::WriteByte(uint8_t byte)
{
    return Write(&byte, 1);
}

bool ConsoleLink::ReadPacket(PacketHeader& header,
                             uint8_t* payload,
                             std::size_t capacity,
                             std::size_t& payloadSize)
{
    payloadSize = 0;

    // One deadline for the whole frame. Bounding the resync scan by byte count
    // alone is not enough: on a link dribbling a few bytes per second, 1024
    // bytes of scanning is minutes of wall-clock, so a caller that asked for a
    // one-second timeout would sit there indefinitely.
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeoutMs);

    // Hunt for the frame boundary. Anything before it is boot-loader output, a
    // stray debug print, or the tail of a frame we joined late.
    //
    // A sliding window rather than a scan for the sync byte: a candidate header
    // is only accepted once its CRC agrees, and a rejected one advances by a
    // single byte. Discarding the whole window instead would step over a
    // genuine header that began inside the false one -- the common case, since
    // a false sync is usually payload immediately followed by the real frame.
    uint8_t window[sizeof(PacketHeader)];
    std::size_t filled = 0;
    std::size_t skipped = 0;

    for (;;)
    {
        while (filled < sizeof(window))
        {
            if (!ReadUntil(&window[filled], 1, deadline))
                return false;

            ++filled;
        }

        // The struct is packed and its layout is pinned by the static_asserts
        // in protocol.hpp, so the window maps onto it byte for byte.
        std::memcpy(&header, window, sizeof(header));

        if (HeaderValid(header))
            break;

        if (++skipped > MAX_RESYNC_SCAN)
            return false;

        std::memmove(window, window + 1, sizeof(window) - 1);
        --filled;
    }

    // HeaderValid has already bounded this by MAX_PAYLOAD_BYTES; this is the
    // caller's own buffer, which may well be smaller.
    if (header.length > capacity)
        return false;

    if (header.length > 0 && !ReadUntil(payload, header.length, deadline))
        return false;

    payloadSize = header.length;

    return true;
}

bool ConsoleLink::Handshake(unsigned attempts)
{
    if (fd < 0)
        return false;

    // Shorten the window for the duration of the exchange so a board that is
    // powered but not running the firmware fails in a quarter second per try
    // rather than however long the caller's normal timeout is.
    const unsigned savedTimeout = timeoutMs;
    timeoutMs = HANDSHAKE_TIMEOUT_MS;

    PacketHeader header;
    uint8_t payload[MAX_PAYLOAD_BYTES];
    std::size_t payloadSize = 0;
    bool linked = false;

    for (unsigned attempt = 0; attempt < attempts && !linked; ++attempt)
    {
        // Start each attempt from a clean stream: a half-written frame left by
        // the previous try would otherwise cost this one its resync scan.
        Flush();

        if (!WritePacket(HELLO, nullptr, 0))
            break;

        const auto deadline = Clock::now() + std::chrono::milliseconds(HANDSHAKE_TIMEOUT_MS);

        // The console may still be echoing keypad frames from a previous run of
        // the emulator, so skip past whatever else is in flight rather than
        // treating the first non-HELLO packet as a failed attempt.
        while (Clock::now() < deadline)
        {
            if (!ReadPacket(header, payload, sizeof(payload), payloadSize))
                break;

            if (header.type == HELLO)
            {
                linked = true;
                break;
            }
        }
    }

    timeoutMs = savedTimeout;

    // A board still finishing its boot can answer more than once -- an earlier
    // attempt's reply lands after this one's. Nothing legitimate is in flight
    // yet, so dropping the remainder keeps those duplicates from being read as
    // the reply to the first packet the caller sends.
    if (linked)
        Flush();

    return linked;
}

bool ConsoleLink::WritePacket(PacketType type, const uint8_t* payload, std::size_t size)
{
    if (size > MAX_PAYLOAD_BYTES)
        return false;

    const PacketHeader header = MakeHeader(type, static_cast<uint16_t>(size));

    if (!Write(reinterpret_cast<const uint8_t*>(&header), sizeof(header)))
        return false;

    if (size > 0 && !Write(payload, size))
        return false;

    return true;
}
