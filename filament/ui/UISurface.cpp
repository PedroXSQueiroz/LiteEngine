#include <filament/ui/UISurface.h>

#include <filament/Engine.h>
#include <filament/View.h>
#include <filament/Scene.h>
#include <filament/Camera.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/VertexBuffer.h>
#include <filament/IndexBuffer.h>
#include <filament/RenderableManager.h>
#include <filament/Renderer.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>
#include <math/vec2.h>
#include <math/vec3.h>

#include <cstddef>
#include <fstream>
#include <iostream>

namespace lite {

UISurface::UISurface(EngineThread* owner, filament::Engine* engine, uint32_t width, uint32_t height)
    : EngineThreadBounded(owner)
    , m_engine(engine)
    , m_width(width)
    , m_height(height)
{
    createFilamentResources();
}

UISurface::UISurface(const UISurface& original, CopyTag tag)
    : EngineThreadBounded(original, tag)
    , m_frame(original.m_frame) {}

UISurface::~UISurface() {
    destroyFilamentResources();
}

std::unique_ptr<EngineThreadBounded> UISurface::copy() const {
    return std::unique_ptr<EngineThreadBounded>(new UISurface(*this, CopyTag{}));
}

void UISurface::applyChanges(const EngineThreadBounded& src, const FlushAccess&) {
    // O handle liga a cópia ao original: ela saiu do copy() desta classe.
    const auto& changed = static_cast<const UISurface&>(src);

    // [D44, D37] Troca o ponteiro do frame e marca sujo; o upload é no update.
    if (m_frame != changed.m_frame) {
        m_frame = changed.m_frame;
        m_dirty = true;
    }
}

void UISurface::upload() {
    if (!m_dirty || !m_frame || !m_texture) return;
    m_dirty = false;

    // [D45] O PixelBufferDescriptor consome o buffer de forma assíncrona: o
    // frame fica vivo até o callback, que solta a referência.
    auto* holder = new std::shared_ptr<const Frame>(m_frame);
    filament::Texture::PixelBufferDescriptor pbd(
        (*holder)->pixels.data(),
        (*holder)->pixels.size(),
        filament::Texture::Format::RGBA,
        filament::Texture::Type::UBYTE,
        [](void*, size_t, void* user) {
            delete static_cast<std::shared_ptr<const Frame>*>(user);
        },
        holder);

    m_texture->setImage(*m_engine, 0, std::move(pbd));
}

void UISurface::render(filament::Renderer* renderer) {
    if (m_view) {
        renderer->render(m_view);
    }
}

void UISurface::createFilamentResources() {
    if (m_filamentResourcesCreated) return;

    createMaterial();
    createQuad();

    //TODO: PODERIA SER USADA A MESMA VIEW QUE JÁ É USADA PARA O RESTO E ASSIM NÃO PRECISANDO CHAMAR MAIS UM RENDER?
    m_scene = m_engine->createScene();
    m_view = m_engine->createView();

    utils::EntityManager& em = utils::EntityManager::get();
    m_cameraEntity = em.create();
    m_camera = m_engine->createCamera(m_cameraEntity);

    m_camera->setProjection(filament::Camera::Projection::ORTHO,
        0, 1, 0, 1, -1, 1);

    m_view->setCamera(m_camera);
    m_view->setScene(m_scene);
    m_view->setViewport(filament::Viewport(0, 0, m_width, m_height));
    m_view->setPostProcessingEnabled(false);
    m_view->setBlendMode(filament::View::BlendMode::TRANSLUCENT);

    m_scene->addEntity(m_quadEntity);

    m_filamentResourcesCreated = true;
}

void UISurface::destroyFilamentResources() {
    if (!m_filamentResourcesCreated || !m_engine) return;

    if (!m_quadEntity.isNull()) {
        m_engine->destroy(m_quadEntity);
        m_quadEntity = utils::Entity();
    }
    if (m_vertexBuffer) { m_engine->destroy(m_vertexBuffer); m_vertexBuffer = nullptr; }
    if (m_indexBuffer) { m_engine->destroy(m_indexBuffer); m_indexBuffer = nullptr; }
    if (m_materialInstance) { m_engine->destroy(m_materialInstance); m_materialInstance = nullptr; }
    if (m_material) { m_engine->destroy(m_material); m_material = nullptr; }
    if (m_texture) { m_engine->destroy(m_texture); m_texture = nullptr; }
    if (m_view) { m_engine->destroy(m_view); m_view = nullptr; }
    if (m_scene) { m_engine->destroy(m_scene); m_scene = nullptr; }
    if (m_camera) {
        m_engine->destroyCameraComponent(m_cameraEntity);
        utils::EntityManager::get().destroy(m_cameraEntity);
        m_camera = nullptr;
        m_cameraEntity = utils::Entity();
    }

    m_filamentResourcesCreated = false;
}

void UISurface::createMaterial() {
    std::string matPath = "D:/Workspace/LiteEngine/core/resources/filament/materials/ui_overlay.filamat";
    std::ifstream file(matPath, std::ios::binary);

    if (!file.is_open()) {
        std::cerr << "[UISurface] Material not found: " << matPath << std::endl;
        return;
    }

    std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), {});
    file.close();

    m_material = filament::Material::Builder()
        .package(data.data(), data.size())
        .build(*m_engine);

    m_materialInstance = m_material->createInstance();

    m_texture = filament::Texture::Builder()
        .width(m_width).height(m_height).levels(1)
        .format(filament::Texture::InternalFormat::RGBA8)
        .sampler(filament::Texture::Sampler::SAMPLER_2D)
        .build(*m_engine);

    filament::TextureSampler sampler(
        filament::TextureSampler::MinFilter::LINEAR,
        filament::TextureSampler::MagFilter::LINEAR);
    m_materialInstance->setParameter("texture", m_texture, sampler);
}

void UISurface::createQuad() {
    struct Vertex {
        filament::math::float3 position;
        filament::math::float2 uv;
    };

    static const Vertex vertices[] = {
        {{0, 0, 0}, {0, 0}},
        {{1, 0, 0}, {1, 0}},
        {{1, 1, 0}, {1, 1}},
        {{0, 1, 0}, {0, 1}},
    };

    static const uint16_t indices[] = { 0, 1, 2, 0, 2, 3 };

    m_vertexBuffer = filament::VertexBuffer::Builder()
        .vertexCount(4)
        .bufferCount(1)
        .attribute(filament::VertexAttribute::POSITION, 0,
                   filament::VertexBuffer::AttributeType::FLOAT3, 0, sizeof(Vertex))
        .attribute(filament::VertexAttribute::UV0, 0,
                   filament::VertexBuffer::AttributeType::FLOAT2,
                   offsetof(Vertex, uv), sizeof(Vertex))
        .build(*m_engine);

    m_vertexBuffer->setBufferAt(*m_engine, 0,
        filament::VertexBuffer::BufferDescriptor(vertices, sizeof(vertices)));

    m_indexBuffer = filament::IndexBuffer::Builder()
        .indexCount(6)
        .bufferType(filament::IndexBuffer::IndexType::USHORT)
        .build(*m_engine);

    m_indexBuffer->setBuffer(*m_engine,
        filament::IndexBuffer::BufferDescriptor(indices, sizeof(indices)));

    utils::EntityManager& em = utils::EntityManager::get();
    m_quadEntity = em.create();

    filament::RenderableManager::Builder(1)
        .boundingBox({{0, 0, 0}, {1, 1, 0.1f}})
        .material(0, m_materialInstance)
        .geometry(0, filament::RenderableManager::PrimitiveType::TRIANGLES,
                  m_vertexBuffer, m_indexBuffer, 0, 6)
        .culling(false)
        .receiveShadows(false)
        .castShadows(false)
        .build(*m_engine, m_quadEntity);
}

} // namespace lite
