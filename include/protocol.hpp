#pragma once

#include <cstdint>
#include <cstddef>

// Wire format shared by the emulator and the ESP32 firmware. Keep this file
// byte-for-byte identical in both projects.
//
// The firmware builds with -std=gnu++11, so nothing here may use C++14/17-only
// constructs (no `inline` variables, no variable templates).
//
// Both ends are little-endian (x86-64 and Xtensa), so multi-byte fields go out
// in native order. Fail the build rather than corrupt the link if that ever
// stops being true.
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "protocol.hpp assumes both ends of the link are little-endian"
#endif

// Every frame opens with this byte. Without it a receiver that joins the
// stream mid-frame -- or drops a single byte -- has no way to tell where the
// next header starts, and silently decodes the tail of one packet as the head
// of the next. 0xC8 is outside ASCII, so boot-loader chatter cannot fake it.
//
// A sync byte alone is not enough, because nothing stops payload data from
// containing one: a framebuffer is arbitrary bytes, so roughly one byte in 256
// looks like the start of a frame. The header therefore carries a CRC over
// itself, and a receiver treats a sync byte as no more than a candidate until
// that CRC agrees. Without it a false sync is followed by a garbage `length`
// that the receiver trusts, swallowing up to 256 bytes of real frames behind
// it -- a single unlucky pixel would desync the link until the scan limit hit.
static constexpr uint8_t PACKET_SYNC = 0xC8;

// The console runs the interpreter; the host is its screen, keyboard and
// buzzer. So KEYPAD and ROM travel host -> console, FRAMEBUFFER and BEEP
// travel console -> host, and HELLO/RESET go either way.
enum PacketType : uint8_t
{
    HELLO       = 0x01,
    KEYPAD      = 0x02,
    FRAMEBUFFER = 0x03,
    BEEP        = 0x04,
    RESET       = 0x05,
    ROM         = 0x06
};

static constexpr std::size_t FRAMEBUFFER_PIXELS = 64 * 32;
static constexpr std::size_t FRAMEBUFFER_BYTES  = FRAMEBUFFER_PIXELS / 8;

// A ROM loads at 0x200 and may run to the top of the 4 KB address space, so
// this is the largest one that can exist. Sent whole rather than chunked: the
// receive buffer costs 3.5 KB on a part with 320 KB of RAM, whereas chunking
// would need offset and acknowledgement fields to survive a lost piece.
static constexpr std::size_t ROM_BYTES = 4096 - 0x200;

static constexpr std::size_t MAX_PAYLOAD_BYTES = ROM_BYTES;

// Packed: the compiler would otherwise insert a pad byte after `type` to align
// `length`, putting an uninitialised byte on the wire and making an off-by-one
// read decode as a plausible-looking zero instead of an obvious error.
#pragma pack(push, 1)

struct PacketHeader
{
    uint8_t  sync;    // always PACKET_SYNC
    uint8_t  type;    // PacketType
    uint16_t length;  // payload bytes following this header
    uint8_t  check;   // CRC-8 over the three fields above; must stay last
};

struct HelloPacket
{
    PacketHeader header;
};

// One bit per CHIP-8 key: bit N is key 0xN, set while the key is held. This is
// the whole keypad state rather than press/release events, so a dropped frame
// corrects itself on the next one instead of leaving a key stuck down forever.
struct KeypadPacket
{
    PacketHeader header;
    uint16_t keys;
};

struct BeepPacket
{
    PacketHeader header;
    uint8_t enabled;
};

struct FramebufferPacket
{
    PacketHeader header;
    uint8_t framebuffer[FRAMEBUFFER_BYTES];
};

#pragma pack(pop)

static_assert(sizeof(PacketHeader) == 5, "PacketHeader must be 5 bytes on the wire");
static_assert(sizeof(HelloPacket) == 5, "HelloPacket must be 5 bytes on the wire");
static_assert(sizeof(KeypadPacket) == 7, "KeypadPacket must be 7 bytes on the wire");
static_assert(sizeof(BeepPacket) == 6, "BeepPacket must be 6 bytes on the wire");
static_assert(sizeof(FramebufferPacket) == 261, "FramebufferPacket must be 261 bytes on the wire");

// CRC-8 with polynomial 0x07. Bitwise rather than table-driven: the header is
// four bytes, so this is 32 shifts per packet, and a lookup table would cost
// the firmware more flash than it saves in cycles.
//
// The seed is 0xFF, not zero. A zero seed makes a run of 0x00 bytes check out
// as a valid header, which is exactly the pattern a blank framebuffer is full
// of -- the one case the check most needs to reject.
inline uint8_t Crc8(const uint8_t* data, std::size_t size)
{
    uint8_t crc = 0xFF;

    for (std::size_t i = 0; i < size; ++i)
    {
        crc ^= data[i];

        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x07)
                               : static_cast<uint8_t>(crc << 1);
    }

    return crc;
}

// Covers every header field except `check` itself, which is why `check` has to
// stay the last member of the struct.
inline uint8_t HeaderCheck(const PacketHeader& header)
{
    return Crc8(reinterpret_cast<const uint8_t*>(&header), sizeof(PacketHeader) - 1);
}

// A receiver must call this before trusting `length`. The length test is not
// redundant with the CRC: it bounds the read even for the 1-in-256 corruption
// that slips past an 8-bit check.
inline bool HeaderValid(const PacketHeader& header)
{
    return header.sync == PACKET_SYNC
        && header.length <= MAX_PAYLOAD_BYTES
        && header.check == HeaderCheck(header);
}

static constexpr std::size_t KEYPAD_KEYS = 16;

// Keypad conversion, shared for the same reason as the framebuffer below: the
// host packs and the console unpacks, and nothing else pins the bit order down.
inline uint16_t PackKeypad(const uint8_t* keys)
{
    uint16_t mask = 0;

    for (std::size_t i = 0; i < KEYPAD_KEYS; ++i)
        if (keys[i])
            mask |= static_cast<uint16_t>(1u << i);

    return mask;
}

inline void UnpackKeypad(uint16_t mask, uint8_t* keys)
{
    for (std::size_t i = 0; i < KEYPAD_KEYS; ++i)
        keys[i] = static_cast<uint8_t>((mask >> i) & 1u);
}

// The display crosses the wire as one bit per pixel: 2048 bools would be eight
// times the bytes for the same picture, and at 60 Hz that is the difference
// between fitting on the link and not.
//
// Pixel i is bit (i % 8) of byte (i / 8), least significant bit first. Both
// ends call these rather than open-coding the loop, because a disagreement
// about bit order produces a picture that is subtly wrong rather than absent,
// which is far harder to spot.
inline void PackFramebuffer(const bool* pixels, uint8_t* out)
{
    for (std::size_t i = 0; i < FRAMEBUFFER_BYTES; ++i)
    {
        uint8_t byte = 0;

        for (std::size_t bit = 0; bit < 8; ++bit)
            if (pixels[i * 8 + bit])
                byte |= static_cast<uint8_t>(1u << bit);

        out[i] = byte;
    }
}

inline void UnpackFramebuffer(const uint8_t* in, bool* pixels)
{
    for (std::size_t i = 0; i < FRAMEBUFFER_BYTES; ++i)
        for (std::size_t bit = 0; bit < 8; ++bit)
            pixels[i * 8 + bit] = ((in[i] >> bit) & 1u) != 0;
}

// Not constexpr: the firmware builds as C++11, where a constexpr function is
// limited to a single return statement and so cannot run the CRC loop.
inline PacketHeader MakeHeader(PacketType type, uint16_t length)
{
    PacketHeader header;

    header.sync   = PACKET_SYNC;
    header.type   = static_cast<uint8_t>(type);
    header.length = length;
    header.check  = HeaderCheck(header);

    return header;
}
