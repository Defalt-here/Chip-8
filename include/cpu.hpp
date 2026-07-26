#pragma once
#include <string>
#include <array>
#include <cstdint>
#include "font.hpp"
class CPU
{
public:
    CPU();
    void Reset();
    void PrintState() const;
    void Clock();
    void LoadTestProgram(const std::initializer_list<uint8_t>& program);
    void Execute(uint32_t cycles);
    void RunUntilEnd(bool debug = false);
    bool& Pixel(uint8_t x, uint8_t y);
    void PrintDisplay() const;
    bool LoadROM(const std::string& filename);
    void ResetFontset();
    void UpdateTimers();
    std::array<uint8_t, 4096> memory;
    std::array<bool, 64 * 32> display;
    std::array<uint8_t, 16> keypad;
    uint8_t delayTimer = 0;
    uint8_t soundTimer = 0;
private:
    // ===== CPU =====
    std::array<uint8_t, 16> V;
    std::array<uint16_t, 16> stack;
    uint16_t I;
    uint16_t PC;
    uint8_t SP;
    uint8_t instruction;
    uint8_t X;
    uint8_t Y;
    uint8_t N;
    uint8_t NN;
    uint16_t NNN;
    uint16_t opcode;

    // ===== Helpers =====
    void Fetch();
    void Decode();

    // ===== Opcode Families =====
    void Op0();
    void Op1();
    void Op2();
    void Op3();
    void Op4();
    void Op5();
    void Op6();
    void Op7();
    void Op8();
    void Op9();
    void OpA();
    void OpB();
    void OpC();
    void OpD();
    void OpE();
    void OpF();

    using OpFunc = void (CPU::*)();

    static OpFunc opcodeTable[16];
};