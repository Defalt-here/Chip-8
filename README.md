```
 ██████╗██╗  ██╗██╗██████╗       █████╗
██╔════╝██║  ██║██║██╔══██╗     ██╔══██╗
██║     ███████║██║██████╔╝     ╚█████╔╝
██║     ██╔══██║██║██╔═══╝      ██╔══██╗
╚██████╗██║  ██║██║██║          ╚█████╔╝
 ╚═════╝╚═╝  ╚═╝╚═╝╚═╝           ╚════╝
```

<div align="center">

**A CHIP-8 interpreter written from scratch in modern C++.**

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?style=flat-square&logo=cplusplus&logoColor=white)](https://en.cppreference.com/w/cpp/20)
[![SDL2](https://img.shields.io/badge/SDL-2-1D1D1D?style=flat-square)](https://www.libsdl.org/)
[![CMake](https://img.shields.io/badge/CMake-3.16%2B-064F8C?style=flat-square&logo=cmake&logoColor=white)](https://cmake.org/)
[![Platform](https://img.shields.io/badge/platform-Linux-333333?style=flat-square&logo=linux&logoColor=white)](#building)

</div>

---

## About

CHIP-8 is an interpreted virtual machine from 1977, designed so that games could
be written once and run on any hardware with an interpreter. It has 4 KB of
memory, sixteen 8-bit registers, a 64x32 monochrome display, and thirty-five
opcodes -- small enough to hold in your head, rich enough to be worth building.

This is a hand-rolled implementation of that machine: a fetch-decode-execute
loop, a dispatch table indexed by the top nibble of each opcode, and an SDL2
front end that scales the framebuffer up to something you can actually see.

## Output

The classic `IBM.ch8` logo ROM, rendered by the interpreter:

```
            ████████ █████████   █████         █████
            ████████ ███████████ ██████       ██████
              ████     ███   ███   █████     █████
              ████     ███████     ███████ ███████
              ████     ███████     ███ ███████ ███
              ████     ███   ███   ███  █████  ███
            ████████ ███████████ █████   ███   █████
            ████████ █████████   █████    █    █████
```

## Building

Requires a C++20 compiler, CMake 3.16+, Ninja, and SDL2 development headers.

```sh
# Arch
sudo pacman -S base-devel cmake ninja sdl2

# Debian / Ubuntu
sudo apt install build-essential cmake ninja-build libsdl2-dev
```

Configure and build with the bundled presets:

```sh
cmake --preset debug
cmake --build --preset debug
```

Swap `debug` for `release` for an optimised build in `build-release/`.

## Running

```sh
cmake --build build --target run
```

The `run` target executes from the project root, so relative paths like
`roms/IBM.ch8` resolve exactly as you would type them in a shell. To launch the
binary directly, do the same:

```sh
./build/chip8
```

## Layout

```
.
├── include/
│   ├── cpu.hpp          Registers, memory, opcode dispatch table
│   └── renderer.hpp     SDL2 window and framebuffer blitting
├── src/
│   ├── cpu.cpp          Fetch, decode, and all opcode families
│   ├── renderer.cpp     Draw loop and event pump
│   └── main.cpp         Entry point
├── roms/
│   └── IBM.ch8          Logo test ROM
└── CMakeLists.txt
```

## Design

**Dispatch.** Every opcode is identified by its top nibble, which makes a
16-entry table of member-function pointers the natural dispatch mechanism.
`Fetch` reads the big-endian pair at `PC`, `Decode` splits out the `X`, `Y`,
`N`, `NN`, and `NNN` operand fields, and the table routes to the handler for
that family. Handlers that cover several opcodes switch on the low nibble or
low byte.

```cpp
using OpFunc = void (CPU::*)();
static OpFunc opcodeTable[16];

(this->*opcodeTable[instruction])();
```

**Memory.** A flat `std::array<uint8_t, 4096>`. Programs load at `0x200`, the
historical start address left over from when the interpreter itself occupied
the low memory.

**Display.** A `std::array<bool, 64 * 32>` framebuffer. Sprites are XOR-drawn
and wrap at the screen edges; `VF` is set when a draw erases an already-lit
pixel, which is how CHIP-8 games do collision detection.

## Opcode Coverage

| Opcode | Mnemonic | Description | Status |
| :--- | :--- | :--- | :--- |
| `00E0` | `CLS` | Clear the display | Done |
| `00EE` | `RET` | Return from subroutine | Done |
| `1NNN` | `JP addr` | Jump to `NNN` | Done |
| `2NNN` | `CALL addr` | Call subroutine at `NNN` | Done |
| `3XNN` | `SE Vx, byte` | Skip if `Vx == NN` | Done |
| `4XNN` | `SNE Vx, byte` | Skip if `Vx != NN` | Done |
| `5XY0` | `SE Vx, Vy` | Skip if `Vx == Vy` | Done |
| `6XNN` | `LD Vx, byte` | Set `Vx = NN` | Done |
| `7XNN` | `ADD Vx, byte` | Add `NN` to `Vx` | Done |
| `8XY0` | `LD Vx, Vy` | Set `Vx = Vy` | Done |
| `8XY1` | `OR Vx, Vy` | Bitwise OR | Done |
| `8XY2` | `AND Vx, Vy` | Bitwise AND | Done |
| `8XY3` | `XOR Vx, Vy` | Bitwise XOR | Done |
| `8XY4` | `ADD Vx, Vy` | Add with carry into `VF` | Done |
| `8XY5` | `SUB Vx, Vy` | Subtract with borrow flag | Done |
| `8XY6` | `SHR Vx` | Shift right, LSB into `VF` | Done |
| `8XY7` | `SUBN Vx, Vy` | Reverse subtract | Done |
| `8XYE` | `SHL Vx` | Shift left, MSB into `VF` | Done |
| `9XY0` | `SNE Vx, Vy` | Skip if `Vx != Vy` | Done |
| `ANNN` | `LD I, addr` | Set index register | Done |
| `BNNN` | `JP V0, addr` | Jump to `NNN + V0` | Done |
| `CXNN` | `RND Vx, byte` | Random byte masked by `NN` | Done |
| `DXYN` | `DRW Vx, Vy, n` | XOR-draw sprite, set collision | Done |
| `FX33` | `LD B, Vx` | Binary-coded decimal of `Vx` | Done |
| `FX55` | `LD [I], Vx` | Dump `V0..Vx` to memory | Done |
| `FX65` | `LD Vx, [I]` | Load `V0..Vx` from memory | Done |
| `FX1E` | `ADD I, Vx` | Add `Vx` to index register | Partial |
| `EX9E` | `SKP Vx` | Skip if key in `Vx` is down | Planned |
| `EXA1` | `SKNP Vx` | Skip if key in `Vx` is up | Planned |
| `FX0A` | `LD Vx, K` | Block until a key is pressed | Planned |
| `FX07` | `LD Vx, DT` | Read the delay timer | Planned |
| `FX15` | `LD DT, Vx` | Set the delay timer | Planned |
| `FX18` | `LD ST, Vx` | Set the sound timer | Planned |
| `FX29` | `LD F, Vx` | Address of font sprite for `Vx` | Planned |

Twenty-six of the thirty-five opcodes are implemented, which is enough to run
graphical test ROMs such as the IBM logo. The remaining nine cover input,
timing, and the built-in font -- the pieces a playable game needs.

## Roadmap

- Hex keypad input mapped to a `1234/QWER/ASDF/ZXCV` grid
- Delay and sound timers, decremented at 60 Hz
- Built-in `0-F` font sprites loaded at `0x50`
- Configurable clock speed decoupled from the render loop
- Quirk toggles for the `8XY6` / `8XYE` and `FX55` / `FX65` ambiguities
- A wider ROM library and the standard test suites

## References

- [Cowgod's CHIP-8 Technical Reference](http://devernay.free.fr/hacks/chip8/C8TECH10.HTM)
- [Guide to Making a CHIP-8 Emulator](https://tobiasvl.github.io/blog/write-a-chip-8-emulator/) by Tobias V. Langhoff
- [CHIP-8 Test Suite](https://github.com/Timendus/chip8-test-suite) by Timendus
