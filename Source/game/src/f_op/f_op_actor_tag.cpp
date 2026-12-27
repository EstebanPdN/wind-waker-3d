/**
 * f_op_actor_tag.cpp
 *
 */

#include "f_op/f_op_actor_tag.h"
#include "SSystem/SComponent/c_list.h"
#include "f_pc/f_pc_base.h"

node_list_class g_fopAcTg_Queue = {NULL, NULL, 0};

// The original looks for an actor by its number from one end of the queue to the other. In an event every actor asks for
// the event's two partners in every step, and the choice of what Link looks at asks twice for each: 140,000 comparisons
// a step on Outset, half of the game's time. So the actors of the queue also lie in 256 short lists by their numbers.
// No two actors have the same one, so the answer is the same.
static const int l_most = 1024;
static struct { create_tag_class* tag; u16 next; } l_node[l_most]; // Numbers start at 1; 0 ends a list
static u16 l_first[256];
static u16 l_free, l_used;
static int l_unlisted;                  // Actors for whom there was no room; then a search that fails goes on in the queue

static fpc_ProcID idOf(const create_tag_class* i_tag) {
    return ((base_process_class*)i_tag->mpTagData)->mBsPcId;
}

static void enlist(create_tag_class* i_tag) {
    u16 n = l_free;
    if (n != 0) {
        l_free = l_node[n].next;
    } else if (l_used < l_most - 1) {
        n = ++l_used;
    } else {
        l_unlisted++;
        return;
    }
    u16& first = l_first[idOf(i_tag) & 0xFF];
    l_node[n].tag = i_tag;
    l_node[n].next = first;
    first = n;
}

static void strike(create_tag_class* i_tag) {
    for (u16* p = &l_first[idOf(i_tag) & 0xFF]; *p != 0; p = &l_node[*p].next) {
        const u16 n = *p;
        if (l_node[n].tag == i_tag) {
            *p = l_node[n].next;
            l_node[n].next = l_free;
            l_free = n;
            return;
        }
    }
    if (l_unlisted > 0) l_unlisted--;
}

bool fopAcTg_Find(u32 i_id, void** o_actor) {
    for (u16 n = l_first[i_id & 0xFF]; n != 0; n = l_node[n].next) {
        if (idOf(l_node[n].tag) == i_id) {
            *o_actor = l_node[n].tag->mpTagData;
            return true;
        }
    }
    *o_actor = NULL;
    return l_unlisted == 0;
}

u32 fopAcTg_ToActorQ(create_tag_class* i_createTag) {
    const u32 added = cTg_Addition(&g_fopAcTg_Queue, i_createTag);
    if (added) enlist(i_createTag);
    return added;
}

u32 fopAcTg_ActorQTo(create_tag_class* i_createTag) {
    if (cTg_IsUse(i_createTag)) strike(i_createTag);
    return cTg_SingleCutFromTree(i_createTag);
}

u32 fopAcTg_Init(create_tag_class* i_createTag, void* i_data) {
    cTg_Create(i_createTag, i_data);
    return 1;
}
