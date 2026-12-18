#include "common.h"
#include "Emulator/IoRegisters.h"
#include "VirtualMachine/VMDtcm.h"

// The ds timers run at twice the frequency of the gba timers. By default a gba timer
// is mapped to a ds timer with the same prescaler and a reload value that results in
// twice the number of ticks per period. That only works for periods of at most 0x8000
// gba ticks. For longer periods the next larger ds prescaler is used instead, and the
// read value of the counter is scaled accordingly. Only prescaler 1024 with periods
// longer than 0x8000 ticks cannot be represented exactly.

#define DS_TMCNT(n)             (*(vu32*)(0x04000100 + 4 * (n)))
#define DS_TMCNT_L(n)           (*(vu16*)(0x04000100 + 4 * (n)))
#define DS_TMCNT_H(n)           (*(vu16*)(0x04000102 + 4 * (n)))
#define DS_IPC_FIFO_SEND        (*(vu32*)0x04000188)

#define GBA_TMCNT(n)            (*(u32*)&emu_ioRegisters[0x100 + 4 * (n)])
#define GBA_TMCNT_L(n)          (*(u16*)&emu_ioRegisters[0x100 + 4 * (n)])
#define GBA_TMCNT_H(n)          (*(u16*)&emu_ioRegisters[0x102 + 4 * (n)])

#define TMCNT_H_CASCADE         (1 << 2)
#define TMCNT_H_IRQ             (1 << 6)
#define TMCNT_H_ENABLE          (1 << 7)

#define ARM7_TIMER_CMD_RELOAD   0x30
#define ARM7_TIMER_CMD_CONTROL  0x50

extern u32 emu_lastReadTimerValues[4];
extern u32 emu_timerReadShift[4];
extern u32 emu_timerDsReload[4];

static u32 getTimerIndex(u32 address)
{
    return (address >> 2) & 3;
}

/// @brief Computes the ds timer settings for the current gba timer settings.
/// @param timer The timer index.
/// @param dsReload Returns the ds reload value.
/// @return The ds control value.
static u32 computeDsTimer(u32 timer, u32* dsReload)
{
    u32 reload = GBA_TMCNT_L(timer);
    u32 control = GBA_TMCNT_H(timer);
    u32 shift = 0;
    if (control & TMCNT_H_CASCADE)
    {
        // counts overflows of the previous timer
        *dsReload = reload;
    }
    else
    {
        u32 length = 0x10000 - reload;
        u32 prescaler = control & 3;
        if (length > 0x8000 && prescaler != 3)
        {
            if (prescaler == 0)
            {
                // ds prescaler 64 = gba prescaler 32
                shift = 5;
                *dsReload = 0x10000 - ((length + 16) >> 5);
            }
            else
            {
                // ds prescaler 256 = gba prescaler 128, ds prescaler 1024 = gba prescaler 512
                shift = 1;
                *dsReload = 0x10000 - ((length + 1) >> 1);
            }
            control = (control & ~3) | (prescaler + 1);
        }
        else
        {
            *dsReload = (reload << 1) & 0xFFFF;
        }
    }
    emu_timerReadShift[timer] = shift;
    emu_timerDsReload[timer] = *dsReload;
    return control;
}

static void updateIrqMask(u32 timer, u32 control)
{
    u32 mask = 8 << timer;
    if (control & TMCNT_H_IRQ)
        vm_hwIrqMask |= mask;
    else
        vm_hwIrqMask &= ~mask;
}

static void notifyArm7(u32 timer, u32 command, u32 value)
{
    // the arm7 needs to know the settings of timer 0 and 1 for direct sound
    if (timer < 2)
    {
        DS_IPC_FIFO_SEND = command | (timer << 8) | ((value & 0xFFFF) << 9);
    }
}

void emu_timerStoreReload16(u32 address, u32 value)
{
    u32 timer = getTimerIndex(address);
    GBA_TMCNT_L(timer) = value;

    u32 dsReload;
    u32 dsControl = computeDsTimer(timer, &dsReload);
    DS_TMCNT_L(timer) = dsReload;
    if ((DS_TMCNT_H(timer) & 3) != (dsControl & 3))
    {
        // the reload value moved the timer to a different ds prescaler
        DS_TMCNT_H(timer) = dsControl;
    }

    notifyArm7(timer, ARM7_TIMER_CMD_RELOAD, value);
}

void emu_timerStoreControl16(u32 address, u32 value)
{
    u32 timer = getTimerIndex(address);
    value &= 0xC7; // mask out the unused bits
    if (timer == 0)
        value &= ~TMCNT_H_CASCADE; // timer 0 has no cascade bit

    u32 oldValue = GBA_TMCNT_H(timer);
    GBA_TMCNT_H(timer) = value;
    if (!(oldValue & TMCNT_H_ENABLE) && (value & TMCNT_H_ENABLE))
    {
        emu_lastReadTimerValues[timer] = GBA_TMCNT_L(timer);
    }

    u32 dsReload;
    u32 dsControl = computeDsTimer(timer, &dsReload);
    // reload must be written first, such that it is used when the timer starts
    DS_TMCNT_L(timer) = dsReload;
    DS_TMCNT_H(timer) = dsControl;

    updateIrqMask(timer, value);
    notifyArm7(timer, ARM7_TIMER_CMD_CONTROL, value);
}

void emu_timerStore32(u32 address, u32 value)
{
    u32 timer = getTimerIndex(address);
    if (timer == 0)
        value &= ~(TMCNT_H_CASCADE << 16); // timer 0 has no cascade bit
    // mask out the unused bits
    value &= ~0xFF000000;
    value &= ~0x00380000;

    u32 oldValue = GBA_TMCNT(timer);
    if (oldValue == value)
        return; // nothing changed
    GBA_TMCNT(timer) = value;
    if (!(oldValue & (TMCNT_H_ENABLE << 16)) && (value & (TMCNT_H_ENABLE << 16)))
    {
        emu_lastReadTimerValues[timer] = value & 0xFFFF;
    }

    u32 dsReload;
    u32 dsControl = computeDsTimer(timer, &dsReload);
    DS_TMCNT(timer) = dsReload | (dsControl << 16);

    updateIrqMask(timer, value >> 16);
    notifyArm7(timer, ARM7_TIMER_CMD_RELOAD, value);
    notifyArm7(timer, ARM7_TIMER_CMD_CONTROL, value >> 16);
}
