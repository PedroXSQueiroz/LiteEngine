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
#include <future>

#include <core/concepts/EngineConcepts.h>
#include <core/assets/instanceFactory/Asset3dInstanceFactory.h>
#include <core/data/assets/Asset3dData.h>
#include <core/SceneScopeSystem.h>
#include <core/threading/EngineThread.h>
#include <core/threading/EngineThreadCommand.h>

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

        // ownerThread: thread dona, imutável depois da construção [D68]. O
        // renderer passa a si mesmo.
        // [DV-44] A UI chega emprestada: ela é uma EngineThread (UIThread), e a
        // dona é a main.
        Scene(
            EngineThread* ownerThread,
            std::unique_ptr<InstanceFactory> asset3dFactory,
            UIRenderer* uiRenderer
        )
        : m_asset3dFactory(std::move(asset3dFactory))
        , m_uiRenderer(uiRenderer)
        , m_ownerThread(ownerThread){}

        // [D7, D51] Comando: pré-aloca o id no contador da thread dona e o
        // devolve na hora; a instanciação roda no flush da dona (passo 3). Pode
        // ser chamado de outra thread (D68): só enfileira, não lê o estado.
        // deepIds: sem efeito desde a Fase 3, porque todo nó recebe um id do
        // contador ao se registrar (D51).
        int create(const Asset3dData& data, const std::vector<std::unique_ptr<MaterialData>>& materials, TransformType transform, bool /*deepIds*/ = false) {
            // O comando leva cópias PRÓPRIAS dos dados e dos materiais (como
            // antes): unique_ptr não é copiável, e a instanciação acontece
            // depois, na thread dona. Ficam em shared_ptr porque o
            // std::function exige uma lambda copiável (D16).
            auto materialsCopy = std::make_shared<std::vector<std::unique_ptr<MaterialData>>>();
            materialsCopy->reserve(materials.size());
            for (const auto& material : materials) {
                materialsCopy->push_back(material ? material->clone() : nullptr);
            }
            std::shared_ptr<Asset3dData> dataCopy = data.clone();

            const int id = m_ownerThread->allocateId();

            CreateCommand command;
            command.instantiate = [this, id, dataCopy, materialsCopy, transform]() {
                // A raiz se registra com o id pré-alocado [DV-06].
                Asset3DReference instance = m_asset3dFactory->instantiateAsset(*dataCopy, transform, *materialsCopy, m_ownerThread, id);
                if (instance) {
                    // [D52/DV-14] Esta Scene como dona da raiz e de todos os filhos.
                    assignOwnerScene(*instance);
                }
                std::lock_guard<std::mutex> lock(m_instancesMutex);
                m_3dInstances.emplace(id, std::move(instance));
            };
            m_ownerThread->enqueue(std::move(command));
            return id;
        }

        // [D35] Não bloqueia: devolve nulo se o id não estiver instanciado.
        // Só na dona (R1).
        AssetType* get(int id) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);

            auto it = m_3dInstances.find(id);
            return it != m_3dInstances.end() ? it->second.get() : nullptr;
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

        // [D7, D52] Comando: no flush da dona (passo 6), o predicado roda sobre
        // os objetos desta Scene (sceneFilter = this), e quem chama recebe as
        // cópias profundas (D15, D50). Pode ser chamado de outra thread (D68).
        // O predicado testa isDeleted() primeiro (R5).
        std::future<CopyList> find(std::function<bool(AssetType*)> criteria) {
            FindCommand command;
            command.sceneFilter = this;
            command.match = [criteria](EngineThreadBounded* object) {
                AssetType* asset = dynamic_cast<AssetType*>(object);
                return asset != nullptr && criteria(asset);
            };
            command.promise = std::make_shared<std::promise<CopyList>>();
            std::future<CopyList> copies = command.promise->get_future();
            m_ownerThread->enqueue(std::move(command));
            return copies;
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

        // [D7, D23] Comando: a marcação acontece no flush da dona (passo 4), e
        // a destruição no flush seguinte (finalizeDeletion, D25). Pode ser
        // chamado de outra thread (D68). Devolve true: o comando foi
        // enfileirado.
        bool destroy(int id) {
            DestroyCommand command;
            command.target = Handle{ m_ownerThread, id };
            m_ownerThread->enqueue(std::move(command));
            return true;
        }

        bool destroy(Asset3DReference instance) {
            // [D7, D23] O mesmo comando, pelo id do objeto (D68: não lê o mapa).
            return destroy(instance->getId());
        }

        // [D25, D69] Passo 2 do flush N+1, chamado pelo finalizeDeletion do
        // renderer: libera a GPU da raiz (destroyAsset da factory) e faz o
        // erase que estava comentado (O2); os destrutores desregistram a
        // subárvore. Um id que não é raiz desta Scene é ignorado: os filhos
        // saem junto com a raiz.
        bool finalizeDeletion(int id) {
            std::lock_guard<std::mutex> lock(m_instancesMutex);
            auto it = m_3dInstances.find(id);
            if (it == m_3dInstances.end()) return false;
            m_asset3dFactory->destroyAsset(it->second.get());
            m_3dInstances.erase(it);
            return true;
        }

        // Fases de render: o update do renderer as chama, intercaladas com os
        // hooks dos systems da thread, na ordem de sempre (D63, §3.8).
        virtual bool prepareRender() { return true; }
        virtual bool renderScene() = 0;
        virtual bool finishRender() { return true; }

        UIRenderer* getCurrentUI()
        {
            return this->m_uiRenderer;
        }

    protected:

        // Composição da UI por cima da cena, dentro do frame aberto. A base não
        // conhece o renderer gráfico concreto — a implementação (ex.:
        // FilamentScene) chama m_uiRenderer->render(rendererConcreto).
        virtual void renderUI() {}

        std::unique_ptr<InstanceFactory> m_asset3dFactory;

        UIRenderer* m_uiRenderer = nullptr;   // [DV-44] emprestado: a main é a dona da UI

        std::map<int, Asset3DReference> m_3dInstances;


    private:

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

        // [D52/DV-14] Grava esta Scene como dona em toda a subárvore (raiz e
        // filhos). Chamado na instanciação do create, no flush da dona.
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
        std::mutex m_instancesMutex;
    };

}
