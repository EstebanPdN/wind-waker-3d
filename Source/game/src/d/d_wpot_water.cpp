//
// Translation Unit: d_wpot_water.cpp
//
// The puddle that the water of a pot leaves on the ground: a particle that lies flat, seen only where the ground is
// near it, not over the edge of a rock.
//

#include "d/dolzel.h" // IWYU pragma: keep
#include "d/d_wpot_water.h"
#include "d/d_bg_s_gnd_chk.h"
#include "d/d_com_inf_game.h"
#include "f_op/f_op_kankyo_mng.h"
#include "port/moving.hpp"
#include "port/parts.hpp"
#include "render/hand.hpp"

dWpotWater_EcallBack dWpotWater_c::mEcallback;

using namespace render::hand;
static constexpr native::Look l_look = look({{keep(Fixed), keep(Fixed), Full}});

// Everything behind the box's near side is marked, everything behind its far side is not.
void dWpotWater_box::set() {
    static constexpr render::Surface l_near = marked(surface(l_look, unseen(DepthTested, native::Cull::Back)), render::Marks::Set);
    static constexpr render::Surface l_far = marked(surface(l_look, unseen(DepthTested, native::Cull::Front)), render::Marks::Unset);
    const render::Pose* pose = moving::pose(this, mMtx);
    render::mesh(&l_near, pose, parts::model("shadow_box"), 0);
    render::mesh(&l_far, pose, parts::model("shadow_box"), 0);
}

void dWpotWater_box::clear() {
    static constexpr render::Surface l_clear = marked(surface(l_look, unseen(NoDepth, native::Cull::Back)), render::Marks::Clear);
    render::mesh(&l_clear, moving::pose(this, mMtx), parts::model("shadow_box"), 0);
}

/* 8023F5D0-8023F64C       .text draw__20dWpotWater_EcallBackFP14JPABaseEmitter */
void dWpotWater_EcallBack::draw(JPABaseEmitter* emtr) {
    if (emtr->isZDraw()) {
        // In this first pass the GameCube put the puddle's density inside the box into the picture's alpha.
        JPAPen::setNothing();
    } else {
        JPAPen::setMask(&((dWpotWater_c*)emtr->getUserWork())->mBox);
    }
}

BOOL dWpotWater_c::draw() {
    return TRUE;
}

/* 8023F64C-8023F688       .text dWpotWater_Draw__FP12dWpotWater_c */
static BOOL dWpotWater_Draw(dWpotWater_c* i_this) {
    return i_this->draw();
}

BOOL dWpotWater_c::execute() {
    mDoMtx_stack_c::transS(mPos.x, mPos.y + 50.0f, mPos.z);
    mDoMtx_stack_c::scaleM(220.0f, 100.0f, 220.0f);
    mDoMtx_copy(mDoMtx_stack_c::get(), mBox.mMtx);
    if (emtr->isEnableDeleteEmitter()) {
        emtr->quitImmortalEmitter();
        fopKyM_Delete(this);
    }
    return TRUE;
}

/* 8023F688-8023F740       .text dWpotWater_Execute__FP12dWpotWater_c */
static BOOL dWpotWater_Execute(dWpotWater_c* i_this) {
    return i_this->execute();
}

/* 8023F740-8023F748       .text dWpotWater_IsDelete__FP12dWpotWater_c */
static BOOL dWpotWater_IsDelete(dWpotWater_c* i_this) {
    UNUSED(i_this);
    return TRUE;
}

/* 8023F748-8023F750       .text dWpotWater_Delete__FP12dWpotWater_c */
static BOOL dWpotWater_Delete(dWpotWater_c* i_this) {
    return TRUE;
}

cPhs_State dWpotWater_c::create() {
#if TARGET_PC
    // MWCC treats this value-initialising placement new as default-initialisation; clang zero-fills
    // the whole object first (the class has no user-provided constructor), wiping the process
    // header fpcBs_Create filled in (mpPcMtd, mProcName, mParameters, ...). Default-initialise, as
    // fopAcM_ct_placement does for actors.
    new (this) dWpotWater_c;
#else
    new (this) dWpotWater_c();
#endif
    dComIfGp_particle_set(dPa_name::ID_IT_SN_WPOT_BITYA, &mPos);
    dComIfGp_particle_set(dPa_name::ID_IT_SN_WPOT_SHIBUKI, &mPos);
    emtr = dComIfGp_particle_set(dPa_name::ID_IT_SN_WPOT_YUKA, &mPos, NULL, NULL, 0xAA, &dWpotWater_c::mEcallback);
    if (emtr == NULL) {
        return cPhs_ERROR_e;
    } else {
        emtr->becomeImmortalEmitter();
        emtr->setUserWork((u32)this);
        mDoMtx_copy(cMtx_getIdentity(), mBox.mMtx);
        return cPhs_COMPLEATE_e;
    }
}

/* 8023F750-8023FFCC       .text dWpotWater_Create__FP12kankyo_class */
static cPhs_State dWpotWater_Create(kankyo_class* i_this) {
    dWpotWater_c* a_this = (dWpotWater_c*)i_this;
    
    dBgS_GndChk gndChk;
    dBgS_ObjGndChk_Yogan lavaChk;
    cXyz pos;
    
    s16 angle = 0;
    for (s32 i = 0; i < 50; i++, angle += 10000) {
        f32 f4 = i * 2.0408163f;
        pos.set(
            i_this->mPos.x + f4 * cM_scos(angle),
            i_this->mPos.y + 100.0f,
            i_this->mPos.z + f4 * cM_ssin(angle)
        );
        lavaChk.SetPos(&pos);
        f32 lavaY = dComIfG_Bgsp()->GroundCross(&lavaChk);
        if (lavaY != -G_CM3D_F_INF) {
            gndChk.SetPos(&pos);
            f32 groundY = dComIfG_Bgsp()->GroundCross(&gndChk);
            if (lavaChk.ChkSetInfo() && dComIfG_Bgsp()->GetAttributeCode(lavaChk) == dBgS_Attr_LAVA_e && lavaY > groundY) {
                cXyz spawnPos(pos.x, lavaY + 25.0f, pos.z);
                fopAcM_create(fpcNm_Obj_Magmarock_e, 0, &spawnPos, i_this->mParam);
                break;
            }
        }
    }
    
    pos.set(
        i_this->mPos.x,
        i_this->mPos.y + 100.0f,
        i_this->mPos.z
    );
    gndChk.SetPos(&pos);
    f32 groundY = dComIfG_Bgsp()->GroundCross(&gndChk);
    i_this->mPos.y = groundY;
    if (groundY != -G_CM3D_F_INF) {
        cXyz sp18(i_this->mPos.x, i_this->mPos.y, i_this->mPos.z);
        fopAcM_create(fpcNm_HITOBJ_e, 0, &sp18, i_this->mParam);
        return a_this->create();
    }
    
    return cPhs_ERROR_e;
}

static kankyo_method_class l_dWpotWater_Method = {
    (process_method_func)dWpotWater_Create,
    (process_method_func)dWpotWater_Delete,
    (process_method_func)dWpotWater_Execute,
    (process_method_func)dWpotWater_IsDelete,
    (process_method_func)dWpotWater_Draw,
};

kankyo_process_profile_definition g_profile_WPOT_WATER = {
    /* Layer ID      */ fpcLy_CURRENT_e,
    /* List ID       */ 0x0002,
    /* List Prio     */ fpcPi_CURRENT_e,
    /* Proc Name     */ fpcNm_WPOT_WATER_e,
    /* Proc SubMtd   */ &g_fpcLf_Method.base,
    /* Size          */ sizeof(dWpotWater_c),
    /* Size Other    */ 0,
    /* Parameters    */ 0,
    /* Leaf SubMtd   */ &g_fopKy_Method,
    /* Draw Prio     */ fpcDwPi_WPOT_WATER_e,
    /* Kankyo SubMtd */ &l_dWpotWater_Method,
};
