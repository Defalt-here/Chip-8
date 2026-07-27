#include "cpu.hpp"
#include <cstdlib>

// Debug output has to vanish on the console rather than merely be silenced.
//
// There, std::cout resolves to stdout, which the Arduino core routes to UART0 --
// the same wire the binary link runs on. One "Unknown opcode" would inject ASCII
// into the middle of a framebuffer frame; the header CRC resyncs, but the frame
// is lost. (Confirmed on the board: cout and Serial.println interleave byte for
// byte on one line.) Compiling it out also sheds the <iostream>/<fstream>
// machinery, measured at ~239 KB of flash and ~7 KB of RAM on an ESP32.
//
// Routing through macros rather than #ifdef-ing each call site keeps this file
// byte-identical between the two projects, which is what makes it syncable.
#ifdef ARDUINO

namespace
{
    struct NullOut
    {
        template <class T>
        NullOut& operator<<(const T&) { return *this; }
    };

    NullOut g_nullOut;
}

#define CPU_OUT g_nullOut
#define CPU_HEX 0
#define CPU_DEC 0

#else

#include <iostream>

#define CPU_OUT std::cout
#define CPU_HEX std::hex
#define CPU_DEC std::dec

#endif

// Indexed by the top nibble of the opcode, so the order here is Op0..OpF.
CPU::OpFunc CPU::opcodeTable[16] = {
    &CPU::Op0,
    &CPU::Op1,
    &CPU::Op2,
    &CPU::Op3,
    &CPU::Op4,
    &CPU::Op5,
    &CPU::Op6,
    &CPU::Op7,
    &CPU::Op8,
    &CPU::Op9,
    &CPU::OpA,
    &CPU::OpB,
    &CPU::OpC,
    &CPU::OpD,
    &CPU::OpE,
    &CPU::OpF,
};

CPU::CPU()
{
    Reset();
}

//------Helpers
void CPU::Reset()
{
    display.fill(false);
    memory.fill(0);
    V.fill(0);
    // Without this the keypad starts as stack garbage. SetKey() only ever
    // touches a slot when that physical key is pressed or released, so any key
    // the player never touches would stay stuck "held" for the whole session.
    keypad.fill(0);
    I = 0;
    SP = 0;
    PC = 0x200;
    delayTimer = 0;
    soundTimer = 0;
    ResetFontset();
}

void CPU::PrintState() const
{
    CPU_OUT << "===== CHIP-8 CPU =====\n";

    CPU_OUT << "PC : 0x"
              << CPU_HEX << PC << '\n';

    CPU_OUT << "I  : 0x"
              << CPU_HEX << I << '\n';

    CPU_OUT << "SP : "
              << CPU_DEC << static_cast<int>(SP)
              << '\n';

    CPU_OUT << "\nRegisters:\n";

    for (int i = 0; i < 16; i++)
    {
        CPU_OUT << "V"
                  << CPU_HEX << i
                  << " = "
                  << CPU_DEC
                  << static_cast<int>(V[i])
                  << '\n';
    }
}

void CPU::LoadTestProgram(const std::initializer_list<uint8_t> &program)
{
    uint16_t address = 0x200;

    for (auto byte : program)
    {
        memory[address++] = byte;
    }
}

void CPU::Execute(uint32_t cycles)
{
    while (cycles--)
    {
        Clock();
    }
}

void CPU::RunUntilEnd(bool debug)
{
    while (true)
    {
        Fetch();

        if (opcode == 0x0000)
            break;

        Decode();

        if (debug == 1)
            CPU_OUT << "Opcode: 0x" << CPU_HEX << opcode << '\n';

        (this->*opcodeTable[instruction])();
    }
}

void CPU::Decode()
{
    instruction = (opcode & 0xF000) >> 12;
    X = (opcode & 0x0F00) >> 8;
    Y = (opcode & 0x00F0) >> 4;
    NN = opcode & 0x00FF;
    NNN = opcode & 0x0FFF;
    N = opcode & 0x000F;
}

void CPU::Fetch()
{
    opcode = (memory[PC] << 8) | memory[PC + 1];
}

//------Opcode Families

void CPU::Op0()
{
    switch (opcode)
    {
    case 0x00E0:
    {
        display.fill(false);
        PC += 2;
        break;
    }

    case 0x00EE:
    {
        SP--;
        PC = stack[SP];
        PC += 2;
        break;
    }

    default:
    {
        CPU_OUT << "Unknown opcode: 0x"
                  << CPU_HEX << opcode << '\n';
        break;
    }
    }
}

void CPU::Op1()
{
    PC = NNN;
}

void CPU::Op2()
{
    stack[SP] = PC;
    SP++;

    PC = NNN;
}

void CPU::Op3()
{
    if (V[X] == NN)
        PC += 4;
    else
        PC += 2;
}

void CPU::Op4()
{
    if (V[X] != NN)
        PC += 4;
    else
        PC += 2;
}

void CPU::Op5()
{
    switch (N)
    {
    case 0x0:
    {
        if (V[X] == V[Y])
            PC += 4;
        else
            PC += 2;
        break;
    }

    default:
    {
        CPU_OUT << "Unknown opcode: "
                  << CPU_HEX << opcode << '\n';
        break;
    }
    }
}

void CPU::Op6()
{
    V[X] = NN;

    PC += 2;
}

void CPU::Op7()
{
    V[X] += NN;
    PC += 2;
}

//--------Op 8
void CPU::Op8()
{
    switch (N)
    {
    case 0x0:
        V[X] = V[Y];
        break;

    case 0x1:
        V[X] |= V[Y];
        break;

    case 0x2:
        V[X] &= V[Y];
        break;

    case 0x3:
        V[X] ^= V[Y];
        break;

    case 0x4:
    {
        uint16_t sum = V[X] + V[Y];
        V[0xF] = (sum > 255);
        V[X] = sum & 0xFF;
        break;
    }

    case 0x5:
        V[0xF] = (V[X] >= V[Y]);
        V[X] -= V[Y];
        break;

    case 0x6:
        V[0xF] = V[X] & 0x1;
        V[X] >>= 1;
        break;

    case 0x7:
        V[0xF] = (V[Y] >= V[X]);
        V[X] = V[Y] - V[X];
        break;

    case 0xE:
        V[0xF] = (V[X] & 0x80) >> 7;
        V[X] <<= 1;
        break;

    default:
        CPU_OUT << "Unknown opcode: 0x"
                  << CPU_HEX << opcode << '\n';
        return;
    }

    PC += 2;
}

void CPU::Op9()
{
    switch (N)
    {
    case 0:
        if (V[X] != V[Y])
            PC += 4;
        else
            PC += 2;
        break;

    default:
        CPU_OUT << "Unknown opcode\n";
    }
}

void CPU::OpA()
{
    I = NNN;
    PC += 2;
}

void CPU::OpB()
{
    PC = NNN + V[0];
}

void CPU::OpC()
{
    V[X] = (std::rand() % 256) & NN;
    PC += 2;
}

void CPU::OpD()
{
    V[0xF] = 0;

    uint8_t xPos = V[X];
    uint8_t yPos = V[Y];

    for (uint8_t row = 0; row < N; row++)
    {
        uint8_t sprite = memory[I + row];

        for (uint8_t col = 0; col < 8; col++)
        {
            if (sprite & (0x80 >> col))
            {
                uint8_t x = (xPos + col) % 64;
                uint8_t y = (yPos + row) % 32;

                bool &pixel = Pixel(x, y);

                if (pixel)
                    V[0xF] = 1;

                pixel ^= true;
            }
        }
    }

    PC += 2;
}

void CPU::OpE()
{
    // Only the low nibble is a valid key. A ROM is free to leave junk in the
    // high nibble, and indexing with the full byte would read past the array.
    const uint8_t key = V[X] & 0x0F;

    switch (NN)
    {
    case 0x9E:
        if (keypad[key])
            PC += 4;
        else
            PC += 2;
        break;

    case 0xA1:
        if (!keypad[key])
            PC += 4;
        else
            PC += 2;
        break;

    default:
        CPU_OUT << "Unknown opcode\n";
        break;
    }
}

void CPU::OpF()
{
    switch (NN)
    {
    case 0x07:
        V[X] = delayTimer;
        PC += 2;
        break;

    case 0x0A:
    {
        bool found = false;

        for (uint8_t i = 0; i < 16; i++)
        {
            if (keypad[i])
            {
                V[X] = i;
                found = true;
                break;
            }
        }

        if (found)
            PC += 2;

        break;
    }

    case 0x15:
        delayTimer = V[X];
        PC += 2;
        break;

    case 0x18:
        soundTimer = V[X];
        PC += 2;
        break;

    case 0x1E:
        I += V[X];
        PC += 2;
        break;

    case 0x29:
        I = 0x50 + V[X] * 5;
        PC += 2;
        break;

    case 0x33:
        memory[I] = V[X] / 100;
        memory[I + 1] = (V[X] / 10) % 10;
        memory[I + 2] = V[X] % 10;
        PC += 2;
        break;

    case 0x55:
    {
        for (uint8_t i = 0; i <= X; i++)
            memory[I + i] = V[i];

        PC += 2;
        break;
    }
    break;

    case 0x65:
    {
        for (uint8_t i = 0; i <= X; i++)
            V[i] = memory[I + i];

        PC += 2;
        break;
    }
    default:
        CPU_OUT << "Unknown opcode\n";
        break;
    }
}

void CPU::Clock()
{
    Fetch();
    Decode();
    (this->*opcodeTable[instruction])();
}

//---- Display ----

bool &CPU ::Pixel(uint8_t x, uint8_t y)
{
    return display[y * 64 + x];
}

void CPU::PrintDisplay() const
{
    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 64; x++)
        {
            CPU_OUT << (display[y * 64 + x] ? '#' : '.');
        }

        CPU_OUT << '\n';
    }
}

//---- ROM Loading ----

// The console has no filesystem: its ROM arrives over the link as a buffer.
// This is the form both ends share, and the host's file loader is a thin
// wrapper over it so there is only one copy of the bounds check.
bool CPU::LoadROM(const uint8_t *data, std::size_t size)
{
    if (size > ROM_CAPACITY)
        return false;

    for (std::size_t i = 0; i < size; i++)
        memory[0x200 + i] = data[i];

    return true;
}

#ifndef ARDUINO

#include <fstream>
#include <vector>

bool CPU::LoadROM(const std::string &filename)
{
    std::ifstream file(filename, std::ios::binary);

    if (!file)
        return false;

    file.seekg(0, std::ios::end);
    const std::streamoff size = file.tellg();
    file.seekg(0, std::ios::beg);

    if (size < 0 || static_cast<std::size_t>(size) > ROM_CAPACITY)
        return false;

    // Read into a staging buffer rather than straight into memory[0x200], so a
    // short read cannot leave the ROM half-written into a machine that is then
    // told the load succeeded.
    std::vector<uint8_t> rom(static_cast<std::size_t>(size));

    if (size > 0 && !file.read(reinterpret_cast<char *>(rom.data()), size))
        return false;

    return LoadROM(rom.data(), rom.size());
}

#endif

//---- Fontset ----

void CPU::ResetFontset()
{
    for (size_t i = 0; i < fontset.size(); i++)
    {
        memory[0x50 + i] = fontset[i];
    }
}

//---- Timers ----

void CPU::UpdateTimers()
{
    if (delayTimer > 0)
        delayTimer--;

    if (soundTimer > 0)
        soundTimer--;
}