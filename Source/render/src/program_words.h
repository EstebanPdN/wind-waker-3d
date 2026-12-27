#ifndef WW_RENDER_PROGRAM_WORDS_H
#define WW_RENDER_PROGRAM_WORDS_H

#include <3ds.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Program `number` of an assembled file: returns how many words `out` got, 0 on failure. `entry` receives the value of
 * the register that chooses between programs of one file. */
unsigned wwProgramWords(const void* file, unsigned size, unsigned number, u32* out, unsigned room, u32* entry);

#ifdef __cplusplus
}
#endif

#endif
