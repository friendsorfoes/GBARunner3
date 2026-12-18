#include "common.h"
#include "GbaHeader.h"
#include "SdCache/SdCache.h"
#include "RomGpioRtc.h"
#include "RomGpio.h"

// these are in main memory, because byte writes do not work on the bss in vram
[[gnu::section(".ewram.bss")]]
RomGpio gRomGpio;
[[gnu::section(".ewram.bss")]]
static RomGpioRtc sRomGpioRtc;

u32 gRomGpioEnabled;

void RomGpio::Initialize(rio_registers_t* romGpioRegisters)
{
    _registers = romGpioRegisters;
    _registersRomData = *romGpioRegisters;
    Reset();
}

void RomGpio::Reset()
{
    _inputData = 0;
    _outputData = 0;
    _direction = 0;
    _control = RIO_CONTROL_READ_DISABLE;
    UpdateRomRegisters();
}

void RomGpio::UpdateRomRegisters()
{
    if (_control == RIO_CONTROL_READ_DISABLE)
    {
        // When reading of the registers is disabled, the original rom data is read.
        *_registers = _registersRomData;
    }
    else
    {
        _registers->data = GetGpioState();
        _registers->direction = _direction;
        _registers->control = RIO_CONTROL_READ_ENABLE;
    }
}

static void updateRomGpioPeripherals()
{
    sRomGpioRtc.Update(gRomGpio);
}

static bool hasRtc(u32 gameCode)
{
    // the pokemon games with a clock, in all languages
    switch (gameCode & 0x00FFFFFF)
    {
        case GAMECODE("AXV\0"): // Ruby
        case GAMECODE("AXP\0"): // Sapphire
        case GAMECODE("BPE\0"): // Emerald
            return true;
    }

    switch (gameCode)
    {
        case GAMECODE("U3IJ"): // Boktai
        case GAMECODE("U3IE"):
        case GAMECODE("U3IP"):
        case GAMECODE("U32J"): // Boktai 2
        case GAMECODE("U32E"):
        case GAMECODE("U32P"):
        case GAMECODE("U33J"): // Boktai 3
        case GAMECODE("BKAJ"): // Sennen Kazoku
        case GAMECODE("BR4J"): // Rockman EXE 4.5
        case GAMECODE("BLJJ"): // Legendz - Yomigaeru Shiren no Shima
        case GAMECODE("BLJK"):
        case GAMECODE("BLVJ"): // Legendz - Sign of Nekuromu
            return true;
    }

    return false;
}

void rio_init(u32 gameCode, bool forceRtc)
{
    if (!forceRtc && !hasRtc(gameCode))
    {
        return;
    }

    // the registers are part of the rom data, so keep that block loaded permanently
    sRomGpioRtc.Initialize();
    gRomGpio.Initialize((rio_registers_t*)sdc_loadRomBlockForPatching(RIO_GBA_ADDRESS));
    gRomGpioEnabled = true;
}

static void writeRegister(u32 offset, u16 value)
{
    switch (offset)
    {
        case offsetof(rio_registers_t, data):
        {
            gRomGpio.WriteDataRegister(value);
            updateRomGpioPeripherals();
            break;
        }
        case offsetof(rio_registers_t, direction):
        {
            gRomGpio.WriteDirectionRegister(value);
            updateRomGpioPeripherals();
            break;
        }
        case offsetof(rio_registers_t, control):
        {
            gRomGpio.WriteControlRegister(value);
            break;
        }
    }
}

extern "C" void rio_storeRom(u32 address, u32 value, u32 length)
{
    // the rom is mirrored every 32 MB
    u32 offset = (address & 0x01FFFFFF & ~(length - 1)) - (RIO_GBA_ADDRESS & 0x01FFFFFF);
    writeRegister(offset, value);
    if (length == 4)
    {
        writeRegister(offset + 2, value >> 16);
    }
}
