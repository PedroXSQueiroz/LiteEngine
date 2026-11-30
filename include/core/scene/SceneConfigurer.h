#pragma once

#include <core/SceneScopeSystem.h>
#include <core/scene/Scene.h>
#include <core/ui/elements/UIElements.h>
#include <core/concepts/EngineConcepts.h>

#include <memory>
#include <vector>

namespace lite{

    class ViewThread;
    class SceneThread;
    class UIThread;

    template<SceneConcept SceneType>
    class SceneConfigurer{

        public:

        // [§3.3, passo 3; DV-52] Roda antes de qualquer thread subir e só
        // registra: os systems (addSystem) e as tarefas de setup (addSetupTask)
        // de cada thread (Pedro: "Pelo configure()"). A Scene ainda não existe;
        // quem precisa dela a lê dentro das tarefas.
        virtual void configure(ViewThread* viewThread, SceneThread* sceneThread, UIThread* uiThread) = 0;

    };

}