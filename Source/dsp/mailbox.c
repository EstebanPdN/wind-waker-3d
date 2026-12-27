// SPDX-License-Identifier: BSD-2-Clause
// Extension mailbox: capabilities, statistics, sleep.
#include "mailbox.h"
#include "extension.h"
#include "stats.h"
#include "sleep.h"

#define BOX ((vu16 *)EXT_BASE)
#define FIRMWARE_VERSION 0x0103
#define CAPABILITIES                                                                                         \
    (EXT_CAP_MAILBOX | EXT_CAP_SLEEP)

void mailbox_init(void)
{
    u16 i;
    for (i = 0; i < EXT_WORDS; i++)
        BOX[i] = 0;
    BOX[EXT_PROTOCOL] = EXT_PROTOCOL_VERSION;
    BOX[EXT_VERSION] = FIRMWARE_VERSION;
    BOX[EXT_CAPS_LO] = (u16)CAPABILITIES;
    BOX[EXT_CAPS_HI] = 0;
    BOX[EXT_MAGIC1] = EXT_MAGIC1_VALUE;
    BOX[EXT_MAGIC0] = EXT_MAGIC0_VALUE; // valid from here on
}

static void reply_u32(u16 index, u32 value)
{
    BOX[EXT_REPLY + index] = (u16)(value >> 16);
    BOX[EXT_REPLY + index + 1] = (u16)value;
}

static u16 read_stats(vu16 *args)
{
    reply_u32(0, stats.frames);
    BOX[EXT_REPLY + 2] = stats.late;
    BOX[EXT_REPLY + 3] = stats.max_backlog;
    BOX[EXT_REPLY + 4] = stats.fifo_empty;
    reply_u32(5, stats.render_last);
    reply_u32(7, stats.render_max);
    reply_u32(9, stats.period_last);
    reply_u32(11, stats.period_min);
    reply_u32(13, stats.period_max);
    if (args[0])
        stats_reset_peaks();
    return EXT_OK;
}

// reply: frames, mix, codec, period ticks (hi, lo each)
static u16 read_load(void)
{
    extern u32 load_frames, load_mix, load_codec, load_period;
    reply_u32(0, load_frames);
    reply_u32(2, load_mix);
    reply_u32(4, load_codec);
    reply_u32(6, load_period);
    return EXT_OK;
}

static u16 handle(u16 command, vu16 *args)
{
    switch (command) {
    case EXT_CMD_PING:
        BOX[EXT_REPLY] = FIRMWARE_VERSION;
        return EXT_OK;
    case EXT_CMD_STATS:
        return read_stats(args);
    case EXT_CMD_LOAD:
        return read_load();
    case EXT_CMD_SLEEP_SET:
        return sleep_configure(args);
    }
    return EXT_ERR_COMMAND;
}

void mailbox_poll(void)
{
    u16 sequence = BOX[EXT_SEQUENCE];
    if (sequence == BOX[EXT_ACK])
        return;
    BOX[EXT_STATUS] = handle(BOX[EXT_COMMAND], BOX + EXT_ARGS);
    BOX[EXT_ACK] = sequence;
    void codec_notify(void);
    codec_notify();
}
