// The work of the GameCube's sound chip on the 3DS's: 64 channels, 80 samples at a time. The rules are those of
// Source/port/src/mixer.cpp, sample for sample (Tools/dsp/check.sh runs both); the loops are in game_kernels.s.
#include "game.h"
#include "game_protocol.h"
#include "dma.h"
#include "stats.h"
#include "voice.h"

#define BOX ((vu16 *)GAME_BOX)

void copy_words(const u16 *src, s16 *dst, u16 count);
void game_unpack(const u16 *job);
void game_resample(const u16 *job);
void game_nearest(const u16 *job);
void game_filter(const u16 *job);
void game_second(const u16 *job);
void game_add(const u16 *job);
void game_add_twice(const u16 *job);
void game_scale(const u16 *job);
void game_glide(const u16 *job);
void game_finish(const u16 *job);
void game_surround(const u16 *job);
void codec_notify(void);

#define A(p) ((u16)(unsigned)(p))

// Words the chip remembers of a channel
#define ST_BEFORE   0       // 4: the resampler looks back three samples
#define ST_LAST     4       // 2: older, newer
#define ST_READY    6       // 16: the block opened last
#define ST_HISTORY  22      // 8: of the filter
#define ST_SECOND   30      // 4: of the second one
#define ST_HOLD     34
#define ST_WORDS    36

// Only what must survive suspension, contiguous for the ARM checkpoint.
static struct {
    s16 states[GAME_VOICES * ST_WORDS];
    s16 lines[GAME_LINE_BLOCKS * GAME_PART];
    s16 tails[8];
    u16 places[4];
} history __attribute__((aligned(4)));
typedef char history_size_check[sizeof(history) == GAME_HISTORY_WORDS * 2 ? 1 : -1];
static s16 buses[GAME_BUSES * GAME_PART];
static s16 raw[4 + GAME_MOST_NEEDED + 32];
static s16 room[8 + GAME_PART];                 // The filter leaves its result eight words further ahead
static s16 delayed[2 + GAME_PART];
static u16 used;                                // Buffers that are not silent, one bit each
static u16 job[8];
static s16 steps[16];                           // Of the block being opened
static s16 factors_of[4] YMEM;                  // And its factors
static u16 error;

static s16 *bus(u16 n)
{
    return &buses[(u16)(n * GAME_PART)];
}

// The piece's bytes, opened behind raw[at]. The two samples it builds on lie in front of it for that long.
static void open_blocks(const u16 *piece, s16 *state, u16 at)
{
    u16 blocks = piece[PIECE_BLOCKS], low = piece[PIECE_ADDRESS];
    u32 address = ((u32)piece[PIECE_ADDRESS + 1] << 16) | low;
    s16 *to = &raw[at];
    s16 a = to[-2], b = to[-1];
    if (piece[PIECE_KIND] & PIECE_LOOPED) {
        state[ST_LAST] = (s16)piece[PIECE_LAST + 1];
        state[ST_LAST + 1] = (s16)piece[PIECE_LAST];
    }
    to[-2] = state[ST_LAST];
    to[-1] = state[ST_LAST + 1];
    job[0] = A(dma_fetch_words(address, (u16)((u16)(blocks * 9 + 2) >> 1)));
    job[1] = low & 1;
    job[2] = blocks;
    job[3] = A(to);
    job[4] = A(steps);
    job[5] = A(factors_of);
    game_unpack(job);
    to[-2] = a;
    to[-1] = b;
    to += (u16)(blocks << 4);
    copy_words((const u16 *)(to - 16), state + ST_READY, 16);
    state[ST_LAST] = to[-2];
    state[ST_LAST + 1] = to[-1];
}

// All that the channel reads in this part. Returns what follows the pieces.
static const u16 *gather(const u16 *c, s16 *state)
{
    u16 pieces = c[CH_PIECES] & 0xFF, from = c[CH_PIECES] >> 8, take = c[CH_WAYS] >> 8, at = 4;
    const u16 *p = c + CH_HEAD;
    copy_words((const u16 *)(state + ST_BEFORE), raw, 4);
    if (take) {
        copy_words((const u16 *)(state + ST_READY + from), raw + 4, take);
        at += take;
    }
    for (; pieces; pieces--) {
        u16 kind = p[PIECE_KIND] & 0xFF, skip = p[PIECE_SKIP];
        take = p[PIECE_TAKE];
        if (at + take > 4 + GAME_MOST_NEEDED) {
            error = 1;
            return p;
        }
        if (kind == PIECE_PACKED) {
            open_blocks(p, state, at);
            if (skip)
                copy_words((const u16 *)&raw[at + skip], &raw[at], take);
        } else if (kind == PIECE_SILENCE) {
            clear_words(&raw[at], take);
        } else {
            copy_words(p + PIECE_WORDS, &raw[at], take);
            p += (take + 1) & 0xFFFE;
        }
        at += take;
        p += PIECE_WORDS;
    }
    return p;
}

static s16 *filters(const u16 **factors, u16 flags, s16 *state, s16 *samples)
{
    if (flags & CH_FILTER) {
        s16 *line = samples - 8;
        copy_words((const u16 *)(state + ST_HISTORY), line, 8);
        copy_words((const u16 *)(samples + GAME_PART - 8), state + ST_HISTORY, 8);
        job[0] = A(line);
        job[1] = A(*factors);
        game_filter(job);
        samples = line;
        *factors += 8;
    }
    if (flags & CH_SECOND) {
        job[0] = A(samples);
        job[1] = A(*factors);
        job[2] = A(state + ST_SECOND);
        game_second(job);
        *factors += 4;
    }
    return samples;
}

static void send(const u16 *way, u16 count, const s16 *samples)
{
    for (; count; count--, way += WAY_WORDS) {
        u16 n = way[WAY_BUS];
        used |= (u16)(1u << n);
        job[0] = A(bus(n));
        job[1] = A(samples);
        job[2] = way[WAY_VOLUME];
        job[3] = way[WAY_STEP];
        job[4] = way[WAY_STEP + 1];
        if (job[3] | job[4])
            game_glide(job);
        else
            game_add(job);
    }
}

static void pitch(const u16 *c, s16 *state, s16 *samples)
{
    job[0] = A(raw);
    job[1] = A(samples);
    job[2] = c[CH_FRACTION];
    job[3] = c[CH_PITCH];
    if (c[CH_FLAGS] & CH_NEAREST)
        game_nearest(job);
    else
        game_resample(job);
    copy_words((const u16 *)&raw[c[CH_END]], state + ST_BEFORE, 4);
}

static void channel(const u16 *c)
{
    s16 *state = &history.states[(u16)(c[CH_NUMBER] * ST_WORDS)];
    s16 *samples = room + 8;
    u16 flags = c[CH_FLAGS], ways = c[CH_WAYS] & 0xFF;
    const u16 *rest = c + CH_HEAD;
    if (flags & CH_START)
        clear_words(state, ST_WORDS);
    if (flags & CH_HOLD) {
        u16 i;
        s16 v = state[ST_HOLD];
        for (i = 0; i < GAME_PART; i++)
            samples[i] = v;
    } else {
        const u16 *factors;
        if (flags & CH_READY) {
            copy_words(rest, samples, GAME_PART);
            rest += GAME_PART;
        } else {
            rest = gather(c, state);
            if (error)
                return;
            pitch(c, state, samples);
        }
        factors = rest + (u16)(ways * WAY_WORDS);
        samples = filters(&factors, flags, state, samples);
        state[ST_HOLD] = samples[GAME_PART - 1];
    }
    send(rest, ways, samples);
}

// ---- The delay lines ----

static s16 *line_of(u16 n)
{
    u16 i, at = 0;
    for (i = 0; i < n; i++)
        at += BOX[GAME_ECHO + i * 4];
    return &history.lines[(u16)((at + history.places[n]) * GAME_PART)];
}

static void echo_out(u16 n)
{
    vu16 *e = BOX + GAME_ECHO + n * 4;
    s16 *own = bus(4 + n), *from;
    if (!e[0])
        return;
    if (history.places[n] >= e[0])
        history.places[n] = 0;
    from = line_of(n);
    delayed[0] = history.tails[2 * n];
    delayed[1] = history.tails[2 * n + 1];
    copy_words((const u16 *)from, delayed + 2, GAME_PART);
    history.tails[2 * n] = from[GAME_PART - 2];
    history.tails[2 * n + 1] = from[GAME_PART - 1];
    job[0] = A(own);
    job[1] = A(delayed);
    job[2] = e[2];
    game_scale(job);
    job[0] = A(bus(e[1]));
    job[1] = A(own);
    job[2] = e[3];
    game_add_twice(job);
    used |= (u16)(1u << (4 + n)) | (u16)(1u << e[1]);
}

static void echo_in(u16 n)
{
    vu16 *e = BOX + GAME_ECHO + n * 4;
    if (!e[0])
        return;
    copy_words((const u16 *)bus(4 + n), line_of(n), GAME_PART);
    if (++history.places[n] >= e[0])
        history.places[n] = 0;
}

static void echo_clear(u16 bits)
{
    u16 n, i;
    for (n = 0; n < 4; n++) {
        u16 blocks = BOX[GAME_ECHO + n * 4];
        if (!(bits & (1u << n)))
            continue;
        history.places[n] = 0;
        history.tails[2 * n] = history.tails[2 * n + 1] = 0;
        for (i = 0; i < blocks; i++, history.places[n]++)
            clear_words(line_of(n), GAME_PART);
        history.places[n] = 0;
    }
}

// What lies behind the listener comes out of two speakers in opposite phase.
static void surround_in(void)
{
    u16 i;
    for (i = 0; i < 4; i++)
        job[i] = A(bus(i));
    game_surround(job);
}

static void mix(const u16 *list, u16 result)
{
    const u16 *c = list + LIST_HEAD;
    u16 n = list[LIST_COUNT], i;
    for (i = 0; i < GAME_BUSES; i++)
        if (used & (1u << i))
            clear_words(bus(i), GAME_PART);
    used = 0;
    if (list[LIST_CLEAR])
        echo_clear(list[LIST_CLEAR]);
    for (i = 0; i < 4; i++)
        echo_out(i);
    for (; n; n--) {
        channel(c);
        if (error || c[CH_WORDS] < CH_HEAD)
            break;
        c += c[CH_WORDS];
    }
    if (used & 0xC)
        surround_in();
    job[2] = list[LIST_LEVEL];
    job[0] = result;
    job[1] = A(bus(0));
    game_finish(job);
    job[0] = result + GAME_PART;
    job[1] = A(bus(1));
    game_finish(job);
    for (i = 0; i < 4; i++)
        echo_in(i);
}

void game_init(void)
{
    u16 i;
    for (i = 0; i < GAME_BOX_WORDS; i++)
        BOX[i] = 0;
    clear_words(history.states, GAME_HISTORY_WORDS);
    BOX[GAME_HISTORY_AT] = A(&history);
    used = 0x7FF;
    BOX[GAME_MAGIC] = GAME_MAGIC_VALUE;
}

void game_poll(void)
{
    u16 n = BOX[GAME_DONE], ticks, slot;
    const u16 *list;
    u32 start;
    if (n == BOX[GAME_ASKED])
        return;
    n++;
    slot = n & (GAME_SLOTS - 1);
    list = (const u16 *)(unsigned)(u16)(GAME_LIST + BOX[GAME_STARTS + slot]);
    start = timer_now();
    error = 0;
    mix(list, GAME_RESULTS + (u16)(slot * (2 * GAME_PART)));
    ticks = (u16)((start - timer_now()) >> 6);
    if (error)
        BOX[GAME_ERRORS]++;
    BOX[GAME_TICKS] = ticks;
    if (ticks > BOX[GAME_MOST_TICKS])
        BOX[GAME_MOST_TICKS] = ticks;
    slot = list[LIST_SIGNAL];
    BOX[GAME_DONE] = n;
    if (slot)
        codec_notify();
}
