#ifndef F_OP_ACTOR_TAG_H_
#define F_OP_ACTOR_TAG_H_

#include "SSystem/SComponent/c_tag.h"

u32 fopAcTg_ActorQTo(create_tag_class* pTag);
u32 fopAcTg_Init(create_tag_class* pTag, void* data);
u32 fopAcTg_ToActorQ(create_tag_class* c);
// The actor of the queue with this number, or NULL. False: only a search through the queue can tell.
bool fopAcTg_Find(u32 i_id, void** o_actor);

extern node_list_class g_fopAcTg_Queue;

#endif