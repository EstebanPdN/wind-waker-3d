#ifndef D_WPOT_WATER_H
#define D_WPOT_WATER_H

#include "JSystem/JParticle/JPAPen.h"
#include "d/d_particle.h"
#include "f_op/f_op_kankyo.h"

class dWpotWater_EcallBack : public dPa_levelEcallBack {
public:
    void execute(JPABaseEmitter*) {}
    void setup(JPABaseEmitter*, const cXyz*, const csXyz*, s8) {}
    
    void draw(JPABaseEmitter*);
};

// Marks what the scene has inside a box.
struct dWpotWater_box : JPAPen::Mask {
    virtual void set();
    virtual void clear();

    Mtx mMtx;                        // The box, to the world
};

class dWpotWater_c : public kankyo_class {
public:
    inline cPhs_State create();
    inline BOOL draw();
    inline BOOL execute();

public:
    static dWpotWater_EcallBack mEcallback;

public:
    /* 0x0F8 */ JPABaseEmitter* emtr;
    dWpotWater_box mBox;
};

#endif /* D_WPOT_WATER_H */
