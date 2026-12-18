#pragma once

typedef struct
{
    u32 curPlaySampleCount;
    u32 curPlaySamples;
    /// @brief Number of samples that could not be played because the fifo was empty.
    ///        These are skipped when data arrives, to stay in sync with the timer.
    volatile u32 missedSamples;
} gbas_direct_channel7_t;

typedef struct
{
    u32 fifo[8];
    volatile u16 readOffset;
    volatile u16 writeOffset;

    volatile bool dmaRequest;
} gbas_direct_channel_t __attribute__((aligned(4)));

typedef struct
{
    u8 soundCntX; // only enable flags
    u8 masterEnable;
    gbas_direct_channel_t directChannels[2];
} gbas_shared_t;
