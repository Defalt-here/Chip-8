#include "cpu.hpp"
#include <iostream>
#include <cstdlib>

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
    std::cout << "===== CHIP-8 CPU =====\n";

    std::cout << "PC : 0x"
              << std::hex << PC << '\n';

    std::cout << "I  : 0x"
              << std::hex << I << '\n';

    std::cout << "SP : "
              << std::dec << static_cast<int>(SP)
              << '\n';

    std::cout << "\nRegisters:\n";

    for (int i = 0; i < 16; i++)
    {
        std::cout << "V"
                  << std::hex << i
                  << " = "
                  << std::dec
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
            std::cout << "Opcode: 0x" << std::hex << opcode << '\n';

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
        std::cout << "Unknown opcode: 0x"
                  << std::hex << opcode << '\n';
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
        std::cout << "Unknown opcode: "
                  << std::hex << opcode << '\n';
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
        std::cout << "Unknown opcode: 0x"
                  << std::hex << opcode << '\n';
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
        std::cout << "Unknown opcode\n";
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
        std::cout << "Unknown opcode\n";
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
        std::cout << "Unknown opcode\n";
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
            std::cout << (display[y * 64 + x] ? '#' : '.');
        }

        std::cout << '\n';
    }
}

//---- ROM Loading ----

#include <fstream>

bool CPU::LoadROM(const std::string &filename)
{
    std::ifstream file(filename, std::ios::binary);

    if (!file)
        return false;

    file.seekg(0, std::ios::end);
    size_t size = file.tellg();
    file.seekg(0, std::ios::beg);

    if (size > (4096 - 0x200))
        return false;

    file.read(reinterpret_cast<char *>(&memory[0x200]), size);

    return true;
}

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