// The parts of sound on their way to the 3DS's sound chip and back (Source/dsp/game_protocol.h). Nothing in here knows
// the console: the chip's memory, the lock and the messages come from outside (Source/platforms/3ds/system/sound.cpp,
// on the Mac Tools/dsp/flow.cpp).
#ifndef WW_PORT_CHIP_QUEUE_HPP
#define WW_PORT_CHIP_QUEUE_HPP

#include "port/mixer.hpp"
#include "../../../dsp/game_protocol.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

namespace mixer {

class ChipQueue {
public:
    static constexpr unsigned kRoom = GAME_LIST_WORDS - 512;
    alignas(4) u16 list[kRoom];                  // The part being written; free again when its message has gone out
    std::atomic<bool> on{};                      // The chip mixes
    unsigned mostTicks = 0, lost = 0, errors = 0;

    // The chip's program has just started, at the beginning or after the HOME Menu. `box`: GAME_BOX in its memory.
    bool setUp(volatile u16* box) {
        box_ = box;
        if (box_[GAME_MAGIC] != GAME_MAGIC_VALUE || !curve()) return false;
        alignas(4) u16 room[256];
        u16 factors[32];
        packedFactors(factors);
        std::memcpy(room, factors, sizeof factors), copy(GAME_PACKED, room, 32);
        std::memcpy(room, curve(), sizeof room), copy(GAME_CURVE, room, 256);
        sent_ = fetched_ = box_[GAME_DONE];
        end_ = 0, quiet_ = 0;
        box_[kCookie] = 1;
        return true;
    }
    bool begunAnew() const { return !box_[kCookie] && box_[GAME_MAGIC] == GAME_MAGIC_VALUE; }
    bool idle() const { return fetched_ == sent_ && !waits_.words; }
    unsigned asked() const { return box_[GAME_ASKED]; }
    unsigned done() const { return box_[GAME_DONE]; }
    unsigned magic() const { return box_[GAME_MAGIC]; }

    // A clean sleep is taken at a part boundary. The queue is separate from
    // this history: a pending result must never be replayed as a new one.
    struct History { alignas(4) u16 data[GAME_HISTORY_WORDS]; };
    bool saveHistory(History& history) const {
        const unsigned at = historyAddress();
        if (!at) return false;
        const volatile u16* src = word(at);
        for (unsigned i = 0; i < GAME_HISTORY_WORDS; ++i) history.data[i] = src[i];
        return true;
    }
    bool restoreHistory(const History& history) {
        const unsigned at = historyAddress();
        if (!at) return false;
        volatile u16* dst = word(at);
        for (unsigned i = 0; i < GAME_HISTORY_WORDS; ++i) dst[i] = history.data[i];
        return true;
    }

    // The list is finished. True: the message for it is due now. Otherwise it goes out with fetch().
    bool post(unsigned words, s16* left, s16* right, bool last, bool defer = false) {
        waits_ = {words, left, right, last};
        return !defer && on && send() && !last;
    }

    // What the chip has finished meanwhile. Returns the messages that are due. `quiet`: a tenth of a second without a
    // sign of it. `setUpAgain` is called when its program has begun anew.
    template<class SetUpAgain> unsigned fetch(bool quiet, SetUpAgain&& setUpAgain) {
        unsigned messages = 0;
        if (on && fetched_ != sent_) {
            u16 done = box_[kCookie] ? u16(box_[GAME_DONE]) : fetched_;
            const bool nonsense = u16(done - fetched_) > u16(sent_ - fetched_);
            if (nonsense) done = fetched_;
            quiet_ = done != fetched_ ? 0 : quiet_ + quiet;
            while (fetched_ != done) messages += finish(reinterpret_cast<const volatile u32*>(word(GAME_RESULTS + u16(fetched_ + 1) % GAME_SLOTS * GAME_PART * 2)));
            mostTicks = std::max<unsigned>(mostTicks, box_[GAME_MOST_TICKS]), errors = box_[GAME_ERRORS];
            if (quiet && begunAnew()) {
                while (fetched_ != sent_) messages += finish(nullptr);
                if (!setUpAgain()) on = false;
            } else if (nonsense || quiet_ >= 20) {
                on = false;
                while (fetched_ != sent_) messages += finish(nullptr);
            }
        } else if (on && begunAnew() && !setUpAgain()) on = false;
        if (waits_.words) {
            const bool last = waits_.last;
            if (!on) {
                std::memset(waits_.left, 0, GAME_PART * 2), std::memset(waits_.right, 0, GAME_PART * 2);
                waits_.words = 0, ++lost, ++messages;
            } else messages += send() && !last;
        }
        return messages;
    }
    unsigned takeMost() {
        const unsigned most = mostTicks;
        mostTicks = 0, box_[GAME_MOST_TICKS] = 0;
        return most;
    }

private:
    static constexpr unsigned kCookie = 6;       // A free word of the box: gone when the program has begun anew
    volatile u16* box_ = nullptr;
    struct { u16 at; s16 *left, *right; bool last; } way_[GAME_SLOTS]{};
    struct { unsigned words; s16 *left, *right; bool last; } waits_{};
    u16 sent_ = 0, fetched_ = 0, end_ = 0;
    unsigned quiet_ = 0;

    volatile u16* word(unsigned at) const { return box_ + (int(at) - GAME_BOX); }
    unsigned historyAddress() const {
        if (!box_ || sent_ != fetched_ || magic() != GAME_MAGIC_VALUE || asked() != done()) return 0;
        const unsigned at = box_[GAME_HISTORY_AT];
        return at >= 0x1000 && at + GAME_HISTORY_WORDS <= GAME_RESULTS ? at : 0;
    }
    void copy(unsigned at, const u16* from, unsigned words) {
        volatile u32* const to = reinterpret_cast<volatile u32*>(word(at));
        const u32* const f = reinterpret_cast<const u32*>(from);
        for (unsigned i = 0; i < (words + 1) / 2; ++i) to[i] = f[i];
    }
    // The chip's memory is a ring for the lists. False: no room yet.
    bool send() {
        if (begunAnew()) return false;           // fetch() sees to it
        const unsigned flying = u16(sent_ - fetched_), words = (waits_.words + 1) & ~1u;
        if (flying >= GAME_SLOTS - 1) return false;
        unsigned at = end_;
        if (!flying) at = 0;
        else if (const unsigned first = way_[u16(fetched_ + 1) % GAME_SLOTS].at; at > first) {
            if (at + words > GAME_LIST_WORDS) {
                if (words > first) return false;
                at = 0;
            }
        } else if (at + words > first) return false;
        copy(GAME_LIST + at, list, words);
        if (list[LIST_CLEAR] || !flying) {
            u16 lines[16];
            describeEcho(lines);
            alignas(4) u16 room[16];
            std::memcpy(room, lines, sizeof room), copy(GAME_BOX + GAME_ECHO, room, 16);
        }
        const u16 n = u16(sent_ + 1);
        way_[n % GAME_SLOTS] = {u16(at), waits_.left, waits_.right, waits_.last};
        box_[GAME_STARTS + n % GAME_SLOTS] = u16(at);
        std::atomic_thread_fence(std::memory_order_seq_cst); // The list before the word that lets it go
        box_[GAME_ASKED] = n;
        sent_ = n, end_ = u16(at + words), waits_.words = 0;
        return true;
    }
    // True: its frame is complete.
    bool finish(const volatile u32* from) {
        const auto& w = way_[++fetched_ % GAME_SLOTS];
        int peak = 0;
        if (from) {
            alignas(4) u32 room[GAME_PART];
            for (unsigned i = 0; i < GAME_PART; ++i) room[i] = from[i];
            for (const s16* v = reinterpret_cast<const s16*>(room), *e = v + GAME_PART * 2; v != e; ++v) peak = std::max(peak, std::abs(int(*v)));
            std::memcpy(w.left, room, GAME_PART * 2), std::memcpy(w.right, room + GAME_PART / 2, GAME_PART * 2);
        } else ++lost, std::memset(w.left, 0, GAME_PART * 2), std::memset(w.right, 0, GAME_PART * 2);
        heard(peak);
        return w.last;
    }
};

} // namespace mixer

#endif // WW_PORT_CHIP_QUEUE_HPP
