// The GameCube's threads on the console's own.
//
// The game's threads all run on core 0 with the order of their priorities kept. That core runs the highest thread
// that is ready and never divides time between equal ones, which is the GameCube's rule too: what the game expects
// of its threads needs no imitation. Queues, messages, mutexes and conditions follow the SDK's own construction, a
// thread sleeping on a queue, on top of one lock that stands for "interrupts disabled".
//
// A thread cannot be stopped or ended from outside on this console. Suspending and cancelling take effect the next
// time the thread sleeps, sends or receives; who cancels waits until the thread has ended.
#include "port/log.hpp"
#include "port/host.hpp"

#include <dolphin/os.h>

extern "C" {
#include <3ds/svc.h>
#include <3ds/synchronization.h>
#include <3ds/thread.h>
}

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

extern "C" { OSThreadQueue __OSActiveThreadQueue; }

namespace {

constexpr int kNormal = 0x30;            // The console's priority of the game's 16, the main thread's
constexpr std::size_t kSmallestStack = 32 * 1024; // File and text functions of this console need more than the game's threads had
constexpr int kAlarmPriority = 0x1A;
constexpr unsigned kMostWoken = 32, kGuests = 16;

// Lives where the GameCube kept the thread's registers.
struct Host {
    Thread handle;
    LightEvent wake;
    void* (*function)(void*);
    void* parameter;
    void* carried;
    int core;
    bool holds;                          // "Interrupts are disabled" for this thread
    bool cancelled;
    bool made;
    unsigned mutexes;                    // It holds
};
static_assert(sizeof(Host) <= sizeof(OSContext));
Host& host(OSThread* t) { return *reinterpret_cast<Host*>(t->context.storage); }

OSThread gMain;
OSThread gGuest[kGuests];                // Threads of the port that call the game's functions
unsigned gGuests;
thread_local OSThread* tCurrent;
LightLock gLock = 1;
OSThread* gWoken[kMostWoken];            // To be woken as soon as the lock is free
unsigned gWokenCount;
Thread gEnded[16];                       // Their memory is given back by the next one who makes a thread
unsigned gEndedCount;
os::Capture gCapture;
os::Apply gApply;
int gNextCore = 0;

OSThread* current() {
    if (tCurrent) return tCurrent;
    LightLock_Lock(&gLock);
    OSThread* t = gGuests < kGuests ? &gGuest[gGuests++] : &gGuest[kGuests - 1];
    LightLock_Unlock(&gLock);
    LightEvent_Init(&host(t).wake, RESET_ONESHOT);
    t->state = OS_THREAD_STATE_RUNNING;
    t->priority = t->base = OS_PRIORITY_MIN;
    return tCurrent = t;
}

bool hold() {                            // True if it was free
    Host& h = host(current());
    if (h.holds) return false;
    LightLock_Lock(&gLock);
    h.holds = true;
    return true;
}

// Whoever was woken meanwhile is only told now: it would otherwise run at once and wait for the lock.
void release() {
    Host& h = host(tCurrent);
    if (!h.holds) return;
    OSThread* woken[kMostWoken];
    const unsigned count = gWokenCount;
    for (unsigned i = 0; i < count; ++i) woken[i] = gWoken[i];
    gWokenCount = 0;
    h.holds = false;
    LightLock_Unlock(&gLock);
    for (unsigned i = 0; i < count; ++i) LightEvent_Signal(&host(woken[i]).wake);
}

struct Held {                            // The lock for a block
    bool was = hold();
    ~Held() { if (was) release(); }
};

int priorityOf(OSPriority p) { return std::clamp(kNormal + int(p) - 16, 0x19, 0x3F); }

void enqueue(OSThreadQueue* q, OSThread* t) {   // Behind those of the same priority
    OSThread* next = q->head;
    while (next && next->priority <= t->priority) next = next->link.next;
    OSThread* prev = next ? next->link.prev : q->tail;
    t->link = {next, prev};
    (prev ? prev->link.next : q->head) = t;
    (next ? next->link.prev : q->tail) = t;
    t->queue = q;
}
void dequeue(OSThread* t) {
    OSThreadQueue* q = t->queue;
    if (!q) return;
    (t->link.prev ? t->link.prev->link.next : q->head) = t->link.next;
    (t->link.next ? t->link.next->link.prev : q->tail) = t->link.prev;
    t->link = {};
    t->queue = nullptr;
}
void wakeLater(OSThread* t) {
    if (gWokenCount < kMostWoken) gWoken[gWokenCount++] = t;
    else LightEvent_Signal(&host(t).wake);
}

void activeAdd(OSThread* t) {
    t->linkActive = {nullptr, __OSActiveThreadQueue.tail};
    (__OSActiveThreadQueue.tail ? __OSActiveThreadQueue.tail->linkActive.next : __OSActiveThreadQueue.head) = t;
    __OSActiveThreadQueue.tail = t;
}
void activeRemove(OSThread* t) {
    (t->linkActive.prev ? t->linkActive.prev->linkActive.next : __OSActiveThreadQueue.head) = t->linkActive.next;
    (t->linkActive.next ? t->linkActive.next->linkActive.prev : __OSActiveThreadQueue.tail) = t->linkActive.prev;
    t->linkActive = {};
}

// With the lock held: waits until something signals this thread, then holds the lock again.
void pauseHere(OSThread* self) {
    release();
    LightEvent_Wait(&host(self).wake);
    hold();
}

[[noreturn]] void end(OSThread* self, void* value) { // With the lock held
    self->val = value;
    activeRemove(self);
    dequeue(self);
    if (self->attr & OS_THREAD_ATTR_DETACH) self->state = 0;
    else self->state = OS_THREAD_STATE_MORIBUND;
    while (OSThread* t = self->queueJoin.head) dequeue(t), t->state = OS_THREAD_STATE_READY, wakeLater(t);
    if (gEndedCount < std::size(gEnded)) gEnded[gEndedCount++] = host(self).handle;
    // From here on the record may be gone: whoever waited is free to give its memory back.
    OSThread* woken[kMostWoken];
    const unsigned count = gWokenCount;
    for (unsigned i = 0; i < count; ++i) woken[i] = gWoken[i];
    gWokenCount = 0;
    static OSThread nobody;
    tCurrent = &nobody;
    LightLock_Unlock(&gLock);
    for (unsigned i = 0; i < count; ++i) LightEvent_Signal(&host(woken[i]).wake);
    threadExit(0);
}

// Where a cancelled thread ends and a suspended one stays. With the lock held.
void checkpoint(OSThread* self) {
    if (self == &gMain) return;
    while (self->suspend > 0 && !host(self).cancelled) pauseHere(self);
    if (host(self).cancelled && !host(self).mutexes) end(self, reinterpret_cast<void*>(-1));
}

void run(void* argument) {
    auto* self = static_cast<OSThread*>(argument);
    tCurrent = self;
    Host& h = host(self);
    hold();
    self->state = OS_THREAD_STATE_READY;
    checkpoint(self);
    self->state = OS_THREAD_STATE_RUNNING;
    release();
    port::catchCrashes();
    if (gApply) gApply(h.carried);
    OSExitThread(h.function(h.parameter));
}

} // namespace

namespace os {

void startThreads() {
    tCurrent = &gMain;
    LightEvent_Init(&host(&gMain).wake, RESET_ONESHOT);
    host(&gMain).made = true;
    gMain.state = OS_THREAD_STATE_RUNNING;
    gMain.priority = gMain.base = 16;
    MemInfo memory{};
    PageInfo page{};
    int here;
    if (R_SUCCEEDED(svcQueryMemory(&memory, &page, u32(&here)))) {
        gMain.stackEnd = reinterpret_cast<u8*>(memory.base_addr);
        gMain.stackBase = gMain.stackEnd + memory.size;
    }
    svcSetThreadPriority(CUR_THREAD_HANDLE, kNormal);
    activeAdd(&gMain);
}

void carry(Capture capture, Apply apply) { gCapture = capture, gApply = apply; }
void nextThreadOn(int core) { gNextCore = core; }

void describeThreads(void (*line)(const char*)) {
    for (OSThread* t = __OSActiveThreadQueue.head; t; t = t->linkActive.next) {
        char text[128];
        std::snprintf(text, sizeof text, "thread %p function %p priority %ld state %u suspended %ld queue %p\n", static_cast<void*>(t),
            reinterpret_cast<void*>(host(t).function), long(t->priority), unsigned(t->state), long(t->suspend), static_cast<void*>(t->queue));
        line(text);
    }
}

} // namespace os

extern "C" {

OSThread* pc_main_thread(void) { return &gMain; }
OSThread* OSGetCurrentThread(void) { return current(); }

BOOL OSDisableInterrupts(void) { return hold(); }
BOOL OSEnableInterrupts(void) {
    const BOOL was = !host(current()).holds;
    release();
    return was;
}
BOOL OSRestoreInterrupts(BOOL level) {
    const BOOL was = !host(current()).holds;
    if (level) release();
    else hold();
    return was;
}
// Only memory statistics use these, on the main thread.
s32 OSDisableScheduler(void) { return 0; }
s32 OSEnableScheduler(void) { return 0; }

BOOL OSCreateThread(OSThread* t, void* (*function)(void*), void* parameter, void* stack, u32 stackSize, OSPriority priority, u16 attr) {
    if (priority < OS_PRIORITY_MIN || priority > OS_PRIORITY_MAX) return FALSE;
    Held held;
    while (gEndedCount) {                // Ended threads give their memory back here
        const Thread ended = gEnded[--gEndedCount];
        release();
        threadJoin(ended, U64_MAX);
        threadFree(ended);
        hold();
    }
    std::memset(t, 0, sizeof *t);
    Host& h = host(t);
    LightEvent_Init(&h.wake, RESET_ONESHOT);
    h.function = function;
    h.parameter = parameter;
    h.core = gNextCore;
    h.made = true;
    gNextCore = 0;
    t->state = OS_THREAD_STATE_READY;
    t->attr = attr & OS_THREAD_ATTR_DETACH;
    t->suspend = 1;
    t->priority = t->base = priority;
    t->stackBase = static_cast<u8*>(stack);
    t->stackEnd = t->stackBase - stackSize;
    if (t->stackEnd) *reinterpret_cast<u32*>(t->stackEnd) = OS_THREAD_STACK_MAGIC;
    activeAdd(t);
    // The game's own stack memory stays unused.
    h.handle = threadCreate(run, t, std::max<std::size_t>(kSmallestStack, stackSize), priorityOf(priority), h.core, false);
    if (h.handle) return TRUE;
    port::log("OSCreateThread: the console makes no thread for %p\n", reinterpret_cast<void*>(function));
    activeRemove(t);
    t->state = 0;
    return FALSE;
}

void OSExitThread(void* value) {
    OSThread* self = current();
    hold();
    end(self, value);
}

void OSCancelThread(OSThread* t) {
    OSThread* self = current();
    if (t == self) OSExitThread(reinterpret_cast<void*>(-1));
    Held held;
    if (!t->state || t->state == OS_THREAD_STATE_MORIBUND) return;
    host(t).cancelled = true;
    wakeLater(t);
    while (t->state && t->state != OS_THREAD_STATE_MORIBUND) {
        self->state = OS_THREAD_STATE_WAITING;
        enqueue(&t->queueJoin, self);
        while (self->state == OS_THREAD_STATE_WAITING) pauseHere(self);
        self->state = OS_THREAD_STATE_RUNNING;
    }
    if (t->state == OS_THREAD_STATE_MORIBUND) t->state = 0;
}

BOOL OSJoinThread(OSThread* t, void** value) {
    Held held;
    if (!(t->attr & OS_THREAD_ATTR_DETACH) && t->state && t->state != OS_THREAD_STATE_MORIBUND) OSSleepThread(&t->queueJoin);
    if (t->state != OS_THREAD_STATE_MORIBUND) return FALSE;
    if (value) *value = t->val;
    t->state = 0;
    return TRUE;
}

void OSDetachThread(OSThread* t) {
    Held held;
    t->attr |= OS_THREAD_ATTR_DETACH;
    if (t->state == OS_THREAD_STATE_MORIBUND) t->state = 0;
    OSWakeupThread(&t->queueJoin);
}

BOOL OSIsThreadTerminated(OSThread* t) { return !t->state || t->state == OS_THREAD_STATE_MORIBUND; }
BOOL OSIsThreadSuspended(OSThread* t) { return t->suspend > 0; }
void OSYieldThread(void) { svcSleepThread(0); }

s32 OSResumeThread(OSThread* t) {
    Held held;
    const s32 was = t->suspend;
    if (was <= 0) return was;
    if (--t->suspend == 0) {
        if (gCapture && !host(t).carried) host(t).carried = gCapture();
        wakeLater(t);
    }
    return was;
}

s32 OSSuspendThread(OSThread* t) {
    Held held;
    const s32 was = t->suspend++;
    if (t == current()) {
        t->state = OS_THREAD_STATE_READY;
        checkpoint(t);
        t->state = OS_THREAD_STATE_RUNNING;
    }
    return was;
}

BOOL OSSetThreadPriority(OSThread* t, OSPriority priority) {
    if (priority < OS_PRIORITY_MIN || priority > OS_PRIORITY_MAX) return FALSE;
    t->priority = t->base = priority;
    if (t == current()) svcSetThreadPriority(CUR_THREAD_HANDLE, priorityOf(priority));
    else if (host(t).handle) svcSetThreadPriority(threadGetHandle(host(t).handle), priorityOf(priority));
    return TRUE;
}
OSPriority OSGetThreadPriority(OSThread* t) { return t->base; }
OSSwitchThreadCallback OSSetSwitchThreadCallback(OSSwitchThreadCallback) { return nullptr; } // Each thread keeps its own heap: os::carry
s32 OSCheckActiveThreads(void) { return 0; }

void OSInitThreadQueue(OSThreadQueue* q) { q->head = q->tail = nullptr; }

void OSSleepThread(OSThreadQueue* q) {
    OSThread* self = current();
    Held held;
    checkpoint(self);
    self->state = OS_THREAD_STATE_WAITING;
    enqueue(q, self);
    while (self->state == OS_THREAD_STATE_WAITING) {
        pauseHere(self);
        if (host(self).cancelled && !host(self).mutexes) end(self, reinterpret_cast<void*>(-1));
    }
    self->state = OS_THREAD_STATE_RUNNING;
    checkpoint(self);
}

void OSWakeupThread(OSThreadQueue* q) {
    if (!q->head) return;
    Held held;
    while (OSThread* t = q->head) {
        dequeue(t);
        t->state = OS_THREAD_STATE_READY;
        wakeLater(t);
    }
}

// ---- Messages ---------------------------------------------------------------------------------------------------

void OSInitMessageQueue(OSMessageQueue* mq, OSMessage* messages, s32 count) {
    std::memset(mq, 0, sizeof *mq);
    mq->msgArray = messages;
    mq->msgCount = count;
}

static BOOL send(OSMessageQueue* mq, OSMessage message, s32 flags, bool first) {
    Held held;
    while (mq->usedCount >= mq->msgCount) {
        if (!(flags & OS_MESSAGE_BLOCK)) return FALSE;
        OSSleepThread(&mq->queueSend);
    }
    if (first) {
        mq->firstIndex = (mq->firstIndex + mq->msgCount - 1) % mq->msgCount;
        mq->msgArray[mq->firstIndex] = message;
    } else mq->msgArray[(mq->firstIndex + mq->usedCount) % mq->msgCount] = message;
    ++mq->usedCount;
    OSWakeupThread(&mq->queueReceive);
    return TRUE;
}
BOOL OSSendMessage(OSMessageQueue* mq, OSMessage message, s32 flags) { return send(mq, message, flags, false); }
BOOL OSJamMessage(OSMessageQueue* mq, OSMessage message, s32 flags) { return send(mq, message, flags, true); }

BOOL OSReceiveMessage(OSMessageQueue* mq, OSMessage* message, s32 flags) {
    Held held;
    while (!mq->usedCount) {
        if (!(flags & OS_MESSAGE_BLOCK)) return FALSE;
        OSSleepThread(&mq->queueReceive);
    }
    if (message) *message = mq->msgArray[mq->firstIndex];
    mq->firstIndex = (mq->firstIndex + 1) % mq->msgCount;
    --mq->usedCount;
    OSWakeupThread(&mq->queueSend);
    return TRUE;
}

// ---- Mutexes and conditions --------------------------------------------------------------------------------------

void OSInitMutex(OSMutex* m) { std::memset(m, 0, sizeof *m); }

void OSLockMutex(OSMutex* m) {
    OSThread* self = current();
    Held held;
    while (m->thread && m->thread != self) {
        // Not OSSleepThread: a thread is neither cancelled nor suspended between a lock and what it protects.
        self->state = OS_THREAD_STATE_WAITING;
        enqueue(&m->queue, self);
        while (self->state == OS_THREAD_STATE_WAITING) pauseHere(self);
        self->state = OS_THREAD_STATE_RUNNING;
    }
    if (!m->thread) ++host(self).mutexes;
    m->thread = self;
    ++m->count;
}

BOOL OSTryLockMutex(OSMutex* m) {
    OSThread* self = current();
    Held held;
    if (m->thread && m->thread != self) return FALSE;
    if (!m->thread) ++host(self).mutexes;
    m->thread = self;
    ++m->count;
    return TRUE;
}

void OSUnlockMutex(OSMutex* m) {
    OSThread* self = current();
    Held held;
    if (m->thread != self || --m->count) return;
    m->thread = nullptr;
    --host(self).mutexes;
    OSWakeupThread(&m->queue);
}

void OSInitCond(OSCond* c) { std::memset(c, 0, sizeof *c); }

void OSWaitCond(OSCond* c, OSMutex* m) {
    OSThread* self = current();
    Held held;
    if (m->thread != self) return;
    const s32 count = m->count;
    m->count = 0;
    m->thread = nullptr;
    --host(self).mutexes;
    OSWakeupThread(&m->queue);
    OSSleepThread(&c->queue);
    OSLockMutex(m);
    m->count = count;
}
void OSSignalCond(OSCond* c) { OSWakeupThread(&c->queue); }

// ---- Alarms -------------------------------------------------------------------------------------------------------
//
// One thread above all others of the game stands for the clock's interrupt: handlers run with the lock held.

static OSAlarm* sAlarms;                 // The earliest first
static LightEvent sAlarmsChanged;
static bool sAlarmThread;

static void insertAlarm(OSAlarm* a) {
    OSAlarm *next = sAlarms, *prev = nullptr;
    while (next && next->fire <= a->fire) prev = next, next = next->next;
    a->prev = prev, a->next = next;
    (prev ? prev->next : sAlarms) = a;
    if (next) next->prev = a;
}
static void removeAlarm(OSAlarm* a) {
    (a->prev ? a->prev->next : sAlarms) = a->next;
    if (a->next) a->next->prev = a->prev;
    a->prev = a->next = nullptr;
}

static void alarms(void*) {
    static OSContext context;
    for (;;) {
        s64 wait = -1;                   // Nanoseconds; none: until something changes
        {
            Held held;
            for (;;) {
                const OSTime now = OSGetTime();
                OSAlarm* a = sAlarms;
                if (!a) break;
                if (a->fire > now) {
                    wait = (a->fire - now) * 2000 / (OS_TIMER_CLOCK / 500000);
                    break;
                }
                const OSAlarmHandler handler = a->handler;
                removeAlarm(a);
                if (a->period > 0) {
                    a->fire += std::max<OSTime>(1, (now - a->fire) / a->period + 1) * a->period;
                    insertAlarm(a);
                } else a->handler = nullptr;
                if (handler) handler(a, &context);
            }
        }
        if (wait < 0) LightEvent_Wait(&sAlarmsChanged);
        else LightEvent_WaitTimeout(&sAlarmsChanged, wait + 1000);
    }
}

void OSInitAlarm(void) {}
void OSCreateAlarm(OSAlarm* a) { std::memset(a, 0, sizeof *a); }

static void setAlarm(OSAlarm* a, OSTime fire, OSTime period, OSAlarmHandler handler) {
    {
        Held held;
        if (!sAlarmThread) {
            LightEvent_Init(&sAlarmsChanged, RESET_ONESHOT);
            sAlarmThread = threadCreate(alarms, nullptr, 16 * 1024, kAlarmPriority, 0, true) != nullptr;
        }
        if (a->handler) removeAlarm(a);
        a->handler = handler;
        a->fire = fire;
        a->period = period;
        insertAlarm(a);
    }
    LightEvent_Signal(&sAlarmsChanged);
}
void OSSetAlarm(OSAlarm* a, OSTime tick, OSAlarmHandler handler) { setAlarm(a, OSGetTime() + tick, 0, handler); }
void OSSetAbsAlarm(OSAlarm* a, OSTime time, OSAlarmHandler handler) { setAlarm(a, time, 0, handler); }
void OSSetPeriodicAlarm(OSAlarm* a, OSTime start, OSTime period, OSAlarmHandler handler) { setAlarm(a, start, period, handler); }
void OSCancelAlarm(OSAlarm* a) {
    Held held;
    if (!a->handler) return;
    removeAlarm(a);
    a->handler = nullptr;
}
void OSSetAlarmTag(OSAlarm* a, u32 tag) { a->tag = tag; }
void OSCancelAlarms(u32 tag) {
    Held held;
    for (OSAlarm* a = sAlarms; a;) {
        OSAlarm* next = a->next;
        if (a->tag == tag) OSCancelAlarm(a);
        a = next;
    }
}
BOOL OSCheckAlarmQueue(void) { return TRUE; }

} // extern "C"
