// A converted model at rest, for the viewer.
#ifndef WW_VIEWER_MODEL_HPP
#define WW_VIEWER_MODEL_HPP

#include "render/render.hpp"

#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace viewer {

using render::Matrix;

struct Part { std::uint16_t material, shape; };

struct LoadedModel {
    std::string name;
    native::Model* file{};           // In linear memory
    std::vector<Matrix> pose;        // Each joint at rest, then each envelope, in the model's space
    struct Textures { Matrix matrix[3]; bool used[3]; std::uint8_t world; };
    std::vector<Textures> textures;  // Of each material
    std::vector<Part> parts;         // In the hierarchy's order
    template <class T> const T* at(std::uint32_t offset) const { return reinterpret_cast<const T*>(reinterpret_cast<const std::uint8_t*>(file) + offset); }
    const native::Material* materials() const { return at<native::Material>(file->materials); }
    const native::Image* images() const { return at<native::Image>(file->images); }
};

std::unique_ptr<LoadedModel> load(const std::string& path);
// The surface of a material as the file has it, without lights.
void surfaceOf(const LoadedModel& model, unsigned material, render::Surface& surface);

Matrix multiply(const Matrix& a, const Matrix& b);
void transform(const Matrix& m, const float* p, float* r);
Matrix placed(float x, float y, float z, float degrees, float size);
Matrix lookAt(const float* eye, const float* target);
void perspective(float degrees, float aspect, float nearZ, float farZ, float (&p)[4][4]);

} // namespace viewer

#endif // WW_VIEWER_MODEL_HPP
