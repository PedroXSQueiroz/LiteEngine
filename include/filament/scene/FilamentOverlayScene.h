#pragma once

#include <filament/scene/FilamentScene.h>

// Cena de OVERLAY: uma FilamentScene que NÃO é dona do frame e NÃO se desenha.
//
// A Scene do core é dona do ciclo do frame (prepareRender → beginFrame,
// finishRender → endFrame). A cena de overlay é o overlay genérico do renderer
// (DV-30), desenhada dentro do frame da cena principal, então abrir/fechar
// frame aqui seria um segundo beginFrame no mesmo swapchain. Por isso as duas
// fases são neutralizadas.
//
// Os creates desta cena são instanciados no flush da render thread (passo 3),
// FORA do frame: FEngine::prepare() faz o commit das MaterialInstance uma vez
// por frame, dentro do beginFrame, e uma instância criada depois disso chegaria
// ao render pass com descriptor set sem handle (o Filament aborta).
// renderScene() aqui é no-op: quem desenha a view do overlay é o renderer,
// dentro do frame, depois da cena 3D e antes da UI (DV-30).
//
// Consequência de tipo: esta cena não recebe swapChain (não tem o que fazer com
// ele). Também não recebe UIRenderer — a composição da UI é da cena principal.
//
// A deleção é do finalizeDeletion do renderer, roteada pela Scene dona (D69).
class FilamentOverlayScene : public FilamentScene {

public:
    FilamentOverlayScene(
        lite::EngineThread* ownerThread,
        std::unique_ptr<lite::FilamentInstanceFactory> instanceFactory,
        filament::Renderer* filamentRenderer,
        filament::Scene* filamentScene,
        filament::View* view
    ) : FilamentScene(
            ownerThread,
            std::move(instanceFactory),
            nullptr,            // sem UI: Scene::update e renderUI já são null-guarded
            filamentRenderer,
            filamentScene,
            view,
            nullptr             // sem swapChain: esta cena não abre frame
        )
    {

    };

    // Sem beginFrame: o frame já está aberto pela cena principal.
    virtual bool prepareRender() override { return true; };

    // Sem desenho: o render pass da view do overlay é disparado pelo renderer,
    // dentro do frame (DV-30).
    virtual bool renderScene() override { return true; };

    // Sem endFrame: quem fecha o frame é a cena principal.
    virtual bool finishRender() override {
        return true;
    };

};
