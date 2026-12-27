#pragma once

class J3DModel;

namespace port {
// Only for models whose weighted matrices are consumed exclusively by
// pose(). Joint transforms, animation callbacks and timing still run in calc().
void deferVisualEnvelopes(J3DModel* model);
}
