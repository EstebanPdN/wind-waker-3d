// Does cBgW make the same planes, lists and boxes as the original's loops?
//
// Random collision files (blocks of boxes, sheets and slivers under a random tree) go through cBgW::CalcPlane,
// ClassifyPlane and MakeNodeTree, and through the loops as the game was written, kept below. Every byte has to agree.
//
//   clang++ -std=gnu++20 -O2 -w -ffp-contract=off -DTARGET_PC=1 -DVERSION=2 -DDUSK_TARGET_3DS=1 -DNDEBUG=1 \
//     -DMTX_USE_PS=1 -include Source/port/include/pc/cos_pc_config.h -include Source/sdk/include/cos_sdk_extras.h \
//     -ISource/render/include -ISource/port/include -ISource/sdk/include -ISource/extern/aurora/include \
//     -ISource/game/include Tools/checks/planes.cpp -o planes && ./planes
#include "../../Source/game/src/SSystem/SComponent/c_bg_w.cpp"
#include "../../Source/game/src/SSystem/SComponent/c_m3d_g_aab.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

// What the file names and these paths never call
extern "C" {
void C_MTXCopy(const Mtx a, Mtx b) { std::memcpy(b, a, sizeof(Mtx)); }
void C_MTXIdentity(Mtx m) { std::memset(m, 0, sizeof(Mtx)); m[0][0] = m[1][1] = m[2][2] = 1.0f; }
void OSPanic(const char*, int, const char*, ...) { std::abort(); }
void OSReport_Error(const char*, ...) { std::abort(); }
}
const f32 G_CM3D_F_ABS_MIN = 3.8146973e-06f;
bool cM3d_Cross_AabAab(const cM3dGAab*, const cM3dGAab*) { std::abort(); }
bool cM3d_Cross_LinTri(const cM3dGLin*, const cM3dGTri*, Vec*, bool, bool) { std::abort(); }
bool cM3d_CrossY_Tri_Front(const Vec&, const Vec&, const Vec&, const Vec*) { std::abort(); }
bool cM3d_Cross_MinMaxBoxLine(const Vec*, const Vec*, const Vec*, const Vec*) { std::abort(); }
f32 cM_rndF(f32) { return 0.0f; }
u32 JUTAssertion::getSDevice() { return 0; }
void JUTAssertion::showAssert(u32, const char*, int, const char*) { std::abort(); }
void cBgS::BoxChanged(cBgW*) {}
thread_local JKRHeap* JKRHeap::sCurrentHeap;

namespace first {   // The game's own loops
void calcPla(const Vec* p0, const Vec* p1, const Vec* p2, Vec* pDst, f32* pT) {
    Vec a = {p1->x - p0->x, p1->y - p0->y, p1->z - p0->z}, b = {p2->x - p0->x, p2->y - p0->y, p2->z - p0->z};
    Vec n = {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
    *pDst = n;
    const f32 xx = n.x * n.x, yy = n.y * n.y;
    const f32 square = dusk_fmaf_device(n.z, n.z, xx) + yy;
    const f32 t = square == 0.0f ? 0.0f : square * ppc_rsqrte(square);
    if (std::fabsf(t) >= 0.02f) {
        const f32 s = 1.0f / t;
        pDst->x = pDst->x * s, pDst->y = pDst->y * s, pDst->z = pDst->z * s;
        *pT = -((pDst->z * p0->z) + ((pDst->x * p0->x) + (pDst->y * p0->y)));
    } else {
        pDst->y = 0.0f, *pT = 0.0f, pDst->z = 0.0f, pDst->x = 0.0f;
    }
}
struct Made {
    std::vector<Vec> normal; std::vector<f32> d; std::vector<u16> next;
    std::vector<cBgW_BlkElm> block; std::vector<Vec> low, high;
};
void connect(Made& m, u16* rwg, int* prev, int i) {
    if (*rwg == 0xFFFF) *rwg = i;
    if (*prev != 0xFFFF) m.next[*prev] = i;
    *prev = i;
    m.next[i] = -1;
}
void minMax(const Vec& v, Vec* min, Vec* max) {
    if (min->x > v.x) min->x = v.x;
    if (max->x < v.x) max->x = v.x;
    if (min->y > v.y) min->y = v.y;
    if (max->y < v.y) max->y = v.y;
    if (min->z > v.z) min->z = v.z;
    if (max->z < v.z) max->z = v.z;
}
void tree(Made& m, const cBgW& w, int i) {
    const cBgD_t& d = *w.pm_bgd;
    const cBgD_Tree_t& node = d.m_tree_tbl[i];
    if (node.mFlag & 1) {
        const int b = node.mBlock;
        if (b == 0xFFFF) return;
        Vec* min = &m.low[i], *max = &m.high[i];
        min->x = min->y = min->z = 1000000000.0f, max->x = max->y = max->z = -1000000000.0f;
        const s32 last = b != d.m_b_num - 1 ? d.m_b_tbl[b + 1].startTri - 1 : d.m_t_num - 1;
        for (s32 j = d.m_b_tbl[b].startTri; j <= last; j++) {
            minMax(w.pm_vtx_tbl[d.m_t_tbl[j].vtx0], min, max);
            minMax(w.pm_vtx_tbl[d.m_t_tbl[j].vtx1], min, max);
            minMax(w.pm_vtx_tbl[d.m_t_tbl[j].vtx2], min, max);
        }
        min->x -= 1.0f, min->y -= 1.0f, min->z -= 1.0f, max->x += 1.0f, max->y += 1.0f, max->z += 1.0f;
    } else {
        m.low[i] = {1000000000.0f, 1000000000.0f, 1000000000.0f}, m.high[i] = {-1000000000.0f, -1000000000.0f, -1000000000.0f};
        for (int j = 0; j < 8; j++) {
            const int c = node.mChild[j];
            if (c == 0xFFFF) continue;
            tree(m, w, c);
            minMax(m.low[c], &m.low[i], &m.high[i]), minMax(m.high[c], &m.low[i], &m.high[i]);
        }
    }
}
void all(Made& m, const cBgW& w) {
    const cBgD_t& d = *w.pm_bgd;
    for (int i = 0; i < d.m_t_num; i++)
        calcPla(&w.pm_vtx_tbl[d.m_t_tbl[i].vtx0], &w.pm_vtx_tbl[d.m_t_tbl[i].vtx1], &w.pm_vtx_tbl[d.m_t_tbl[i].vtx2], &m.normal[i], &m.d[i]);
    for (int i = 0; i < d.m_b_num; i++) {
        const s32 last = i != d.m_b_num - 1 ? d.m_b_tbl[i + 1].startTri - 1 : d.m_t_num - 1;
        m.block[i].roof = m.block[i].wall = m.block[i].ground = 0xFFFF;
        int ground = 0xFFFF, wall = 0xFFFF, roof = 0xFFFF;
        for (s32 j = d.m_b_tbl[i].startTri; j <= last; j++) {
            const Vec& n = m.normal[j];
            if (cM3d_IsZero(n.x) && cM3d_IsZero(n.y) && cM3d_IsZero(n.z)) continue;
            if (cBgW_CheckBGround(n.y)) { if (!(w.mIgnorePlaneType & 1)) connect(m, &m.block[i].ground, &ground, j); }
            else if (cBgW_CheckBRoof(n.y)) { if (!(w.mIgnorePlaneType & 4)) connect(m, &m.block[i].roof, &roof, j); }
            else if (!(w.mIgnorePlaneType & 2)) connect(m, &m.block[i].wall, &wall, j);
        }
    }
    tree(m, w, 0);
}
} // namespace first

namespace {
std::mt19937 gRandom(20261226);
int upTo(int n) { return std::uniform_int_distribution<int>(0, n)(gRandom); }
f32 in(f32 a, f32 b) { return std::uniform_real_distribution<f32>(a, b)(gRandom); }

struct File {   // The tables lie behind the header, as in a dzb
    std::vector<unsigned char> bytes;
    size_t used = sizeof(cBgD_t);
    explicit File(size_t size) : bytes(size) {}
    cBgD_t& head() { return *reinterpret_cast<cBgD_t*>(bytes.data()); }
    template <class T> T* table(OffsetPtrT<T>& at, int count) {
        used = (used + 7) & ~size_t(7);
        T* const there = reinterpret_cast<T*>(bytes.data() + used);
        at.value.value = s32(reinterpret_cast<unsigned char*>(there) - reinterpret_cast<unsigned char*>(&at));
        used += count * sizeof(T);
        if (used > bytes.size()) std::abort();
        return there;
    }
};
bool same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }
} // namespace

int main() {
    unsigned files = 0, triangles = 0, boxes = 0, wrong = 0;
    double before = 0, now = 0;
    for (; files < 20000; files++) {
        const int blocks = 1 + upTo(30), nodes = 1 + upTo(40);
        std::vector<int> size(blocks);
        int count = 0;
        for (int& n : size) count += n = upTo(9) ? 1 + upTo(20) : 0;
        if (!count) count = size[blocks - 1] = 1;
        File file(sizeof(cBgD_t) + 64 + count * (3 * sizeof(cBgD_Vtx_t) + sizeof(cBgD_Tri_t)) + blocks * 8 + nodes * sizeof(cBgD_Tree_t) + sizeof(cBgD_Grp_t));
        cBgD_t& d = file.head();
        const int points = 3 + upTo(count * 2);
        d.m_v_num = points, d.m_t_num = count, d.m_b_num = blocks, d.m_tree_num = nodes, d.m_g_num = 1;
        cBgD_Vtx_t* vtx = file.table(d.m_v_tbl, points);
        cBgD_Tri_t* tri = file.table(d.m_t_tbl, count);
        cBgD_Blk_t* blk = file.table(d.m_b_tbl, blocks);
        cBgD_Tree_t* tree = file.table(d.m_tree_tbl, nodes);
        cBgD_Grp_t* grp = file.table(d.m_g_tbl, 1);

        const f32 reach = upTo(4) ? 300000.0f : 2.0f;
        const int shape = upTo(3);   // Anything, whole numbers, a flat floor or roof, slivers
        for (int i = 0; i < points; i++) {
            Vec& v = vtx[i];
            v.x = in(-reach, reach), v.y = in(-reach, reach), v.z = in(-reach, reach);
            if (shape == 1) v.x = std::round(v.x), v.y = 0.0f, v.z = std::round(v.z);
            if (shape == 2) v.y = v.y * 0.001f;
            if (shape == 3) v.x = v.x * 0.0001f, v.z = -0.0f;
            if (!upTo(50)) v.x = -0.0f;
            if (!upTo(50)) v.y = 0.0f;
        }
        for (int i = 0; i < count; i++) {
            const int first = upTo(points - 1);
            const bool near = upTo(1);
            tri[i].vtx0 = first;
            tri[i].vtx1 = near ? (first + 1) % points : upTo(points - 1);
            tri[i].vtx2 = near ? (first + 2) % points : upTo(points - 1);
        }
        for (int i = 0, at = 0; i < blocks; at += size[i++]) blk[i].startTri = at;
        for (int i = 0; i < nodes; i++) {
            const bool leaf = i * 3 >= nodes || nodes == 1;
            tree[i].mFlag = leaf ? 1 : 0;
            for (int j = 0; j < 8; j++) tree[i].mChild[j] = 0xFFFF;
            if (leaf) tree[i].mBlock = upTo(12) ? upTo(blocks - 1) : 0xFFFF;
            else for (int j = 0; j < 3; j++) if (i * 3 + 1 + j < nodes && upTo(8)) tree[i].mChild[upTo(1) * 4 + j] = i * 3 + 1 + j;
        }
        grp->m_parent = 0xFFFF, grp->m_next_sibling = 0xFFFF, grp->m_first_child = 0xFFFF, grp->m_tree_idx = 0;

        cBgW w;
        std::vector<cBgW_TriElm> planes(count);
        std::vector<cBgW_RwgElm> next(count);
        std::vector<cBgW_BlkElm> block(blocks);
        std::vector<cBgW_NodeTree> box(nodes);
        std::vector<cBgW_GrpElm> group(1);
        first::Made m;
        m.normal.resize(count), m.d.resize(count), m.next.assign(count, 0x5555), m.block.resize(blocks);
        m.low.assign(nodes, Vec{3, 4, 5}), m.high.assign(nodes, Vec{6, 7, 8});
        for (auto& e : next) e.next = 0x5555;   // What no list reaches is left alone
        for (auto& b : box) { static const cXyz low(3, 4, 5), high(6, 7, 8); b.Set(&low, &high); }
        w.pm_bgd = &d, w.pm_vtx_tbl = vtx, w.pm_tri = planes.data(), w.pm_rwg = next.data(), w.pm_blk = block.data();
        w.m_nt_tbl = box.data(), w.pm_grp = group.data(), w.mIgnorePlaneType = upTo(3) ? 0 : upTo(7);
        w.mbNeedsFullTransform = true;

        const auto t0 = std::chrono::steady_clock::now();
        first::all(m, w);
        const auto t1 = std::chrono::steady_clock::now();
        w.CalcPlane(), w.ClassifyPlane(), w.MakeNodeTree();
        const auto t2 = std::chrono::steady_clock::now();
        before += std::chrono::duration<double>(t1 - t0).count(), now += std::chrono::duration<double>(t2 - t1).count();

        unsigned bad = 0;
        for (int i = 0; i < count; i++)
            bad += !same(&m.normal[i], &planes[i].m_plane.mNormal, 12) || !same(&m.d[i], &planes[i].m_plane.mD, 4) || m.next[i] != next[i].next;
        for (int i = 0; i < blocks; i++) bad += !same(&m.block[i], &block[i], sizeof(cBgW_BlkElm));
        for (int i = 0; i < nodes; i++) bad += !same(&m.low[i], box[i].GetMinP(), 12) || !same(&m.high[i], box[i].GetMaxP(), 12);
        if (bad && !wrong) printf("first difference: file %u, %u of its parts\n", files, bad);
        wrong += bad, triangles += count, boxes += nodes;
        w.FreeArea();
    }
    printf("%u files, %u triangles, %u boxes: %u differ; %.1f ms before, %.1f now\n", files, triangles, boxes, wrong, before * 1e3, now * 1e3);
    return wrong != 0;
}
