#include "common.h"
#include "MemoryEmulator/RomDefs.h"
#include "MemoryProtectionConfiguration.h"

extern "C" void setupMemoryProtection()
{
    // mpu region 0: ITCM, DTCM, uncached mmem, IO, GBA slot
    MemoryProtectionRegionBuilder(0x00000000, MPU_REGION_SIZE_4GB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_PRIV_READ_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_PRIV_READ_WRITE)
        .ApplyToRegion(MPU_REGION_0);

    // In DSi mode the full 16MB of main memory is available, which allows
    // for a much larger linear rom window.
    bool isDsiMode = ((*(vu32*)0x04004000) & 3) == 1;

    // mpu region 1: Main Memory, containing the linear part of the GBA rom
    // The parts of main memory used by GBARunner3 itself are made inaccessible
    // to the GBA code by region 3, and GBA EWRAM is handled by region 7.
    MemoryProtectionRegionBuilder(0x02000000, isDsiMode ? MPU_REGION_SIZE_16MB : MPU_REGION_SIZE_4MB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_USER_READ_PRIV_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_USER_READ_PRIV_WRITE)
        .WithDataCache()
        .WithInstructionCache()
        .ApplyToRegion(MPU_REGION_MAIN_MEMORY_GBA_ROM);

    // mpu region 2: GBA VRAM
    MemoryProtectionRegionBuilder(0x06000000, MPU_REGION_SIZE_8MB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_PRIV_READ_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_PRIV_READ_WRITE)
        .Bufferable()
        .ApplyToRegion(MPU_REGION_2);

    // mpu region 3: Cached Main Memory used by GBARunner3 (0x02000000 - 0x021FFFFF)
    MemoryProtectionRegionBuilder(0x02000000, MPU_REGION_SIZE_2MB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_PRIV_READ_WRITE)
        .WithDataCache()
        .ApplyToRegion(MPU_REGION_MAIN_MEMORY_GBARUNNER);

    // mpu region 4: OBJ VRAM (DS)
    MemoryProtectionRegionBuilder(0x06400000, MPU_REGION_SIZE_32KB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_USER_READ_PRIV_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_USER_READ_PRIV_WRITE)
        .WithInstructionCache()
        .Bufferable()
        .ApplyToRegion(MPU_REGION_4);

    // mpu region 5: LCDC VRAM A and B
    MemoryProtectionRegionBuilder(0x06800000, MPU_REGION_SIZE_1MB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_USER_READ_PRIV_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_READ_WRITE)
        .WithDataCache()
        .WithInstructionCache()
        .Bufferable()
        .ApplyToRegion(MPU_REGION_5);

    // mpu region 6: GBA IWRAM
    MemoryProtectionRegionBuilder(0x03000000, MPU_REGION_SIZE_16MB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_READ_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_READ_WRITE)
        .WithInstructionCache()
        .ApplyToRegion(MPU_REGION_GBA_IWRAM);

    // mpu region 7: GBA EWRAM
    MemoryProtectionRegionBuilder(0x02000000, MPU_REGION_SIZE_256KB)
        .WithDataAccessPermission(MPU_ACCESS_PERMISSION_READ_WRITE)
        .WithInstructionAccessPermission(MPU_ACCESS_PERMISSION_READ_WRITE)
        .WithInstructionCache()
        .ApplyToRegion(MPU_REGION_GBA_EWRAM);
}
