// What the game's source asks of its host in a few places where the GameCube's own way does not fit: the memory
// behind new and delete, the offsets in files that become pointers, tables whose bytes are turned once.
//
// Several of these follow the public domain code of Dusklight and SwitchWaker (THIRD_PARTY.md).
#include "pc/game_hooks.h"
#include "pc/pc_aspect.h"
#include "port/host.hpp"
#include "port/log.hpp"

#include "JSystem/J3DGraphBase/J3DSys.h"
#include "JSystem/JAudio/JAIBankWave.h"
#include "JSystem/JAudio/JAIBasic.h"
#include "JSystem/JAudio/JAIInitData.h"
#include "JSystem/JKernel/JKRArchive.h"
#include "JSystem/JKernel/JKRHeap.h"
#include "JSystem/JKernel/JKRSolidHeap.h"
#include "JSystem/JKernel/JKRThread.h"
#include "SSystem/SComponent/c_bg_s.h"
#include "SSystem/SComponent/c_bg_w.h"
#include "d/d_meter.h"
#include "dolphin/os.h"
#include "f_op/f_op_msg_mng.h"
#include "helpers/offset_ptr.h"
#include "m_Do/m_Do_audio.h"
#include "pc/game_hooks/jkr_thread.h"

#include <cstring>
#include <malloc.h>

const char* myGetHeapTypeByString(JKRHeap* heap); // m_Do_machine.cpp

// ---- new and delete -----------------------------------------------------------------------------------------------

// The game takes everything from its own heaps. Before they exist, and on the port's own threads, which have none,
// memory comes from the console's; delete knows the difference.
namespace {

constexpr int kAlignment = 8;            // What this compiler expects of new

void* take(std::size_t size, int alignment, JKRHeap* heap) {
    if (heap || JKRHeap::getCurrentHeap()) return JKRHeap::alloc(size, alignment, heap);
    const std::size_t a = std::size_t(alignment < 0 ? -alignment : alignment);
    return a <= 8 ? std::malloc(size ? size : 1) : memalign(a, size ? size : 1);
}
void giveBack(void* memory) {
    if (!memory) return;
    if (JKRHeap* heap = JKRHeap::findFromRoot(memory)) JKRHeap::free(memory, heap);
    else std::free(memory);
}

} // namespace

void* operator new(std::size_t size) { return take(size, kAlignment, nullptr); }
void* operator new(std::size_t size, int alignment) { return take(size, alignment, nullptr); }
void* operator new(std::size_t size, JKRHeap* heap, int alignment) { return take(size, alignment, heap); }
void* operator new[](std::size_t size) { return take(size, kAlignment, nullptr); }
void* operator new[](std::size_t size, int alignment) { return take(size, alignment, nullptr); }
void* operator new[](std::size_t size, JKRHeap* heap, int alignment) { return take(size, alignment, heap); }
void operator delete(void* memory) noexcept { giveBack(memory); }
void operator delete[](void* memory) noexcept { giveBack(memory); }
void operator delete(void* memory, std::size_t) noexcept { giveBack(memory); }
void operator delete[](void* memory, std::size_t) noexcept { giveBack(memory); }

void JKRPcReportAllocFailure(JKRHeap* heap, u32 size, int alignment) {
    // The game measures some objects by filling a heap: those are no failures. Its big heaps are.
    if (heap->getHeapType() != 'EXPH') return;
    static unsigned lines;
    if (++lines > 40) return;
    port::log("no room in %s: %lu bytes at %d; free %ld, largest piece %ld\n", myGetHeapTypeByString(heap), (unsigned long)size, alignment, (long)heap->getTotalFreeSize(), (long)heap->getFreeSize());
}

namespace hooks {
void start() {
    os::carry([]() -> void* { return JKRHeap::getCurrentHeap(); }, [](void* heap) { JKRHeap::sCurrentHeap = static_cast<JKRHeap*>(heap); });
}
} // namespace hooks

// ---- Threads and archives -----------------------------------------------------------------------------------------

void JKRPcThreadListAppend(JSULink<JKRThread>* link) {
    const BOOL on = OSDisableInterrupts();
    JKRThread::getList().append(link);
    OSRestoreInterrupts(on);
}
void JKRPcThreadListRemove(JSULink<JKRThread>* link) {
    const BOOL on = OSDisableInterrupts();
    JKRThread::getList().remove(link);
    OSRestoreInterrupts(on);
}

// An archive's list of files is as the disc has it; where each file lies in memory is kept in a table beside it.
void*& JKRArchive::getFileDataPointer(u32 index) const {
    if (!mFileData || !mArcInfoBlock || index >= mArcInfoBlock->num_file_entries)
        OSPanic(__FILE__, __LINE__, "file %u of an archive with %u", index, mArcInfoBlock ? u32(mArcInfoBlock->num_file_entries) : 0);
    return mFileData[index];
}
bool JKRArchive::initFileDataPointers() {
    if (mFileData) JKRFree(mFileData);
    const u32 count = mArcInfoBlock->num_file_entries, size = (count ? count : 1) * sizeof(void*);
    mFileData = static_cast<void**>(JKRAllocFromHeap(mHeap, size, mMountDirection == MOUNT_DIRECTION_TAIL ? -4 : 4));
    if (!mFileData) return false;
    std::memset(mFileData, 0, size);
    for (u32 i = 0; i < count; ++i) mFiles[i].index = i;
    return true;
}

// ---- Offsets in files ---------------------------------------------------------------------------------------------

// The game turned an offset from the start of a file into a pointer, in its place. Here the offset becomes one from
// the place itself; bit 31 says that it is done, bit 30 is the sign.
bool OffsetPtr::isRelocated() { return value & 0x80000000; }
bool OffsetPtr::setBase(void* base) {
    if (value == 0) OSPanic(__FILE__, __LINE__, "an offset of 0 in a file");
    return setBaseAllowZero(base);
}
bool OffsetPtr::setBaseAllowZero(void* base) {
    if (isRelocated()) return false;
    const s32 way = value - s32(reinterpret_cast<u8*>(this) - static_cast<u8*>(base));
    if (way < -0x40000000 || way > 0x3FFFFFFF) OSPanic(__FILE__, __LINE__, "an offset that leads too far");
    value = way | s32(0x80000000);
    return true;
}

// The collision data of a room or a thing, when it is first used. The places of its corners are read so often that
// they are turned to this processor's order; the other tables stay as they are.
void cBgS_PcConvDzbTables(cBgD_t* d) {
    if (d->m_v_tbl.value.value != 0) d->m_v_tbl.setBase(d);
    d->m_t_tbl.setBase(d);
    d->m_b_tbl.setBase(d);
    d->m_tree_tbl.setBase(d);
    d->m_g_tbl.setBase(d);
    d->m_ti_tbl.setBase(d);
    for (s32 i = 0; i < d->m_g_num; ++i) d->m_g_tbl[i].m_name.setBase(d);
    if (cBgD_Vtx_t* v = d->m_v_tbl)
        for (s32 i = 0; i < d->m_v_num; ++i) be_swap(v[i].x), be_swap(v[i].y), be_swap(v[i].z);
}

// The lists of instruments and sounds in JaiInit.aaf: {offset, size, flags} each, closed by a 0.
JAInter::BankWave::initOnCode_s* JAIPcMakeInitOnCodeTable(BE(u32)* list, int* words) {
    int n = 0;
    while (list[n * 3] != 0) ++n;
    *words = n * 3;
    auto* table = new (JAIBasic::getCurrentJAIHeap(), 0x20) JAInter::BankWave::initOnCode_s[n + 1];
    if (!table) return nullptr;
    for (int i = 0; i < n; ++i) {
        table[i].field_0x0 = reinterpret_cast<u8*>(JAInter::InitData::aafPointer) + list[i * 3];
        table[i].field_0x4 = list[i * 3 + 1];
        table[i].field_0x8 = list[i * 3 + 2];
    }
    table[n].field_0x0 = nullptr;
    table[n].field_0x4 = table[n].field_0x8 = 0;
    return table;
}

// ---- The displays on a wide picture (pc_aspect.h) -----------------------------------------------------------------

short dMeter_pcLerpS16(float v43, float v169) {
    const float v = pc_aspect_lerp(v43, v169);
    return short(v < 0 ? v - 0.5f : v + 0.5f);
}
void dMeter_pcAspectHIO() {
    // Returning to 4:3 must also restore the positions used by new panes.
    g_meter_mapHIO.field_0x8 = dMeter_pcLerpS16(35, -79);
    g_meter_mapHIO.field_0xc = dMeter_pcLerpS16(-180, -256);
    g_meter_mapHIO.field_0x14 = dMeter_pcLerpS16(590, 704);
    g_meterHIO.field_0x50 = dMeter_pcLerpS16(7, 121);
    g_meterHIO.field_0x9c = dMeter_pcLerpS16(0, -114);
}
void dMeter_pcSetAlphaShifted(fopMsgM_pane_class* pane) {
    pane->pane->pcSetMtxTransX(pane->pane->getBounds().i.x + pc_aspect_hud_shift());
    fopMsgM_setAlpha(pane);
}

// Not in this console's C library with the names in use.
extern "C" __attribute__((weak)) char* stpcpy(char* to, const char* from) {
    const std::size_t n = std::strlen(from);
    return static_cast<char*>(std::memcpy(to, from, n + 1)) + n;
}
