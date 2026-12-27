#ifndef PC_GAME_HOOKS_JKR_HEAP_H
#define PC_GAME_HOOKS_JKR_HEAP_H

// Included by JKRHeap.h after class JKRHeap. A block that cannot be had, after the heap is unlocked: a line for the
// log. Many callers handle it themselves, so it never stops the game. Source/port/src/hooks.cpp.
void JKRPcReportAllocFailure(JKRHeap* heap, u32 size, int alignment);

#endif /* PC_GAME_HOOKS_JKR_HEAP_H */
