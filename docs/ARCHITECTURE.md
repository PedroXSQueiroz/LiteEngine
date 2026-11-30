# LiteEngine — Visão Geral e Índice da Documentação

> Documento de referência para agentes e desenvolvedores. Gerado a partir da análise do código em julho/2026 e **auditado contra o código em 2026-09-19** (branch `abstract_scene`, commit `468dd1d`). Se o código divergir deste documento, o código vence — atualize este arquivo.
>
> **2026-11-29 — refatoração das threads** (branch `concurrence`): a linha do Input e o parágrafo da `main` (§1), a §2, a §4, a §5 e a §6 foram atualizados. Desenho completo em [architecture/threading/HANDOFF-FINAL-v2.md](architecture/threading/HANDOFF-FINAL-v2.md); o que mudou em relação a ele, com as respostas do Pedro, em [architecture/threading/DESVIOS.md](architecture/threading/DESVIOS.md).

## Índice da documentação

| Documento | Conteúdo |
|---|---|
| **este arquivo** | Visão geral, estrutura de diretórios, build, modelo de threads, dívidas técnicas globais, roadmap, regras de design |
| [core.md](core.md) | A camada agnóstica: **concepts em detalhe**, hierarquias completas de classes, `Scene`, UI abstrata, input, sistemas |
| [rendering/filament.md](rendering/filament.md) | Implementação de renderização com Google Filament — quais interfaces do core cada classe implementa |
| [ui/cef.md](ui/cef.md) | Implementação de UI com CEF + React — quais interfaces do core cada classe implementa |
| [assets/assimp.md](assets/assimp.md) | Implementação de importação de assets com Assimp |

## 1. Visão geral

LiteEngine é uma game engine em **C++20** cujo princípio central é a **modularidade extrema**: um `core/` totalmente agnóstico (sem dependência de nenhuma biblioteca de render/UI/física) que coordena renderização, física, IO, input e UI através de **interfaces abstratas e C++20 concepts**. Cada tecnologia concreta vive em seu próprio diretório de integração e se pluga ao core implementando essas interfaces.

| Papel | Tecnologia atual | Diretório | Documentação |
|---|---|---|---|
| Renderização 3D | Google Filament (Vulkan, fallback OpenGL) | `filament/` | [rendering/filament.md](rendering/filament.md) |
| UI | CEF (Chromium offscreen) + React | `CEF/` | [ui/cef.md](ui/cef.md) |
| Importação de assets | Assimp | `assimp/` | [assets/assimp.md](assets/assimp.md) |
| Serialização de cena | FlatBuffers | `flatbuffers/` | [core.md §8](core.md) |
| Janela | SDL2 atrás de `lite::View` | `include/filament/view/SDL/` | [core.md §9](core.md) |
| Input | SDL2 atrás da `View` (o `SdlInputTranslator` é o único lugar com tipos do SDL); binds agnósticos (`InputAction`, `InputBinding`, `InputContext`) na `ViewThread` | `include/core/input/`, `include/filament/view/SDL/` | [core.md §6](core.md) |
| Matemática agnóstica | GLM (header-only) | todo o `core/` | — |
| Física (planejado) | JoltPhysics | `3rd_party/JoltPhysics` (não integrado) | — |
| Animação (planejado) | ozz-animation | `3rd_party/ozz-animation` (não integrado) | — |
| JSON | nlohmann/json | ponte CEF↔C++ | [ui/cef.md](ui/cef.md) |

**Estado do projeto**: o processo de abstração/modularização está **em andamento**. Já validados em runtime (2026-07-20): cena + UI + wireframe, **picking por clique** (`ObjectSelectorSystem`) e o **gizmo de transformação** (`GizmoSystem` — render em overlay, picking dos eixos e drag de translação; escala em tela e os 3 modos ainda em refino). Em **2026-09-20** o gizmo passou a operar **múltiplos objetos** nas três operações, por delta de matriz em torno de um pivô, com os modos "conjunto" e "individual" já implementados (a flag existe, o input que a alterna ainda não) — ver [core.md §4.15](core.md).

**O que mudou entre 2026-08 e 2026-09** (8 commits, nesta ordem):

| Commit | Mudança estrutural |
|---|---|
| `6f2f25d` | `MaterialData` vira **base polimórfica** com `clone()`; parâmetros PBR descem para `MPBRLitMaterialData`. Todo o pipeline passa a transportar `vector<unique_ptr<MaterialData>>`. Nasce o lado instância (`MaterialInstance`/`MPBRLitMaterialInstance`) |
| `498e468`→`3f20c2f` | **Camada de serialização**: DTOs (`core/data/DTOs/`), facade `SceneSerializer`, mappers (`SceneDTOMapper`/`Asset3dDTOMapper`), impl `DummySceneSerializer` e `FlatBuffersSceneSerializer` (+ schema `scene.fbs`) |
| `041b880` | **Refactor de hierarquia**: nasce `lite::Node`, base **não-template** dos elos da árvore; `Asset3dInstance` passa a derivar dela e `parent`/`children`/`addChild` saem para lá |
| `7abaae5`→`7aa5236` | `GizmoSystem` e `EditorNavigationSystem` extraídos da `main` |
| `6705f1f`, `f9d38a7` | **Janela abstraída**: nasce `lite::View`; `SDLFilamentView` passa a ser dono do `SDL_Init` e da janela; `SceneRenderer` recebe `View*` em vez do handle nativo |
| `468dd1d` | **`SceneConfigurer`**: a montagem da cena de editor (systems + UI + IBL + asset inicial) sai da `main` para `EditorSceneConfigurer`/`FilamentEditorSceneConfigurer`. A `Scene` passa a ser **dona** dos systems (`addSystem(unique_ptr)`), ganha `getSystemOfType<T>()` e `getAll()`. `SceneRenderer` vira `template<SceneConcept, CameraConcept>` com `getCurrentCamera()` no contrato |

Desde a refatoração das threads (2026-11), a `main.cpp` é só **lançadora**: `CefExecuteProcess`, a construção das quatro threads (`ViewThread`, renderer, `SceneThread` e UI), o serializer + mappers dummy, o `configurer->configure(view, scene, ui)`, a subida na ordem, a espera do fechamento da janela e a descida (§4). O laço de eventos, o picking e a câmera saíram para as threads e os systems.

## 2. Estrutura de diretórios

```
LiteEngine/
├── CMakeLists.txt            # Build único (alvo `app`)
├── include/                  # TODOS os headers, espelhando a estrutura dos fontes
│   ├── core/                 # Camada agnóstica (nunca inclui Filament/CEF/SDL)
│   │   ├── concepts/         # Os contratos de plugabilidade (umbrella: EngineConcepts.h)
│   │   ├── threading/        # EngineThread, ThreadRegistry, EngineThreadBounded, comandos, Handle
│   │   ├── data/assets/      # Dados CPU, instâncias, materiais + IO/ (mappers e facade)
│   │   ├── data/DTOs/        # DTOs de persistência (agnósticos de formato)
│   │   ├── scene/            # Scene, SceneRenderer, SceneThread, SceneConfigurer, HighlightSet, SceneFactory
│   │   │   └── config/       # ViewportConfig (a base agnóstica)
│   │   ├── input/            # Binds: InputAction, ActionState, InputBinding, InputContext e os eventos
│   │   ├── ui/               # UIThread, UIRenderer, UIInstance e os elementos
│   │   └── view/             # View (janela/superfície abstrata) e ViewThread
│   ├── filament/             # Headers das implementações Filament (inclui view/SDL/, scene/config/ e ui/UISurface)
│   ├── CEF/                  # Headers das implementações CEF
│   ├── assimp/               # Header do AssimpImporter
│   ├── flatbuffers/          # Header do FlatBuffersSceneSerializer
│   └── editor/               # Camada de editor agnóstica (Wireframe, ObjectSelector,
│                             #   Gizmo, EditorSceneConfigurer, systems/)
├── core/src/                 # .cpp da camada core + main.cpp
├── filament/                 # .cpp das implementações Filament
├── CEF/                      # .cpp das implementações CEF + frontend web
│   └── ui/resources/cef-ui/  # App React+Vite+TS (a UI de fato)
├── assimp/                   # .cpp do AssimpImporter
├── flatbuffers/              # .cpp do serializer + scene_generated.h + resources/scene.fbs
├── core/resources/filament/  # Materiais (.mat fonte, .filamat compilado)
├── 3rd_party/                # filament, cef, SDL, glm, flatbuffers, JoltPhysics, ozz, nlohmann
├── docs/                     # Esta documentação (architecture/threading/: handoff e desvios das threads)
├── build/, out/              # Diretórios de build
└── *.txt                     # Notas de planejamento/decisões (ver §7)
```

**Regra de camadas (invariante do projeto)**: `include/core/**` não pode incluir nada de Filament, CEF, SDL ou Assimp. A direção de dependência é sempre `filament | CEF | assimp | flatbuffers → core`, nunca o contrário. Detalhes em [core.md §1](core.md).

> ⚠️ **O invariante está furado em `include/editor/**`** (que a doc trata como parte da camada agnóstica): `editor/EditorSceneConfigurer.h` inclui e usa `FilamentAsset3dTransform` (no botão Carregar). Os `#include <SDL.h>` do `GizmoSystem` e do `EditorNavigationSystem` saíram em 2026-11: a entrada chega pelos eventos dos binds. Ver §5.11.

**Convenções**:
- Namespace `lite` para quase tudo (exceções no namespace global: `FilamentScene`, `FilamentUtils`, `CEF_UIApp`, `CEF_UIRenderProcessHandler`).
- Implementações concretas prefixam a tecnologia: `FilamentXxx`, `CEF_Xxx`, `AssimpXxx`.
- Headers em `include/<camada>/...` espelhando o caminho do `.cpp`.
- Comentários em português e inglês misturados; `TODO:`/`FIXME:` marcam dívidas reais.

## 3. Build

- CMake ≥ 3.15, C++20, MSVC no Windows, runtime **estático** (`MultiThreadedDebug` /MTd — consistência exigida entre `app` e `libcef_dll_wrapper`).
- Alvo único: `app` (executável). Não há testes automatizados.
- `target_compile_definitions(app PRIVATE _HAS_STD_BYTE=0)` — evita conflito `std::byte` vs `byte` do Windows SDK (CEF + Filament + MSVC).
- Filament é consumido **pré-compilado** de `3rd_party/filament/out/` (build Debug). SDL idem (`3rd_party/SDL-release-2.32.10/build/Debug`). CEF via `find_package(CEF)` com `CEF_ROOT=3rd_party/cef`.
- **FlatBuffers é header-only** no build (`3rd_party/flatbuffers/include`); o compilador de schema é um executável à parte. O `scene_generated.h` é **versionado**, não gerado pelo build — regerar manualmente após mexer no schema:
  `3rd_party/flatbuffers/bin/flatc.exe --cpp -o flatbuffers/data/assets/IO flatbuffers/resources/scene.fbs`
- **Todo novo `.cpp` precisa ser adicionado manualmente em `target_sources(app ...)` no CMakeLists.txt** — não há glob. `add_executable(app ...)` lista só `core/src/main.cpp`; todo o resto entra pelo `target_sources`.
- Vários **headers** estão listados em `target_sources` de propósito: é só para aparecerem na solução do Visual Studio (header não vira unidade de compilação por estar ali).
- O frontend da UI precisa de build próprio: `cd CEF/ui/resources/cef-ui && npm install && npm run build` (o C++ carrega `dist/index.html` via `file://`).

Compilar: `cmake -B build && cmake --build build --config Debug` (ou abrir a solução gerada no Visual Studio).

## 4. Modelo de threads (visão transversal)

Desde a refatoração das threads (2026-11; desenho em [architecture/threading/HANDOFF-FINAL-v2.md](architecture/threading/HANDOFF-FINAL-v2.md), Parte 3), o modelo é de **threads donas**. Cada objeto de runtime (`EngineThreadBounded`: instâncias, câmera, configs, `HighlightSet`, `UISurface`, elementos de UI, binds) pertence a uma `EngineThread`, e **só ela toca o original** (R1). Fora dela circulam **cópias** e **comandos**. Cada thread se sincroniza num único ponto seguro, o `flush()`, que roda antes do `update()`. As classes estão em [core.md §11](core.md).

| Thread | Classe | Laço | Dona de | Systems (hooks) |
|---|---|---|---|---|
| View | `ViewThread` (core) | gerenciado (`flush` → `update` → 1 ms) | a janela (pela `View`) e os binds | nenhum |
| Render | `FilamentSceneRenderer` (`SceneRenderer`) | gerenciado | `filament::Engine`, swapchain, Scene principal e de overlay e os objetos delas, câmera, configs, `HighlightSet`, `UISurface` | wireframe (os 6 hooks, na ordem de sempre) |
| Scene | `SceneThread` (core) | gerenciado | nada: guarda cópias | navegação, seleção e gizmo (só `onFrameBegin`/`onFrameEnd`) |
| UI | `CEF_Filament_UIRendererThreaded` (`UIThread`) | **não gerenciado**: bombada na `TID_UI` do CEF por `CefPostDelayedTask` | os `UIElement`s (os painéis possuem os filhos) | nenhum |
| main | — | — | as quatro threads: cria, configura, lança, espera e desce | — |

```
 ViewThread                         Render thread                      SceneThread
 ──────────                         ─────────────                      ───────────
 PollEvents (SDL) → InputEvent      flush: commits → creates →         flush: handlers dos binds
 binds → invoke(handler) ─────────────────────────────────────────▶      (só registram)
 resize → commit na cópia ────────▶   destroys → eventos → finds       update: onFrameBegin/End
   do ViewportConfig                update: hooks do wireframe +   ◀── find (picking) e commits
 SDL_QUIT → sinal para a main         render da cena, do overlay        em lote (câmera, seleção,
                                      e da UI (1 upload por frame)      gizmo, HighlightSet)
 UIThread (TID_UI)                         ▲
 ─────────────────                         │
 OnPaint → frame do pool → cópia do UISurface → commitAsync
 OnQuery (cliques) → Carregar: create; Salvar: find das raízes
 bind bruto (vindo da ViewThread) → sendInputEvent
   (a thread própria do CEF só faz CefInitialize/CefShutdown; subprocessos: ui/cef.md §2)
```

**Comandos** (conjunto fechado): commit (o original aplica a cópia no `applyChanges`), create, destroy (marca; destrói no flush seguinte), evento (`invoke`: o handler roda na thread de destino) e find (devolve cópias profundas por `future`). O lote de commits de um update vai de uma vez por thread dona (`queueCommit`/`sendQueuedCommits`), para nenhum objeto "descolar" dos outros num frame.

**O flush** (ordem fechada): (1) troca as filas de cada produtor sob o mutex dele; (2) destrói o que o flush anterior marcou; (3) commits, depois creates; (4) destroys: marca a raiz e a subárvore; (5) eventos; (6) finds: as cópias saem com a afinidade de quem pediu, na subárvore inteira; (7) o que esta passada marcou vira a carência do próximo update.

**Esperas**: a `UIThread` e a `SceneThread` podem esperar o renderer (o `future` de um `find`), fora do flush. **O renderer nunca espera ninguém**, e nenhuma thread espera a si mesma.

**Restrição fundamental do Filament (thread affinity)**: toda operação no `filament::Engine` (create/destroy/render) deve acontecer **na mesma thread que criou o engine**. Por isso o engine é criado *dentro* da render thread, e todo trabalho de GPU fica no renderer: nas tarefas de setup dele, nos hooks dos systems dele e no `applyChanges` dos objetos dele (configs, `HighlightSet`, `UISurface`). **Não existe `postCommand`.** Uma cópia nunca toca o backend (R19): os setters de uma cópia só gravam o dado, e o `applyChanges` do original faz a chamada. Detalhes em [rendering/filament.md §2](rendering/filament.md).

**Pontes entre threads** (resumo; detalhes nos docs de cada módulo):

| Ponte | Mecanismo | Onde |
|---|---|---|
| View → Scene/UI: entrada | binds → `invoke` do handler na thread de destino | `ViewThread::processInput` |
| View → render: resize da janela | commit na cópia do `ViewportConfig` | `ViewThread::updateViewport` |
| Scene → render: picking | `find` com o predicado da fase larga; a fase fina roda nas cópias | `ObjectSelectorSystem` |
| Scene → render: câmera, seleção e gizmo | commits em lote | navegação, seleção, gizmo |
| Scene → render: destaque | commit na cópia do `HighlightSet` | `ObjectSelectorSystem` → `FilamentWireframeSystem` |
| UI → render: pixels | frame do pool na cópia do `UISurface` + `commitAsync`; um upload por frame | `CEF_Filament_UIRendererThreaded::OnPaint` → `UISurface` |
| UI → render: Carregar e Salvar | `create`; `find` das raízes (cópias profundas) | `EditorSceneConfigurer::configureUI` |
| qualquer → render: deleção | `destroy` → marca no flush; GPU + `erase` no flush seguinte | `Scene`, `FilamentSceneRenderer::finalizeDeletion` |

**Ordem de subida e descida (`core/src/main.cpp`; §3.3 do handoff)**:
1. `CefExecuteProcess` (PRIMEIRA instrução do main — subprocessos CEF retornam aqui).
2. Constrói a `ViewThread` (com o `SDLFilamentView`), a UI, o renderer e a `SceneThread`, sem lançar. Toda `EngineThread` nasce antes do primeiro launch (DV-02); o renderer recebe a `ViewThread` e a UI emprestadas.
3. `configurer->configure(view, scene, ui)`, com nenhuma thread ativa: `addSystem` e `addSetupTask` de cada thread.
4. `view.launch()` + `waitReady()`: a janela nasce na `ViewThread`, que publica o handle nativo e o tamanho REAL (o modo fullscreen-desktop ignora os literais pedidos).
5. `render.launch()` + `waitReady()`: engine, swapchain e cena. A tarefa de setup carrega `default_scene.le` e cria as configs, o `HighlightSet` e o `UISurface`; o laço de pré-início já faz flush.
6. `scene.launch()` + `waitReady()`: a tarefa de setup espera os finds das cópias (câmera, `ViewportConfig`, `HighlightSet`) e cria o gizmo.
7. `ui->resize(tamanho real)` + `ui->start()` (o launch da UI): `CefInitialize`, e a bombada roda na `TID_UI`. No `ui_ready`, a tarefa de setup pega a cópia do `UISurface` e monta os painéis.
8. `start()` em view, render e scene.
9. A `main` espera o pedido de saída da `ViewThread` (`waitForQuitRequest`: `SDL_QUIT` ou fechar a janela).
10. Descida, na ordem inversa: `ui->stop()` → `scene.stop()` → `render.stop()` (destrói a swapchain) → `view.stop()` (destrói a janela; `SDL_Quit`).

O `stop()` de uma thread para de aceitar comandos, faz o flush final, quebra as promises pendentes (quem espera recebe `std::future_error`) e roda o `cleanup()` na própria thread.

## 5. Dívidas técnicas e armadilhas conhecidas (IMPORTANTE para agentes)

1. **`Scene::get()` retorna EMPRÉSTIMO** (o dono é o mapa da Scene) e só vale **na thread do renderer** — nunca envolver em `unique_ptr`. De outra thread, use `find()` (cópias) e os comandos (`create`, `destroy`, commit). O double-ownership antigo da `main.cpp` (double-free no shutdown) foi corrigido.
2. **Deleção em duas passadas** (D23, D25; 2026-11): `destroy()` é comando. O flush marca a raiz e a subárvore (`isDeleted()`), os systems veem a marca durante um update inteiro (o wireframe limpa pelo `markedForDeletion()`), e o flush seguinte libera a GPU (`destroyAsset`) e faz o `erase` do mapa, que antes estava comentado. Os predicados de `find` testam `isDeleted()` primeiro (R5). A lógica do botão Deletar ainda é TODO (P20).
3. **`Scene::get` não bloqueia mais** (D35): devolve nulo se o id ainda não foi instanciado (o `create` instancia no flush seguinte da dona). Quem precisa esperar usa o `future` de um `find`, fora do flush e nunca no renderer.
4. **Paths absolutos hardcoded** (`D:/Workspace/LiteEngine/...`, `D:/lite_resources/...`, `C:/Users/pixqu/...`): material base (construtor da `FilamentInstanceFactory`), material da UI (`UISurface::createMaterial`), URL do HTML (`CEF_Filament_UIRendererThreaded::start`), IBL (`FilamentEditorSceneConfigurer::setupRenderThread` e o mapper dummy da `main`), material do wireframe e peças do gizmo (`FilamentEditorSceneConfigurer`), cena padrão (`EditorSceneConfigurer::SCENE_PATH`). Portabilidade exige um sistema de resource paths.
5. **Arquivos stub/quebrados** (não compilados, não incluir no build sem consertar):
   - `filament/data/assets/IO/FilamentSceneDTOMapper.cpp` — **novo (2026-08)**: `.cpp` com `#pragma once` contendo um template; tem `typname` (typo de `typename`), corpo de classe sem `;` final e usa `FilamentInstanceFactory` sem incluí-lo. Fora do `target_sources`.
   - `include/core/scene/SceneFactory.h` — **não está mais quebrado** (2026-09): hoje é `template<SceneConcept SceneType> class SceneFactory` com `build()` puro e sintaxe válida. Só falta `#pragma once`. Ninguém o implementa ainda; a `main` o inclui.
   - `include/core/ui/UIEvenetsManager.h` — stub vazio (typo no nome).
   - `include/CEF/ui/CEF_UIEditor.h` — referencia headers inexistentes (`editor/UI/UIEditor.h`, `core/ui/CEFUIRendererThreaded.h`).
   - `core/src/ui/elements/UIElements.cpp` (vazio), `core/src/ui/elements/UIElementHandler.cpp` (1 linha), `filament/ui/elements/CEF_UIElements.cpp` (2 linhas) — órfãos, fora do `target_sources`.
   - `CEF/ui/CEF_Filament_UIInstance.cpp` — existe mas está fora do build (a classe é header-only hoje).
   - `CEF/ui/resources/index.html|script.js|styles.css` — UI antiga pré-React, substituída pelo app `cef-ui/`.
6. **`TransformUtils`**: só `build()` tem especialização real; os `buildWithPosition/Rotation/Scale` **ignoram os argumentos**.
7. **Tratamento de erro frágil**: `FilamentAsset3dTransform::assertEntity` lança `const char*` (não `std::exception`); vários retornos de erro só logam em `std::cout/cerr`.
8. **`UIRenderer::registerElement`** usa `map::emplace` — re-draw de um elemento com id existente não atualiza o handler.
9. **Systems nas threads, sem lock** (D39; 2026-11): os systems saíram da `Scene` e ficam na `EngineThread` que os roda. O `addSystem`/`addSetupTask` só pode acontecer antes do primeiro launch: o configurer roda no passo 3 da subida (§4), com nenhuma thread ativa. A regressão de ordem antiga (systems registrados com a render thread já iterando sobre o vetor) sumiu.
10. **Teardown de sistemas** (2026-11): cada thread destrói os seus systems no próprio `cleanup()`, pelo `destroySystems()` (DV-07). Os do renderer (o wireframe, com recursos GPU) morrem na render thread, antes do `Engine`. Ver [rendering/filament.md §8](rendering/filament.md).
11. **A camada `editor/` ainda fura o invariante de camadas** num ponto: `include/editor/EditorSceneConfigurer.h` inclui e usa `FilamentAsset3dTransform` (o `TransformUtils` do botão Carregar), uma camada agnóstica citando classe concreta. Os `#include <SDL.h>` do `GizmoSystem` e do `EditorNavigationSystem` saíram em 2026-11: a entrada chega pelos eventos dos binds (`onLookToggle`, `onLook`, `onMovement`, `onPointerMove`, `onPointerButton`).
12. **Botões da UI** (2026-11): Carregar (import na `UIThread` → `scene->create`) e Salvar (`find` das raízes → cópias profundas → DTO → serialização, na `UIThread`) funcionam. Deletar continua TODO (P20).
    > **Armadilha registrada**: a ausência daquele `return` num método que devolve `SceneType*` fazia `configure()` seguir com o valor residual do registrador — `loadScene3dInstances` recebia um ponteiro lixo e o `create()` estourava ao trancar `m_instancesMutex` num endereço inválido. Vale para qualquer caminho sem `return` nesta camada: o sintoma aparece longe da causa.
13. **`Scene::getAll()` trava o mutex** desde 2026-11 (Fase 0) e só vale na dona. O Salvar não o usa mais: usa o `find` das raízes (D59).
14. **CMake**: blocos de `target_sources` comentados referenciam serviços antigos (`core/src/services/*`) já removidos da árvore.
15. **Callbacks armazenados não podem capturar por referência** (2026-09-20). O callback de seleção que o `configure()` registra no selector sobrevive ao escopo de quem o criou — ele é copiado para dentro da `std::function` do system, que pertence à thread. Capturar `[&]` um `unique_ptr` local, ainda por cima logo antes de um `std::move`, deixa a captura pendurada e estoura no primeiro disparo (o `unique_ptr` vira nulo no move). A forma correta é capturar por **valor** o que o callback precisa (R14): hoje ele captura o ponteiro do gizmo, pego antes do `std::move` para a `SceneThread`. Vale também para os handlers dos binds e para as tarefas de setup.
16. **Só a thread dona toca o original** (R1; 2026-11): fora dela, cópia (`find`, `copy()`) + commit. Em Debug, o `LITE_CHECK_ACCESS` nos acessores de estado verifica afinidade e deleção (D58). Ainda não há isenção (DV-55; redesenho pendente, de alta prioridade): um caminho legítimo que leia um objeto de outra afinidade ou marcado dispara o assert. Hoje são dois, que não rodam: o `commitSync`, que não tem chamador, e a deleção, porque o Deletar é TODO. Em Debug no MSVC, o assert para o programa.
17. **Descida** (DV-51): a `ViewThread` só faz `invoke` em thread que ainda aceita comandos, mas a consulta e o enqueue não são atômicos. O commit do resize vai ao renderer sem essa checagem. Uma corrida, ou um resize entre o `render.stop()` e o `view.stop()`, ainda dispara o assert da D54.
18. **A Release não linka** (anterior à refatoração): compila, mas o link falha com 252 LNK2038 (`RuntimeLibrary` e `_ITERATOR_DEBUG_LEVEL`) entre o `libcef_dll_wrapper.lib` (release) e o app (`/MTd`). Só o Debug é validado (DV-56).

## 6. Roadmap implícito (TODOs no código)

- ~~Main loop dentro de `Scene::update`~~ — **superado** (2026-11): o laço saiu da `main` para as `EngineThread`s (cada uma com flush + update), e a lógica do editor roda na `SceneThread`.
- Serviços dedicados de Materiais e Assets (TODOs em `FilamentAsset3dInstance`). **Andou em 2026-08-10**: existe o lado instância do material (`MaterialInstance` → `MPBRLitMaterialInstance` → `FilamentMPBRLitMaterialInstance`), mas quem possui as `MaterialInstance` continua sendo a raiz do asset, não um serviço.
- Views da cena 3D e da UI overlay poderiam compartilhar a mesma `filament::View` (TODO em `createFilamentResources`).
- Integração de JoltPhysics (física) e ozz-animation (animação) — libs já vendorizadas.
- **Janela: FEITO** (2026-08-31) — `lite::View` + `SDLFilamentView`; desde 2026-11, a janela vive na `ViewThread`. **Input: FEITO** (2026-11) — binds agnósticos (`InputAction`, `InputBinding`, `InputContext`) na `ViewThread`; o SDL só aparece no `SDLFilamentView` e no `SdlInputTranslator`. Pendente: o foco da UI e o consumo de eventos (P15).
- **Câmera FPS fora da main: FEITO** (2026-08-16) — `EditorNavigationSystem`, registrado como `SceneScopeSystem`; desde 2026-11, na `SceneThread`, sobre a cópia da câmera.
- **Montagem da cena fora da main: FEITO** (2026-11) — o `configure(view, scene, ui)` registra os systems e as tarefas de setup das quatro threads, e a `main` só lança, espera e desce. O Deletar continua TODO (P20).
- `SceneFactory` para **construir** cenas sem conhecer os tipos concretos — contrato já existe (`build()` puro), sem implementação. Complementar ao `SceneConfigurer`, que **ajusta** uma cena já construída.
- **Persistência: FEITO em escrita** (2026-08-13) — facade `SceneSerializer` + DTOs + mappers, com `FlatBuffersSceneSerializer`. Buracos conhecidos: UVs saem vazias, materiais do `SceneDTO` ficam vazios, `fromDto` (load) devolve `nullptr` em todos os mappers. Ver [core.md §8](core.md).
- **Decisão adiada (2026-07): índice de nós por id** — desde 2026-11, todo nó registrado recebe um id do contador da thread dona (a flag `deepIds` ficou sem efeito); a consulta de subobjeto por id existe como **paliativo** (`Scene::getNode(id)`, busca linear recursiva O(nós), retorna o tipo base, não bloqueia — adicionado em 2026-07-20 para o picking), mas o índice definitivo segue pendente. Bloqueadores identificados: dupla posse (filhos já são donos do pai; `m_3dInstances` é mapa de `unique_ptr`) e tipo (meshes não derivam de `AssetType`). Opções na mesa: índice separado não-dono vs alargar o mapa principal — e a escolha afeta `get`/`find`/`destroy` em conjunto (`destroy` de id de filho é o caso espinhoso). Motivação: picking/seleção. Nome da flag `deepIds` é provisório.

## 7. Documentos de decisão na raiz (*.txt)

Notas de planejamento escritas durante o desenvolvimento — úteis para entender o "porquê":
- `create_sceneRenderer.txt` — análise das opções A/B1/B2 para o facade `SceneRenderer` e o problema de thread affinity do Filament. **A opção B2 (render thread independente) foi a implementada.**
- `extraindo_concepts.txt` — plano (executado) de deduplicação dos concepts para `include/core/concepts/`.
- `refactor.txt` — plano (executado) de mover implementações de headers para `.cpp` (o que pode e o que não pode por ser template).
- `deletion_assets.txt` — plano de deleção cross-thread com Treiber stack lock-free (**não implementado assim**; a solução atual é marcação + flush pós-frame no factory).

## 8. Regras de design

Regras que o código **não consegue amarrar**, pelo menos por enquanto: valem por convenção. Por isso ficam documentadas aqui e no `CLAUDE.md`, e quem encontrar uma violação deve apontá-la.

### 8.1 A UI do editor não observa a cena (2026-09-23)

- **O setup fica de fora.** Enquanto a cena é montada (`configure`, `loadScene3dInstances`, `populateFromDto`...), ela recebe assets sem avisar a UI.
- **Carga inicial: uma única vez**, no hook `postInit` do `EditorUIController` ([core.md §4.18](core.md)). Ele roda no primeiro `Scene::update`, logo depois do `instantiate()`, então os assets enfileirados durante o configure já existem.
- **Com a cena "viva" em runtime** (depois do `postInit`), toda mudança na cena que deve aparecer na UI é feita **explicitamente, em dois passos, nesta ordem**:
  1. a mudança na cena;
  2. a mudança correspondente na UI, **através do `EditorUIController`**.
- Vale para **adições** (`create`), **remoções** (`destroy`) e **atualizações** (nome ou valor exibido). A UI guarda **cópias** (a tree guarda o `label` por valor e o React mantém o próprio estado), então mudar o objeto, a referência ou o ponteiro na cena não chega à UI: é preciso mandar a mensagem ao React.
- Hoje a UI afetada é só a treeview da cena; outros elementos seguem a mesma regra, sempre pelo controller.
- **Setup × runtime:** um handler **registrado** durante o setup (ex.: `registerEvent("click", ...)` dentro do `configureUI`) **executa** em runtime, então o corpo dele está sujeito à regra.
- **O que conta como violação:**
  - handler que chama `scene->create`/`destroy` sem passar pelo controller;
  - atualização de algo exibido sem passar pelo controller;
  - código que mexe na tree direto (`createNode`/`updateNode`/`removeNode` fora do controller);
  - qualquer mecanismo que sincronize a UI automaticamente a partir da cena (system varrendo `getAll()` por frame, callback de instanciação alimentando a UI etc.).
- **Estado em 2026-09-23:** a API do controller para as mudanças em runtime **ainda não existe** (será desenhada). Até lá, o botão "Carregar" do `EditorSceneConfigurer::configureUI` é uma violação conhecida: faz `scene->create` e a tree não fica sabendo.
