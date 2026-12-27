/* The words that load a vertex program, taken once from libctru and then sent as they are at the start of every
 * picture. This file alone touches libctru's shader records, so it alone is built with libctru's small enums. */
#include "program_words.h"
#include "scene_paths.inc"
#include <string.h>

unsigned wwProgramWords(const void* file, unsigned size, unsigned number, u32* out, unsigned room, u32* entry)
{
	DVLB_s* all = DVLB_ParseFile((u32*)file, size);
	if (!all)
		return 0;
	if (number >= all->numDVLE || all->DVLP.codeSize != originalWords ||
	    memcmp(all->DVLP.codeData, vertexCode, originalWords * sizeof(u32))) {
		DVLB_Free(all);
		return 0;
	}
	/* All entries share the assembled operand descriptors. libctru emits one upload. */
	u32* original = all->DVLP.codeData;
	all->DVLP.codeData = vertexCode;
	all->DVLP.codeSize = sizeof vertexCode / sizeof *vertexCode;
	shaderProgram_s program;
	shaderProgramInit(&program);
	shaderProgramSetVsh(&program, &all->DVLE[number]);
	u32 *kept, keptSize, keptOffset, used = 0;
	GPUCMD_GetBuffer(&kept, &keptSize, &keptOffset);
	GPUCMD_SetBuffer(out, room, 0);
	shaderProgramUse(&program);
	GPUCMD_GetBuffer(0, 0, &used);
	GPUCMD_SetBuffer(kept, keptSize, keptOffset);
	*entry = 0x7FFF0000 | (all->DVLE[number].mainOffset & 0xFFFF);
	shaderProgramFree(&program);
	all->DVLP.codeData = original;
	all->DVLP.codeSize = originalWords;
	DVLB_Free(all);
	return used;
}
