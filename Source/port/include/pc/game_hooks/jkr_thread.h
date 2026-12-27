#ifndef PC_GAME_HOOKS_JKR_THREAD_H
#define PC_GAME_HOOKS_JKR_THREAD_H

// JKRThread's list of threads, changed with "interrupts" off. Source/port/src/hooks.cpp.
class JKRThread;
template <typename T> class JSULink;

void JKRPcThreadListAppend(JSULink<JKRThread>* link);
void JKRPcThreadListRemove(JSULink<JKRThread>* link);

#endif /* PC_GAME_HOOKS_JKR_THREAD_H */
