// SPDX-License-Identifier: BSD-2-Clause
// Main bus and output stage. The game needs one channel of ndsp: OpenDSP's aux buses, delay, reverb and surround are
// left out.
#include "mixer.h"
#include "shared_mem.h"
#include "source.h"
#include "output.h"

#define F FRAME_SAMPLES

static s32 bus[2 * F];
static s16 volume = 0x4000; // Q14
static u16 output_format = 1, clip_mode = 1;
// gains are read as the Y operand: Y memory
static mix_job_t mix_job YMEM_BSS;
static mix_ramp_job_t ramp_job;
static s16 ramp_gains[32] YMEM_BSS; // L R per step

// 16 ramp steps, from + d * s / 16 truncated, into g[0], g[2], ...
static void ramp_steps(s16 *g, s16 from, s16 to)
{
    u16 f = (u16)from, d, q, m, fraction = 0, s;
    if (to >= from) {
        d = (u16)to - f;
        q = d >> 4;
        m = d & 15;
        for (s = 16; s; s--) { // step s: f + q s + (m s >> 4)
            f += q;
            fraction += m;
            *g = (s16)(f + (fraction >> 4));
            g += 2;
        }
    } else {
        d = f - (u16)to;
        q = d >> 4;
        m = d & 15;
        for (s = 16; s; s--) {
            f -= q;
            fraction += m;
            *g = (s16)(f - (fraction >> 4));
            g += 2;
        }
    }
}

void mixer_init(void)
{
    volume = 0x4000;
    output_format = 1;
    clip_mode = 1;
}

u16 mixer_route(u16 mix) { (void)mix; return 0; }
s16 mixer_volume(u16 mix) { return mix ? 0 : volume; }
u16 mixer_rear_mode(void) { return 0; }

static s16 read_volume(vu16 *f)
{
    s32 v = float_to_fixed(f[0], f[1], 14);
    return v < 0 ? 0 : v > 0x7FFF ? 0x7FFF : (s16)v;
}

u16 mixer_parse(vu16 *d)
{
    u16 lo = d[0], hi = d[1], changed = 0;
    if (!lo && !hi)
        return 0;
    d[0] = 0;
    d[1] = 0;
    if (hi & 1u) {
        volume = read_volume(d + 2);
        changed = 1;
    }
    if (hi & (1u << 10))
        output_format = d[11];
    if (hi & (1u << 11))
        clip_mode = d[12];
    return changed;
}

void mixer_begin(void)
{
    clear_words(bus, 4 * F);
}

void mixer_add_source(const s16 *src, s16 gain[NUM_BUSES][2], s16 previous[NUM_BUSES][2], u16 fresh)
{
    u16 b;
    for (b = 0; b < 1; b++) {
        s16 gl = gain[b][0], gr = gain[b][1], pl = previous[b][0], pr = previous[b][1];
        previous[b][0] = gl;
        previous[b][1] = gr;
        if (fresh) {
            pl = gl;
            pr = gr;
        }
        if (!gl && !gr && !pl && !pr)
            continue;
        mix_job.acc = bus;
        mix_job.src = src;
        if (pl == gl && pr == gr) {
            mix_job.gain_l = (u16)gl;
            mix_job.gain_r = (u16)gr;
            mix_job.count = F;
            output_poll();
            mix_add(&mix_job);
        } else { // ramp: 16 steps of 10 samples
            ramp_steps(&ramp_gains[0], pl, gl);
            ramp_steps(&ramp_gains[1], pr, gr);
            ramp_job.acc = bus;
            ramp_job.src = src;
            ramp_job.gains = ramp_gains;
            output_poll();
            mix_ramp(&ramp_job);
        }
    }
}

static u16 output_job[5];
#define OUTPUT_CHUNK 16
void output_stage(const u16 *job);

void mixer_end(vu16 *out)
{
    u16 k;
    output_job[2] = 0;
    if (output_format == 0)
        output_job[2] = 1;
    output_job[3] = clip_mode;
    output_job[4] = OUTPUT_CHUNK;
    for (k = 0; k < F; k += OUTPUT_CHUNK) { // short spans with interrupts off
        output_job[0] = (u16)(unsigned)&bus[2 * k];
        output_job[1] = (u16)(unsigned)&out[2 * k];
        output_poll();
        output_stage(output_job);
    }
}
