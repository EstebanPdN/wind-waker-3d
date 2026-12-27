// SPDX-License-Identifier: BSD-2-Clause
// Per-source configuration, rendering and status.
#pragma once
#include "voice.h"

#define SHM_SOURCES 24                  // In the shared memory
#define NUM_SOURCES 2                   // That are looked at: the port plays on the first one

void sources_init(void);
u16 sources_save(void);
u16 sources_restore(void);
void sources_render(u16 read_bank, u16 write_bank, vu16 *out);
void sources_routing_changed(void);
s32 float_to_fixed(u16 lo, u16 hi, u16 frac_bits);
