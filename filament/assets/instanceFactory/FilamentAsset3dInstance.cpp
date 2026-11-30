#include <filament/data/assets/FilamentAsset3dInstance.h>
#include <filament/data/assets/TransientTransform.h>
#include <filament/TransformManager.h>

#include <cstring>
#include <optional>

namespace lite {

void FilamentAsset3dInstance::setVisible(bool visible) {
    LITE_CHECK_ACCESS();   // [D58; DV-55]
    m_visible = visible;

    // Propagate visibility to all children recursively
    // Os elos da árvore são Node; setVisible só existe no Asset3dInstance.
    for (auto& child : children) {
        if (auto* instance = dynamic_cast<Asset3dInstance<FilamentAsset3dTransform>*>(child.get())) {
            instance->setVisible(visible);
        }
    }
}

FilamentAsset3dInstance::FilamentAsset3dInstance(const FilamentAsset3dInstance& original, CopyTag tag)
    : Asset3dInstance(original, tag)
    , m_entity(original.m_entity) {}

std::unique_ptr<EngineThreadBounded> FilamentAsset3dInstance::copy() const {
    std::unique_ptr<FilamentAsset3dInstance> nodeCopy(new FilamentAsset3dInstance(*this, CopyTag{}));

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

void FilamentAsset3dInstance::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const FilamentAsset3dInstance&>(src);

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
