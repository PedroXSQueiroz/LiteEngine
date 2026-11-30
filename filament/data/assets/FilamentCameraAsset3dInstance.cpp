#include <filament/data/assets/FilamentCameraAsset3dInstance.h>
#include <filament/data/assets/TransientTransform.h>
#include <filament/TransformManager.h>
#include <utils/EntityManager.h>

#include <optional>

#include <glm/gtc/matrix_transform.hpp>

namespace lite {

FilamentCameraAsset3dInstance::FilamentCameraAsset3dInstance(EngineThread* ownerThread, filament::Engine* engine)
    : CameraAsset3dInstance(ownerThread)
    , m_engine(engine)
{
    // Create camera entity
    m_entity = utils::EntityManager::get().create();
    m_camera = engine->createCamera(m_entity);

    initializeTransform();
}

FilamentCameraAsset3dInstance::FilamentCameraAsset3dInstance(const FilamentCameraAsset3dInstance& original, CopyTag tag)
    : CameraAsset3dInstance(original, tag)
    , m_engine(nullptr)
    , m_camera(nullptr)
    , m_entity(original.m_entity)
    , m_target(original.m_target)
    , m_fovDegrees(original.m_fovDegrees)
    , m_aspect(original.m_aspect)
    , m_near(original.m_near)
    , m_far(original.m_far)
{
}

FilamentCameraAsset3dInstance::~FilamentCameraAsset3dInstance() {
    if (m_engine && m_camera) {
        m_engine->destroyCameraComponent(m_entity);
        utils::EntityManager::get().destroy(m_entity);
    }
}

void FilamentCameraAsset3dInstance::initializeTransform() {
    auto& tm = m_engine->getTransformManager();
    // Create transform component if it doesn't exist
    if (!tm.hasComponent(m_entity)) {
        tm.create(m_entity);
    }
    m_transform = std::make_unique<FilamentAsset3dTransform>(tm, m_entity);
}

// [D58; DV-55] Os acessores de estado verificam o acesso em Debug
// (LITE_CHECK_ACCESS): afinidade e deleção.

glm::mat4 FilamentCameraAsset3dInstance::getViewMatrix() const {
    LITE_CHECK_ACCESS();
    // [R19] Na cópia, pelos campos (eye = posição do transform), sem a Filament.
    if (isCopy()) {
        return glm::lookAt(m_transform->getPosition(), m_target, glm::vec3(0.0f, 1.0f, 0.0f));
    }

    if (!m_camera) return glm::mat4(1.0f);

    auto view = m_camera->getViewMatrix(); // filament::math::mat4 (double)
    glm::mat4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            result[i][j] = static_cast<float>(view[i][j]);
        }
    }
    return result;
}

glm::mat4 FilamentCameraAsset3dInstance::getProjectionMatrix() const {
    LITE_CHECK_ACCESS();
    // [R19] Na cópia, pelos campos, sem a Filament.
    if (isCopy()) {
        return glm::perspective(glm::radians(m_fovDegrees), m_aspect, m_near, m_far);
    }

    if (!m_camera) return glm::mat4(1.0f);

    auto proj = m_camera->getProjectionMatrix(); // filament::math::mat4 (double)
    glm::mat4 result;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            result[i][j] = static_cast<float>(proj[i][j]);
        }
    }
    return result;
}

float FilamentCameraAsset3dInstance::getFieldOfViewInRadians() const {
    LITE_CHECK_ACCESS();
    // [R19] Na cópia, pelo campo, sem a Filament.
    if (isCopy()) {
        return glm::radians(m_fovDegrees);
    }

    if (!m_camera) return 0.0f;
    // Filament devolve em graus; o contrato do core é radianos
    float fovDegrees = m_camera->getFieldOfViewInDegrees(filament::Camera::Fov::VERTICAL);
    return glm::radians(fovDegrees);
}

void FilamentCameraAsset3dInstance::lookAt(const glm::vec3& center) {
    LITE_CHECK_ACCESS();
    // [DV-17] O original também guarda o alvo: o copy() lê daqui.
    m_target = center;

    // [R19] Na cópia, só o campo; o applyChanges do original chama a Filament.
    if (isCopy()) return;

    if (!m_camera || !m_transform) return;

    // Get eye position from transform (delegate to FilamentAsset3dTransform)
    glm::vec3 eye = m_transform->getPosition();

    // World up vector
    glm::vec3 up(0.0f, 1.0f, 0.0f);

    // Convert GLM to Filament math types
    filament::math::float3 fEye(eye.x, eye.y, eye.z);
    filament::math::float3 fCenter(center.x, center.y, center.z);
    filament::math::float3 fUp(up.x, up.y, up.z);

    m_camera->lookAt(fEye, fCenter, fUp);
}

void FilamentCameraAsset3dInstance::setProjection(
    float fovDegrees,
    float aspect,
    float near,
    float far
) {
    LITE_CHECK_ACCESS();
    // [DV-17] O original também guarda a projeção: o copy() lê daqui.
    m_fovDegrees = fovDegrees;
    m_aspect = aspect;
    m_near = near;
    m_far = far;

    // [R19] Na cópia, só os campos; o applyChanges do original chama a Filament.
    if (isCopy()) return;

    if (!m_camera) return;
    m_camera->setProjection(fovDegrees, aspect, near, far);
}

std::unique_ptr<EngineThreadBounded> FilamentCameraAsset3dInstance::copy() const {
    std::unique_ptr<FilamentCameraAsset3dInstance> nodeCopy(new FilamentCameraAsset3dInstance(*this, CopyTag{}));

    // [D50/R25] Retrato do transform, lido aqui, na dona. O parentWorld é o
    // mundo do pai do original; abaixo do topo ele é capturado mas ignorado,
    // porque o pai copiado assume pelo setParent (DV-15).
    std::optional<glm::mat4> parentWorld;
    if (const auto* parentInstance = dynamic_cast<const Asset3dInstance<FilamentAsset3dTransform>*>(parent)) {
        parentWorld = parentInstance->getWorldMatrix();
    }
    nodeCopy->m_transform = std::make_unique<TransientTransform>(getLocalMatrix(), parentWorld);

    // [R26] Cópia profunda: descendentes, nunca ancestrais.
    for (const std::unique_ptr<Node>& child : children) {
        // Os elos da árvore são Node; o cast acha o objeto de runtime do filho.
        const auto* childOriginal = dynamic_cast<const Asset3dInstance<FilamentAsset3dTransform>*>(child.get());
        if (!childOriginal) continue;

        std::unique_ptr<EngineThreadBounded> childCopy = childOriginal->copy();
        auto* childInstance = dynamic_cast<Asset3dInstance<FilamentAsset3dTransform>*>(childCopy.release());
        childInstance->getTransform()->setParent(nodeCopy->getTransform());
        nodeCopy->addChild(childInstance);   // o Node assume a posse e liga o parent
    }

    return nodeCopy;
}

void FilamentCameraAsset3dInstance::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const FilamentCameraAsset3dInstance&>(src);

    // [DV-31] O pai primeiro: o local da cópia é relativo ao pai dela.
    applyParentChange(changed);

    if (name != changed.name) {
        name = changed.name;
    }

    const glm::mat4 local = changed.getLocalMatrix();
    const bool localChanged = getLocalMatrix() != local;
    if (localChanged) {
        setLocalMatrix(local);
    }

    if (isVisible() != changed.isVisible()) {
        setVisible(changed.isVisible());
    }

    // O lookAt usa a posição do transform como eye: refaz se o local (eye) ou o
    // alvo mudou.
    if (localChanged || m_target != changed.m_target) {
        lookAt(changed.m_target);
    }

    if (m_fovDegrees != changed.m_fovDegrees || m_aspect != changed.m_aspect
        || m_near != changed.m_near || m_far != changed.m_far) {
        setProjection(changed.m_fovDegrees, changed.m_aspect, changed.m_near, changed.m_far);
    }
}

} // namespace lite
