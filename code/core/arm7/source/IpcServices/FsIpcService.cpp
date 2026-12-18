#include "common.h"
#include "../mmc/sdmmc.h"
#include <libtwl/ipc/ipcSync.h>
#include <string.h>
#include "dldi.h"
#include "FsIpcService.h"

// A read or write of the card can fail now and then. The arm9 has no way to
// recover from that, so try a few times before giving up.
#define SECTOR_IO_ATTEMPTS  4

void FsIpcService::Start()
{
    if (isDSiMode())
    {
        SDMMC_init(SDMMC_DEV_CARD);
    }
    ThreadIpcService::Start();
}

void FsIpcService::HandleMessage(u32 data)
{
    auto cmd = reinterpret_cast<const fs_ipc_cmd_t*>(data << 2);
    switch (cmd->cmd)
    {
        case FS_IPC_CMD_DLDI_SETUP:
        {
            SetupDldi(cmd);
            break;
        }
        case FS_IPC_CMD_DLDI_READ_SECTORS:
        {
            DldiReadSectors(cmd);
            break;
        }
        case FS_IPC_CMD_DLDI_WRITE_SECTORS:
        {
            DldiWriteSectors(cmd);
            break;
        }
        case FS_IPC_CMD_DSI_SD_READ_SECTORS:
        {
            DsiSdReadSectors(cmd);
            break;
        }
        case FS_IPC_CMD_DSI_SD_WRITE_SECTORS:
        {
            DsiSdWriteSectors(cmd);
            break;
        }
    }
}

void FsIpcService::SetupDldi(const fs_ipc_cmd_t* cmd) const
{
    memcpy(_dldi_start, cmd->buffer, sizeof(_dldi_start));
    bool result = _DLDI_startup_ptr();
    SendResponseMessage(result);
}

void FsIpcService::DldiReadSectors(const fs_ipc_cmd_t* cmd) const
{
    for (int i = 0; i < SECTOR_IO_ATTEMPTS; i++)
    {
        if (_DLDI_readSectors_ptr(cmd->sector, cmd->count, cmd->buffer))
            break;
    }
    ipc_setArm7SyncBits(ipc_getArm9SyncBits());
}

void FsIpcService::DldiWriteSectors(const fs_ipc_cmd_t* cmd) const
{
    for (int i = 0; i < SECTOR_IO_ATTEMPTS; i++)
    {
        if (_DLDI_writeSectors_ptr(cmd->sector, cmd->count, cmd->buffer))
            break;
    }
    ipc_setArm7SyncBits(ipc_getArm9SyncBits());
}

void FsIpcService::DsiSdReadSectors(const fs_ipc_cmd_t* cmd) const
{
    for (int i = 0; i < SECTOR_IO_ATTEMPTS; i++)
    {
        if (SDMMC_readSectors(SDMMC_DEV_CARD, cmd->sector, cmd->buffer, cmd->count) == SDMMC_ERR_NONE)
            break;
    }
    ipc_setArm7SyncBits(ipc_getArm9SyncBits());
}

void FsIpcService::DsiSdWriteSectors(const fs_ipc_cmd_t* cmd) const
{
    for (int i = 0; i < SECTOR_IO_ATTEMPTS; i++)
    {
        if (SDMMC_writeSectors(SDMMC_DEV_CARD, cmd->sector, cmd->buffer, cmd->count) == SDMMC_ERR_NONE)
            break;
    }
    ipc_setArm7SyncBits(ipc_getArm9SyncBits());
}
