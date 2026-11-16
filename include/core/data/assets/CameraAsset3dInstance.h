#pragma once

#include <core/concepts/EngineConcepts.h>
#include <core/data/assets/Asset3dInstance.h>
#include <glm/glm.hpp>

namespace lite {

// template <typename T>
// concept TransformType = std::derived_from<T, Asset3dTransform>;

// Abstract camera that is also a scene node
template<TransformConcept Transform>
class CameraAsset3dInstance : public Asset3dInstance<Transform> {
public:
    // Original: recebe a thread dona [D62].
    explicit CameraAsset3dInstance(EngineThread* ownerThread)
        : Asset3dInstance<Transform>(ownerThread) {}

    virtual ~CameraAsset3dInstance() = default;

    // View matrix (computed from lookAt or transform)
    virtual glm::mat4 getViewMatrix() const = 0;

    // Projection matrix
    virtual glm::mat4 getProjectionMatrix() const = 0;

    // Ângulo de abertura vertical da lente (FOV), em radianos.
    virtual float getFieldOfViewInRadians() const = 0;

    // LookAt - uses position from transform as eye, up is world up (0,1,0)
    // center: point to look at (world space)
    virtual void lookAt(const glm::vec3& center) = 0;

    // Projection setup
    virtual void setProjection(float fovDegrees, float aspect, float near, float far) = 0;

protected:
    // Cópia [D15]: a base copia o que é comum; o estado da câmera fica com a
    // classe concreta.
    CameraAsset3dInstance(const CameraAsset3dInstance& original, CopyTag tag)
        : Asset3dInstance<Transform>(original, tag) {}
};

} // namespace lite
