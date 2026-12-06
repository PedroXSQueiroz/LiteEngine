// NOMINMAX deve vir antes de qualquer include Windows/CEF
#define NOMINMAX

#include <memory.h>
#include <stdio.h>
#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>
#include <functional>
#include <string>
#include <format>
#include <filesystem>

#include <SDL.h>
#include <SDL_syswm.h>
#define SDL_MAIN_HANDLED

#include <assimp/importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/vector3.h>
#include <flatbuffers/data/assets/IO/FlatBuffersSceneSerializer.h>

// New agnostic architecture
#include <core/data/assets/Asset3dData.h>
#include <core/data/assets/MaterialData.h>
#include <core/data/assets/Asset3dInstance.h>
#include <core/data/assets/MeshAsset3dInstance.h>
#include <core/data/DTOs/MeshAsset3dInstanceDTO.h>
#include <core/data/assets/IO/SceneSerializer.h>
#include <core/data/assets/IO/SceneDTOMapper.h>
#include <core/data/assets/IO/Asset3dDTOMapper.h>
#include <core/data/assets/IO/DummySceneSerializer.h>
#include <core/assets/assetManager/Asset3dDataManager.h>
#include <core/UI/UIInstance.h>
#include <core/scene/Scene.h>
#include <core/view/View.h>
#include <core/view/ViewThread.h>
#include <core/scene/SceneThread.h>
#include <core/scene/SceneConfigurer.h>
#include <core/scene/SceneFactory.h>
#include <editor/EditorSceneConfigurer.h>
#include <editor/systems/EditorNavigationSystem.h>
#include <assimp/assets/importer/AssimpImporter.h>
#include <filament/assets/instanceFactory/FilamentInstanceFactory.h>
#include <filament/editor/FilamentWireframeSystem.h>
#include <filament/utils/FilamentTransformUtils.h>
#include <filament/utils/FilamentUtils.h>
#include <filament/scene/FilamentScene.h>
#include <filament/scene/FilamentSceneRenderer.h>
#include <filament/scene/FilamentOverlayScene.h>
#include <filament/editor/FilamentEditorSceneConfigurer.h>
#include <filament/view/SDL/SDLFilamentView.h>

#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>
#include <CEF/ui/elements/CEF_UIElements.h>
#include <CEF/ui/CEF_Filament_UIInstance.h>

#include <CEF/CEF_UIApp.h>

// GLM for renderer-agnostic math
#include <glm/glm.hpp>

#include <core/input/InputEvent.h>
#include <filament/editor/FilamentObjectSelectorSystem.h>
#include <filament/editor/FilamentGizmoSystem.h>

#include <core/utils/MathUtils.h>

using namespace std;
using namespace lite;

// [§3.12; DV-36] O sdlKeyToInputKey foi para o SdlInputTranslator, o único
// lugar com tipos do SDL.



class DummySceneDTOMapper : public SceneDTOMapper<
        FilamentAsset3dInstance,
        FilamentAsset3dTransform,
        FilamentInstanceFactory,
        FilamentScene
>{
    virtual SceneDTO buildBaseSceneDto(
        FilamentScene* scene
    ){
        SceneDTO sceneDto;

        // Nada aqui sai da `scene`: a Scene não tem id, não conhece o IBL (é do
        // SceneRenderer, ver FIXME no SceneDTO) e não guarda os MaterialData
        // depois da instanciação. Enquanto essas fontes não existirem, o dummy
        // repete os mesmos literais que a main usa no setIBL.
        sceneDto.ibl.path      = "D:/Workspace/LiteEngine/3rd_party/filament/out/samples/assets/ibl/lightroom_14b";
        sceneDto.ibl.intensity = 30000.0f;

        // id fica -1 e materials fica vazio: sem fonte de dados hoje.
        return sceneDto;
    }
};

class DummyAsset3dDTOMapper : public Asset3dDTOMapper {

    // Par (entidade, DTO) que este mapper atende: o nó "puro" da cena Filament
    // e o DTO base. typeid do TIPO (não de instância) — é o que o registry
    // compara com typeid(*entity) na hora de escolher o mapper.
    virtual std::type_index getEntityTypeIndex() override
    {
        return std::type_index(typeid(FilamentAsset3dInstance));
    }

    virtual std::type_index getDTOTypeIndex() override
    {
        return std::type_index(typeid(Asset3dInstanceDTO));
    }

    // Direção de load: sem factory/engine aqui não há como materializar um nó.
    virtual Node* fromDto(const Asset3dInstanceDTO& dto)
    {
        return nullptr;
    }

    virtual std::unique_ptr<Asset3dData> fromDtoToData(const Asset3dInstanceDTO& dto) override
    {
        return std::make_unique<Asset3dData>(dto.name, dto.localTransform);
    }

    virtual std::unique_ptr<Asset3dInstanceDTO> nodeToDto(Node* node)
    {
        auto dto = std::make_unique<Asset3dInstanceDTO>();

        // Os elos da árvore são Node; id/name/visible/transform só existem no
        // Asset3dInstance. Sem o cast não há o que copiar.
        auto* instance = dynamic_cast<Asset3dInstance<FilamentAsset3dTransform>*>(node);
        if (!instance) return dto;

        dto->id             = instance->getId();
        dto->name           = instance->name;
        dto->localTransform = instance->getLocalMatrix();
        dto->visible        = instance->isVisible();

        // children fica vazio de propósito: a recursão é do toDto, não daqui.
        return dto;
    }
};

class DummyMeshAsset3dDTOMapper : public DummyAsset3dDTOMapper 
{
    virtual std::type_index getEntityTypeIndex() override
    {
        return std::type_index(typeid(FilamentMeshAsset3dInstance));
    }

    virtual std::type_index getDTOTypeIndex() override
    {
        return std::type_index(typeid(MeshAsset3dInstanceDTO));
    }

    virtual std::unique_ptr<Asset3dData> fromDtoToData(const Asset3dInstanceDTO& dto) override
    {
        // MeshAsset3dData não herda os construtores de Asset3dData, então
        // nome e transform entram por atribuição.
        auto data = std::make_unique<MeshAsset3dData>();
        data->name           = dto.name;
        data->localTransform = dto.localTransform;

        // A geometria só existe na filha do DTO e o parâmetro é a base. Cast
        // falho = DTO que não é de mesh: devolve o nó com nome/transform e sem
        // geometria, mesmo critério do nodeToDto acima.
        const auto* meshDto = dynamic_cast<const MeshAsset3dInstanceDTO*>(&dto);
        if (!meshDto) return data;

        data->positions    = meshDto->positions;
        data->normals      = meshDto->normals;
        data->uvs          = meshDto->uvs;
        data->indices      = meshDto->indices;
        data->boundsMin    = meshDto->boundsMin;
        data->boundsMax    = meshDto->boundsMax;
        data->materialName = meshDto->materialName;

        // center/radius não viajam no DTO — recalculados com as mesmas fórmulas
        // do AssimpImporter::populateMeshData.
        data->center = (meshDto->boundsMin + meshDto->boundsMax) * 0.5f;
        data->radius = glm::length(meshDto->boundsMax - meshDto->boundsMin) * 0.5f;

        return data;
    }

    virtual std::unique_ptr<Asset3dInstanceDTO> nodeToDto(Node* node) override
    {
        auto dto = std::make_unique<MeshAsset3dInstanceDTO>();

        // Cast para o contrato AGNÓSTICO de mesh — é dele que sai a geometria,
        // então qualquer implementação de mesh serve, não só a Filament.
        auto* mesh = dynamic_cast<MeshAsset3dInstance<FilamentAsset3dTransform>*>(node);
        if (!mesh) return dto;

        // Campos base: mesmo conjunto que o mapper pai copia.
        dto->id             = mesh->getId();
        dto->name           = mesh->name;
        dto->localTransform = mesh->getLocalMatrix();
        dto->visible        = mesh->isVisible();
        dto->materialName   = mesh->materialName;

        dto->positions = mesh->getVertex();
        dto->normals   = mesh->getNormals();

        // Sai VAZIO por enquanto: a implementação Filament não guarda UVs
        // CPU-side (não há cpuUvs), então getUVS() devolve vetor vazio.
        dto->uvs = mesh->getUVS(0);

        // O contrato agnóstico devolve int64_t; o DTO — e o IndexBuffer da
        // Filament, que é UINT32 — trabalham com uint32_t.
        const std::vector<int64_t> indices = mesh->getIndex();
        dto->indices.reserve(indices.size());
        for (int64_t index : indices) {
            dto->indices.push_back(static_cast<uint32_t>(index));
        }

        // {min, max} no espaço LOCAL do mesh. getBoundingBox() é lazy: calcula
        // a partir das posições na primeira chamada.
        const std::vector<glm::vec3> bounds = mesh->getBoundingBox();
        if (bounds.size() >= 2) {
            dto->boundsMin = bounds[0];
            dto->boundsMax = bounds[1];
        }

        // children fica vazio de propósito: a recursão é do toDto, não daqui.
        return dto;
    }
};

int main(int argc, char** argv){

    /*----------------------------------------------------------------------------
    [§3.3, passo 1] CEF SUBPROCESS HANDLING - DEVE SER O PRIMEIRO!
    ----------------------------------------------------------------------------*/
    CefMainArgs cef_args(GetModuleHandle(nullptr));
    CefRefPtr<CEF_UIApp> cef_app = new CEF_UIApp();
    int exit_code = CefExecuteProcess(cef_args, cef_app.get(), nullptr);
    if (exit_code >= 0) {
        return exit_code;
    }

    /*----------------------------------------------------------------------------
    SETUP WINDOW
    ----------------------------------------------------------------------------*/
    const int SCREEN_WIDTH = 1980;
    const int SCREEN_HEIGHT = 1080;

#ifdef _WIN32
    SetEnvironmentVariableA("OPENGL_DRIVER", "opengl32");
#endif

    /*----------------------------------------------------------------------------
    [§3.3, passo 2] AS THREADS: construídas, não lançadas (DV-02). A main é a
    dona de todas. O renderer pega a ViewThread e a UI emprestadas, então as
    duas nascem antes dele e morrem depois.
    ----------------------------------------------------------------------------*/
    // [D47; DV-36] A janela nasce no setup da ViewThread, que publica o handle
    // nativo e o tamanho REAL antes do ready (D70): FULLSCREEN_DESKTOP ignora o
    // tamanho pedido e assume a resolução do desktop.
    ViewThread viewThread(std::make_unique<SDLFilamentView>(SCREEN_WIDTH, SCREEN_HEIGHT));

    // [DV-44, DV-48] A UI nasce com o tamanho pedido: o real só sai no
    // view.waitReady(), e a main o entrega antes do launch dela.
    auto ui = std::make_unique<CEF_Filament_UIRendererThreaded>(SCREEN_WIDTH, SCREEN_HEIGHT);

    // [DV-48] O renderer lê a janela da ViewThread no setup.
    FilamentSceneRenderer sceneRenderer(&viewThread, ui.get());

    SceneThread sceneThread;

    /*----------------------------------------------------------------------------
    [§3.3, passo 3] CONFIGURER: nenhuma thread ativa (DV-52)
    ----------------------------------------------------------------------------*/
    auto importer = std::make_unique<AssimpImporter>();

    /*----------------------------------------------------------------------------
    SETUP SERIALIZER
    ----------------------------------------------------------------------------*/
    SceneSerializer* sceneSerialzer = new FlatBuffersSceneSerializer();
    SceneDTOMapper<
        FilamentAsset3dInstance,
        FilamentAsset3dTransform,
        FilamentInstanceFactory,
        FilamentScene>* sceneMapper = new DummySceneDTOMapper();

    sceneMapper->registerMapper( new DummyAsset3dDTOMapper() );
    sceneMapper->registerMapper( new DummyMeshAsset3dDTOMapper() );

    Asset3dDataManager assetManager("D://lite_engine_assets"); 

    /*----------------------------------------------------------------------------
    SETUP UI (CEF)
    ----------------------------------------------------------------------------*/
    // [DV-52] Pela UI da main, não pela Scene: o configurer usa o UIInstance
    // antes de o renderer subir.
    lite::UIInstance<CEF_Filament_UIRendererThreaded>* uiInstance = new lite::CEF_Filament_UIInstance(ui.get());

    lite::EditorSceneConfigurer<
            FilamentScene, 
            FilamentOverlayScene, 
            FilamentAsset3dTransform,
            FilamentAsset3dInstance,
            FilamentMeshAsset3dInstance,
            FilamentInstanceFactory,
            CEF_Filament_UIRendererThreaded>* 
        configurer = new lite::FilamentEditorSceneConfigurer(
            importer.get(), 
            &sceneRenderer,
            uiInstance,
            sceneSerialzer,
            sceneMapper
        );

    configurer->configure(&viewThread, &sceneThread, ui.get());

    /*----------------------------------------------------------------------------
    [§3.3, passos 4–8] SUBIDA, na ordem
    ----------------------------------------------------------------------------*/
    viewThread.launch();
    viewThread.waitReady();       // [D70] handle nativo + tamanho publicados

    sceneRenderer.launch();
    sceneRenderer.waitReady();    // [D67] swapchain criada; o laço de pré-início faz flush

    sceneThread.launch();
    sceneThread.waitReady();      // o setup espera os finds do renderer (D67)

    assetManager.launch();
    assetManager.waitReady();

    // [DV-48] O tamanho real da janela, antes do launch da UI.
    ui->resize(static_cast<uint32_t>(viewThread.getWidth()), static_cast<uint32_t>(viewThread.getHeight()));
    ui->start();                  // [DV-45] o start é o launch da UI

    // [§3.3, passo 8] A UI bombeia sozinha.
    viewThread.start();
    sceneRenderer.start();
    sceneThread.start();
    assetManager.start();

    std::cout << "Engine running" << std::endl;

    /*----------------------------------------------------------------------------
    [§3.3, passo 9] ESPERA O PEDIDO DE SAÍDA (fechar a janela / SDL_QUIT)
    ----------------------------------------------------------------------------*/
    viewThread.waitForQuitRequest();

    std::cout << "Shutting down..." << std::endl;

    /*----------------------------------------------------------------------------
    [§3.3, passo 10; D54] DESCIDA, na ordem inversa
    ----------------------------------------------------------------------------*/
    ui->stop();
    sceneThread.stop();
    sceneRenderer.stop();         // destrói a swapchain
    viewThread.stop();
    assetManager.stop();            // destrói a janela; SDL_Quit

    importer.reset();

    std::cout << "Cleanup complete" << std::endl;

    return 0;
}
