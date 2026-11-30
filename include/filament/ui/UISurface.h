#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <utils/Entity.h>

#include <core/threading/EngineThreadBounded.h>

namespace filament {
    class Engine;
    class View;
    class Scene;
    class Camera;
    class Texture;
    class Material;
    class MaterialInstance;
    class VertexBuffer;
    class IndexBuffer;
    class Renderer;
}

namespace lite {

// [DECISAO D44, D45] Superfície da UI, do lado do renderer: textura, quad,
// material e view (o que antes era do CEF_Filament_UIRendererThreaded). O
// original é do renderer (criado na tarefa de setup dele, D49).
//   - A UIThread guarda uma cópia, põe nela o frame do OnPaint e faz commitAsync
//     (Fase 6). Copiar a cópia copia só o ponteiro do frame.
//   - O applyChanges troca o ponteiro do frame e marca sujo; o update do
//     renderer faz UM upload por frame e desenha a UI depois da cena.
class UISurface : public EngineThreadBounded {
public:
    // Frame de pixels RGBA, imutável e compartilhado entre threads sem cópia
    // (shared_ptr<const Frame>, D44). O pool de frames é do lado da UI (Fase 6).
    struct Frame {
        std::vector<uint8_t> pixels;   // RGBA
        uint32_t width = 0;
        uint32_t height = 0;
    };

    // Original: cria os recursos de GPU (render thread).
    UISurface(EngineThread* owner, filament::Engine* engine, uint32_t width, uint32_t height);
    ~UISurface() override;   // original: libera os recursos de GPU (render thread); cópia: nada (R9)

    // Na cópia (UIThread): o frame novo, que vai pelo commitAsync.
    // [D58; DV-55] Verifica o acesso em Debug (LITE_CHECK_ACCESS).
    void setFrame(std::shared_ptr<const Frame> frame) { LITE_CHECK_ACCESS(); m_frame = std::move(frame); }

    // No original, uma vez por frame: sobe o frame sujo para a textura. O
    // callback do descriptor solta a referência ao frame (D45).
    void upload();

    // No original, dentro do frame aberto, depois da cena (como o renderUI de antes).
    void render(filament::Renderer* renderer);

    filament::View* getView() const { return m_view; }

    std::unique_ptr<EngineThreadBounded> copy() const override;
    void applyChanges(const EngineThreadBounded& src, const FlushAccess&) override;

protected:
    // Cópia: só o ponteiro do frame (R19).
    UISurface(const UISurface& original, CopyTag tag);

private:
    void createFilamentResources();
    void destroyFilamentResources();
    void createMaterial();
    void createQuad();

    // Frame atual; sujo = ainda não subiu para a textura.
    std::shared_ptr<const Frame> m_frame;
    bool m_dirty = false;

    // Só no original.
    filament::Engine* m_engine = nullptr;
    uint32_t m_width = 0;
    uint32_t m_height = 0;
    filament::View* m_view = nullptr;
    filament::Scene* m_scene = nullptr;
    filament::Camera* m_camera = nullptr;
    utils::Entity m_cameraEntity;
    filament::Texture* m_texture = nullptr;
    filament::Material* m_material = nullptr;
    filament::MaterialInstance* m_materialInstance = nullptr;
    filament::VertexBuffer* m_vertexBuffer = nullptr;
    filament::IndexBuffer* m_indexBuffer = nullptr;
    utils::Entity m_quadEntity;
    bool m_filamentResourcesCreated = false;
};

} // namespace lite
