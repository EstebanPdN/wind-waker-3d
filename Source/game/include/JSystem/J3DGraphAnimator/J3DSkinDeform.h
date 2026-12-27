#ifndef J3DSKINDEFORM_H
#define J3DSKINDEFORM_H

#include "dolphin/types.h"

class J3DModel;

// The original bent some models on its CPU. Here the GPU bends all of them; what is left of it is that such a model's
// image coordinates follow the bent vertices (J3DModel::setSkinDeform, render::Pose::bent).
class J3DSkinDeform {
public:
    virtual void deform(J3DModel*) {}
    virtual ~J3DSkinDeform() {}
};

#endif /* J3DSKINDEFORM_H */
