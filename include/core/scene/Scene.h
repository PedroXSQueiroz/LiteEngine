#pragma once

#include <memory>
#include <map>
#include <vector>
#include <functional>
#include <algorithm>
#include <mutex>
#include <condition_variable>
#include <ranges>
#include <concepts>
#include <type_traits>

#include <core/concepts/EngineConcepts.h>
#include <core/assets/instanceFactory/Asset3dInstanceFactory.h>
#include <core/data/assets/Asset3dData.h>
#include <core/SceneScopeSystem.h>

using namespace std;


namespace lite
{
    template<typename S>
    concept SystemConcept = std::derived_from<S, SceneScopeSystem>;

    // template<SystemConcept SystemType>
    // struct SystemDescriptor{
    //     using SystemClass  = SystemType;
    // };
    
    template<
        Asset3dConcept AssetType,
        TransformConcept TransformType,
        Asset3dInstanceFactoryConcept InstanceFactory,
        UIRendererConcept UIRenderer>
    class Scene {

        public:
        using Asset3DReference = std::unique_ptr<AssetType>;
        using SceneAsset3d = AssetType;
        using SceneTransform = TransformType;
        using SceneAsset3dFactory = InstanceFactory;
        using SceneUIRenderer = UIRenderer; 

        // ownerThread: thread dona, imutável depois da construção [D68]. Quem a
        // preenche é o renderer, na Fase 3; até lá, chega nula.
        Scene(
            EngineThread* ownerThread,
            std::unique_ptr<InstanceFactory> asset3dFactory,
            std::unique_ptr<UIRenderer> uiRenderer
        )
        : m_asset3dFactory(std::move(asset3dFactory))
        , m_uiRenderer(std::move(uiRenderer))
        , m_ownerThread(ownerThread)
        , m_systems(std::vector<std::unique_ptr<SceneScopeSystem>>()){}

        // deepIds: quando true, TODOS os nós da árvore instanciada recebem ids
        // (mesmo espaço de numeração da raiz), permitindo endereçar subobjetos
        // (picking, seleção). Default false — atribuição profunda tem custo por
        // nó e em gameplay normalmente só a raiz importa.
        int create(const Asset3dData& data, const std::vector<std::unique_ptr<MaterialData>>& materials, TransformType transform, bool deepIds = false) {
            // A entrada da fila leva uma cópia PRÓPRIA dos materiais (mesmo
            // tratamento que data.clone() dá à árvore): unique_ptr não é
            // copiável, e a instanciação acontece depois, na render thread.
            std::vector<std::unique_ptr<MaterialData>> materialsCopy;
            materialsCopy.reserve(materials.size());
            for (const auto& material : materials) {
                materialsCopy.push_back(material ? material->clone() : nullptr);
            }

            std::lock_guard<std::mutex> lock(m_instancesMutex);
            m_creatingObjects.push_back({ ++m_lastId, data.clone(), std::move(materialsCopy), transform, deepIds });
            return m_lastId;
        }

        AssetType* get(int id) {
            std::unique_lock<std::mutex> lock(m_instancesMutex);

            auto it = m_3dInstances.find(id);
            if (it != m_3dInstances.end()) return it->second.get();

            bool inQueue = std::any_of(m_creatingObjects.begin(), m_creatingObjects.end(),
                                       [id](const CreationEntry& e){ return e.id == id; });
            if (!inQueue) return nullptr;

            m_instantiatedCV.wait(lock, [&]{
                return m_3dInstances.contains(id);
            });

            return m_3dInstances.at(id).get();
        }

        // Busca por id em TODA a hierarquia (raízes e filhos com deepIds).
        // Retorna o tipo BASE dos nós — filhos (ex.: meshes) não são AssetType,
        // então o get() clássico não consegue devolvê-los. Solução interina até
        // o índice de nós por id: busca linear recursiva, O(total de nós).
        // Ao contrário de get(), NÃO espera instanciação: ids de filhos só
        // nascem durante instantiate(), então id desconhecido retorna nullptr.
        Asset3dInstance<TransformType>* getNode(int id) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);

            auto it = m_3dInstances.find(id);
            if (it != m_3dInstances.end()) return it->second.get();

            for (auto& [rootId, root] : m_3dInstances) {
                if (!root) continue;
                if (auto* found = findNodeById(*root, id)) return found;
            }
            return nullptr;
        }

        std::vector<AssetType*> find(std::function<bool(AssetType*)> criteria) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);
            std::vector<AssetType*> result;
            for (const auto& [key, value] : m_3dInstances) {
                if (criteria(value.get())) result.push_back(value.get());
            }
            return result;
        }

        std::vector<AssetType*> getAll()
        {
            // [Fase 0] Trava como find/getNode: o Salvar chama getAll da thread
            // de UI do CEF enquanto o instantiate() da render thread insere no
            // mapa. Os ponteiros devolvidos continuam emprestados (dono = Scene).
            std::lock_guard<std::mutex> lock(m_instancesMutex);

            std::vector<AssetType*> instances;

            for(const auto&[id, instance] : m_3dInstances)
            {
                instances.push_back(instance.get());
            }
            // std::ranges::copy(m_3dInstances | std::views::values, std::back_inserter(instances));
            return instances;
        }

        bool destroy(int id) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);
            if(this->m_3dInstances.contains(id))
            {
                if( this->m_asset3dFactory->destroyAsset(this->m_3dInstances.at(id).get()) )
                {
                    // this->m_3dInstances.erase(id);
                    return true;
                }
            }

            return false;
        }

        bool destroy(Asset3DReference instance) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);
            //FIXME: TEM QUE HAVER UMA FORMA MAIS EFICIENTE DE FAZER ISSO,
            // A CENA PODE TER MUITOS OBETOS E SERÁ RUIM ITERAR EM TODOS
            for (auto it = m_3dInstances.begin(); it != m_3dInstances.end(); ++it) {
                if (it->second.get() == instance.get()) {
                    if( this->m_asset3dFactory->destroyAsset(it->second.get()) )
                    {
                        // this->m_3dInstances.erase(it);
                        return true;
                    }
                }
            }

            return false;
        }

        virtual bool prepareRender() { return true; }
        virtual bool finishRender() { return true; }

        virtual bool update(float deltaTime = 0.0f)
        {
            /*TODO: MAIN LOOP VAI SER AQUI?
                    CASO SIM, TALVEZ O CICLO SEJA
                    1. PROCESSA INPUT
                        1.1 VAIU SER NECESSÁRIO UMA INTERFACE COMUM PARA INPUT ?
                    2. PROCESSA LÓGICA DE GAME (NO MOMENTO, SÓ A ATUALIZAÇÃO DO CURSOR)
                        2.1 COMO FAZER ISSO AGNÓSTICO?
                        2.2 NO FUTURO ELE VAI LUPAR ENTRE OS ASSETS E INVOCAR AS LÓGICAS DELES E DE SEUS COMPONENTES
            */

            instantiate();

            for(auto& system : m_systems) system->onFrameBegin(deltaTime);

            if(this->m_uiRenderer) this->m_uiRenderer->update();

            if(this->prepareRender())
            {
                for(auto& system : m_systems) system->onRenderPrepared(deltaTime);

                for(auto& system : m_systems) system->preRenderScene(deltaTime);

                renderScene();

                for(auto& system : m_systems) system->postRenderScene(deltaTime);

                this->renderUI();

                for(auto& system : m_systems) system->onSceneRendered(deltaTime);

                this->finishRender();
            }

            for(auto& system : m_systems) system->onFrameEnd(deltaTime);

            return true;
        }

        // THREADING: registrar/remover antes de SceneRenderer::start() (main
        // thread) ou via postCommand (render thread) — o vetor não tem lock.
        void addSystem(std::unique_ptr<SceneScopeSystem> system) { m_systems.push_back(std::move(system)); }

        // A Scene é dona dos systems: remover DESTRÓI o system, na thread de
        // quem chamar.
        void removeSystem(SceneScopeSystem* system) {
            m_systems.erase(
                std::remove_if(
                    m_systems.begin(),
                    m_systems.end(),
                    [system](const std::unique_ptr<SceneScopeSystem>& current){
                        return current.get() == system;
                    }
                ),
                m_systems.end()
            );
        }

        template<SystemConcept SystemType>
        SystemType* getSystemOfType(){
            
            for(auto& system : m_systems)
            {
                SystemType* systemRequested = nullptr;
                if( systemRequested = dynamic_cast<SystemType*>(system.get()) )
                {
                    return systemRequested;
                }
            }

            return nullptr;
        }

        UIRenderer* getCurrentUI()
        {
            return this->m_uiRenderer.get();
        }

    protected:

        virtual bool renderScene() = 0;

        // Composição da UI por cima da cena, dentro do frame aberto. A base não
        // conhece o renderer gráfico concreto — a implementação (ex.:
        // FilamentScene) chama m_uiRenderer->render(rendererConcreto).
        virtual void renderUI() {}

        std::unique_ptr<InstanceFactory> m_asset3dFactory;

        std::unique_ptr<UIRenderer> m_uiRenderer;

        std::map<int, Asset3DReference> m_3dInstances;


    private:

        struct CreationEntry {
            int id;
            std::unique_ptr<Asset3dData> data;
            std::vector<std::unique_ptr<MaterialData>> materials;
            TransformType transform;
            bool deepIds = false;
        };

        void instantiate() {
            std::vector<CreationEntry> batch;
            {
                std::lock_guard<std::mutex> lock(m_instancesMutex);
                batch = std::move(m_creatingObjects);
            }

            for (auto& entry : batch) {
                Asset3DReference instance = m_asset3dFactory->instantiateAsset(*entry.data, entry.transform, entry.materials, m_ownerThread);
                {
                    std::lock_guard<std::mutex> lock(m_instancesMutex);
                    if (instance) {
                        // A raiz recebe o MESMO id pré-alocado no create()
                        // (chave do mapa); filhos entram no mesmo espaço de
                        // numeração quando deepIds.
                        instance->setId(entry.id);
                        if (entry.deepIds) {
                            assignChildIds(*instance);
                        }
                        // [D52/DV-14] Esta Scene como dona da raiz e de todos os filhos.
                        assignOwnerScene(*instance);
                    }
                    m_3dInstances.emplace(entry.id, std::move(instance));
                }
                m_instantiatedCV.notify_all();
            }
        }

        // Percurso em profundidade atrás de um id. Chamar com m_instancesMutex
        // adquirido (getNode).
        static Asset3dInstance<TransformType>* findNodeById(
            Node& node, int id
        ) {
            // Os elos da árvore são Node; id só existe no Asset3dInstance.
            if (auto* instance = dynamic_cast<Asset3dInstance<TransformType>*>(&node)) {
                if (instance->getId() == id) return instance;
            }
            for (auto& child : node.children) {
                if (auto* found = findNodeById(*child, id)) return found;
            }
            return nullptr;
        }

        // Atribui ids a toda a subárvore (percurso determinístico, mesmo espaço
        // de m_lastId). Chamar com m_instancesMutex adquirido.
        void assignChildIds(Node& node) {
            for (auto& child : node.children) {
                if (auto* instance = dynamic_cast<Asset3dInstance<TransformType>*>(child.get())) {
                    instance->setId(++m_lastId);
                }
                assignChildIds(*child);
            }
        }

        // [D52/DV-14] Grava esta Scene como dona em toda a subárvore (raiz e
        // filhos). Chamado no instantiate, junto do assignChildIds.
        void assignOwnerScene(Node& node) {
            if (auto* instance = dynamic_cast<Asset3dInstance<TransformType>*>(&node)) {
                instance->setOwnerScene(this);
            }
            for (auto& child : node.children) {
                assignOwnerScene(*child);
            }
        }

        // [D68] Thread dona, imutável depois da construção.
        EngineThread* const m_ownerThread;
        int m_lastId = 0;
        std::vector<std::unique_ptr<SceneScopeSystem>> m_systems;
        std::vector<CreationEntry> m_creatingObjects;
        std::mutex m_instancesMutex;
        std::condition_variable m_instantiatedCV;
    };

}
