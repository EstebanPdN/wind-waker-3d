//
// Reads files into memory. On this console nothing in the game's data is compressed (the converter unpacks it), so
// what is left of the original unit is one read. Images and vertices are read by the GPU where they lie, and the
// converter places them in steps of 0x80 bytes from the start of a file: that is how a file must lie in memory.
//

#include "JSystem/JSystem.h" // IWYU pragma: keep

#include "JSystem/JKernel/JKRDvdRipper.h"
#include "JSystem/JKernel/JKRDecomp.h"
#include "JSystem/JKernel/JKRDvdFile.h"
#include "dolphin/vi/vi.h"
#include "global.h"

/* 802BCD4C-802BCE00       .text loadToMainRAM__12JKRDvdRipperFPCcPUc15JKRExpandSwitchUlP7JKRHeapQ212JKRDvdRipper15EAllocDirectionUlPi */
void* JKRDvdRipper::loadToMainRAM(const char* name, u8* dst, JKRExpandSwitch expandSwitch, u32 dstLength, JKRHeap* heap, EAllocDirection allocDirection, u32 offset, int* pCompression) {
    JKRDvdFile file;
    if (!file.open(name)) {
        return NULL;
    }
    return loadToMainRAM(&file, dst, expandSwitch, dstLength, heap, allocDirection, offset, pCompression);
}

/* 802BCE00-802BCEB4       .text loadToMainRAM__12JKRDvdRipperFlPUc15JKRExpandSwitchUlP7JKRHeapQ212JKRDvdRipper15EAllocDirectionUlPi */
void* JKRDvdRipper::loadToMainRAM(s32 entryNumber, u8* dst, JKRExpandSwitch expandSwitch, u32 dstLength, JKRHeap* heap, EAllocDirection allocDirection, u32 offset, int* pCompression) {
    JKRDvdFile file;
    if (!file.open(entryNumber)) {
        return NULL;
    }
    return loadToMainRAM(&file, dst, expandSwitch, dstLength, heap, allocDirection, offset, pCompression);
}

bool JKRDvdRipper::errorRetry = true;

/* 802BCEB4-802BD324       .text loadToMainRAM__12JKRDvdRipperFP10JKRDvdFilePUc15JKRExpandSwitchUlP7JKRHeapQ212JKRDvdRipper15EAllocDirectionUlPi */
void* JKRDvdRipper::loadToMainRAM(JKRDvdFile* dvdFile, u8* dst, JKRExpandSwitch, u32 dstLength, JKRHeap* heap, EAllocDirection allocDirection, u32 offset, int* pCompression) {
    if (pCompression) {
        *pCompression = COMPRESSION_NONE;
    }

    u32 size = ALIGN_NEXT(dvdFile->getFileSize(), 32) - offset;
    bool hasAllocated = false;
    if (dst == NULL) {
        dst = (u8*)JKRAllocFromHeap(heap, size, allocDirection == ALLOC_DIRECTION_FORWARD ? 0x80 : -0x80);
        hasAllocated = true;
    }
    if (dst == NULL) {
        return NULL;
    }

    if (dstLength != 0 && dstLength < size) {
        size = dstLength;
    }
    while (DVDReadPrio(dvdFile->getFileInfo(), dst, size, (s32)offset, 2) < 0) {
        if (!isErrorRetry()) {
            if (hasAllocated) {
                JKRFree(dst);
            }
            return NULL;
        }
        VIWaitForRetrace();
    }
    return dst;
}

JSUList<JKRDMCommand> JKRDvdRipper::sDvdAsyncList;
u32 JKRDvdRipper::sSzpBufferSize = 0x00000400;
