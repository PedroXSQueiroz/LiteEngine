#include <filament/data/assets/FilamentMeshAsset3dInstance.h>
#include <filament/data/assets/TransientTransform.h>

#include <filament/RenderableManager.h>
#include <filament/TransformManager.h>

#include <optional>

namespace lite {

FilamentMeshAsset3dInstance::FilamentMeshAsset3dInstance(EngineThread* ownerThread, filament::Engine* engine, filament::Scene* scene)
    : MeshAsset3dInstance(ownerThread)
    , m_engine(engine)
    , m_scene(scene)
{
}

FilamentMeshAsset3dInstance::FilamentMeshAsset3dInstance(const FilamentMeshAsset3dInstance& original, CopyTag tag)
    : MeshAsset3dInstance(original, tag)
    , m_engine(nullptr)
    , m_scene(nullptr)
    , m_entity(original.m_entity)
{
    // TODO [D56/P22]: NAO E OTIMO. Cada copia duplica a geometria inteira do mesh
    // (posicoes, normais, indices e bounds); o picking e o Salvar copiam MBs por find.
    // Sera trocado pelo Asset3dDataManager (pool SoA de dados de asset, fonte da verdade).
    // Ver memoria P22: C:\Users\pixqu\.claude\projects\D--Workspace-LiteEngine\memory\asset3d-data-manager.md
    m_positions = original.m_positions;
    m_normals = original.m_normals;
    m_indices = original.m_indices;
    boundsMin = original.boundsMin;
    boundsMax = original.boundsMax;
    m_boundsSet = original.m_boundsSet;
}

void FilamentMeshAsset3dInstance::initializeTransform(utils::Entity entity) {
    m_entity = entity;
    auto& tm = m_engine->getTransformManager();
    m_transform = std::make_unique<FilamentAsset3dTransform>(tm, entity);
}

// [D58; DV-55] Os acessores de estado verificam o acesso em Debug
// (LITE_CHECK_ACCESS): afinidade e deleção.

std::vector<glm::vec3> FilamentMeshAsset3dInstance::getVertex() const {
    LITE_CHECK_ACCESS();
    return m_positions;
}

std::vector<glm::vec3> FilamentMeshAsset3dInstance::getNormals() const {
    LITE_CHECK_ACCESS();
    return m_normals;
}

std::vector<int64_t> FilamentMeshAsset3dInstance::getIndex() const {
    LITE_CHECK_ACCESS();
    return std::vector<int64_t>(m_indices.begin(), m_indices.end());
}

std::vector<glm::vec2> FilamentMeshAsset3dInstance::getUVS(int index) const {
    LITE_CHECK_ACCESS();
    // No UV storage on this instance (only positions/normals/indices are kept CPU-side)
    (void)index;
    return {};
}

std::vector<glm::vec3> FilamentMeshAsset3dInstance::getBoundingBox() {
    LITE_CHECK_ACCESS();
    if (!m_boundsSet) {
        setBoundingBox(calcBoundingBox());
    }
    return { boundsMin, boundsMax };
}

void FilamentMeshAsset3dInstance::setBoundingBox(const std::vector<glm::vec3>& bounds) {
    LITE_CHECK_ACCESS();
    if (bounds.size() < 2) return;
    boundsMin = bounds[0];
    boundsMax = bounds[1];
    m_boundsSet = true;
}

std::vector<glm::vec3> FilamentMeshAsset3dInstance::calcBoundingBox() const {
    LITE_CHECK_ACCESS();
    if (m_positions.empty()) {
        return { glm::vec3(0.0f), glm::vec3(0.0f) };
    }
    glm::vec3 mn = m_positions[0];
    glm::vec3 mx = m_positions[0];
    for (const glm::vec3& p : m_positions) {
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    return { mn, mx };
}

void FilamentMeshAsset3dInstance::setGeometry(
    const std::vector<glm::vec3>& positions,
    const std::vector<glm::vec3>& normals,
    const std::vector<uint32_t>& indices
) {
    LITE_CHECK_ACCESS();
    m_positions = positions;
    m_normals = normals;
    m_indices = indices;
}

void FilamentMeshAsset3dInstance::setVisible(bool visible) {
    LITE_CHECK_ACCESS();
    m_visible = visible;

    // [D50/R19] Na cópia, só o campo; o applyChanges do original chama o setLayerMask.
    if (isCopy()) return;

    auto& renderableManager = m_engine->getRenderableManager();
    auto instance = renderableManager.getInstance(m_entity);
    if (instance) {
        // Use setLayerMask to show/hide
        // Layer 0 is typically the main camera layer
        renderableManager.setLayerMask(instance, 0xFF, visible ? 0xFF : 0x00);
    }
}

std::unique_ptr<EngineThreadBounded> FilamentMeshAsset3dInstance::copy() const {
    std::unique_ptr<FilamentMeshAsset3dInstance> nodeCopy(new FilamentMeshAsset3dInstance(*this, CopyTag{}));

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

void FilamentMeshAsset3dInstance::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const FilamentMeshAsset3dInstance&>(src);

    // [DV-31] O pai primeiro: o local da cópia é relativo ao pai dela.
    applyParentChange(changed);

    if (name != changed.name) {
        name = changed.name;
    }

    const glm::mat4 local = changed.getLocalMatrix();
    if (getLocalMatrix() != local) {
        setLocalMatrix(local);
    }

    if (isVisible() != changed.isVisible()) {
        setVisible(changed.isVisible());
    }
}

} // namespace lite
