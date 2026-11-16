#pragma once

#include <core/data/assets/CameraAsset3dInstance.h>
#include <filament/data/assets/FilamentAsset3dTransform.h>

#include <filament/Engine.h>
#include <filament/Camera.h>
#include <utils/Entity.h>

namespace lite {

class FilamentCameraAsset3dInstance : public CameraAsset3dInstance<FilamentAsset3dTransform> {
public:
    FilamentCameraAsset3dInstance(EngineThread* ownerThread, filament::Engine* engine);
    ~FilamentCameraAsset3dInstance() override;

    // CameraAsset3dInstance interface
    // [D50/R19] Na cópia, nenhum destes toca a Filament: lookAt e setProjection
    // só gravam os campos, e as matrizes e o FOV saem dos campos (glm).
    glm::mat4 getViewMatrix() const override;
    glm::mat4 getProjectionMatrix() const override;
    float getFieldOfViewInRadians() const override;
    void lookAt(const glm::vec3& center) override;
    void setProjection(float fovDegrees, float aspect, float near, float far) override;

    // [D34/D15] Cópia profunda, na dona, com o estado da câmera (DV-17).
    std::unique_ptr<EngineThreadBounded> copy() const override;

    // [D34/D37] Aplica na dona o nome, o local e o visível da cópia; refaz o
    // lookAt se o local (eye) ou o alvo mudou, e o setProjection se a projeção
    // mudou.
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

    // Filament-specific access (for View setup)
    filament::Camera* getFilamentCamera() const { return m_camera; }
    utils::Entity getEntity() const { return m_entity; }

    // Initialize transform (called after construction)
    void initializeTransform();

protected:
    // Cópia: sem engine nem filament::Camera, então o destrutor da cópia não
    // libera nada (R9). A entidade é só um número.
    FilamentCameraAsset3dInstance(const FilamentCameraAsset3dInstance& original, CopyTag tag);

private:
    filament::Engine* m_engine;
    filament::Camera* m_camera = nullptr;
    utils::Entity m_entity;

    // [D34/D50/DV-17] Estado da câmera. No original, é gravado pelo próprio
    // lookAt/setProjection, e o copy() lê daqui; na cópia, é transitório. O eye
    // é a posição do transform.
    glm::vec3 m_target = glm::vec3(0.0f);
    float m_fovDegrees = 0.0f;
    float m_aspect = 0.0f;
    float m_near = 0.0f;
    float m_far = 0.0f;
};

} // namespace lite
