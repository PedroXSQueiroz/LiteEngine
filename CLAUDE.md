# LiteEngine

Game engine em **C++20** com foco em **modularidade extrema**: um `core/` agnóstico (interfaces + C++20 concepts, matemática em GLM) coordena renderização, UI, input e assets; cada tecnologia concreta vive em seu diretório de integração.

> **Documentação completa em `docs/`** — leia antes de mexer em Scene, threading, UI ou no fluxo de assets:
> - [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — visão geral, build, modelo de threads, dívidas técnicas, roadmap (índice de tudo)
> - [docs/core.md](docs/core.md) — camada agnóstica: **concepts detalhados**, hierarquias completas de classes e facades, `Scene`, UI abstrata, input
> - [docs/rendering/filament.md](docs/rendering/filament.md) — render Filament, com o mapa "interface do core → classe concreta"
> - [docs/ui/cef.md](docs/ui/cef.md) — UI CEF+React, protocolo C++↔JS, idem mapa de interfaces
> - [docs/assets/assimp.md](docs/assets/assimp.md) — importação Assimp

## Mapa rápido

- `include/` — todos os headers, espelhando os fontes. `include/core/**` **nunca** inclui Filament/CEF/SDL/Assimp (invariante do projeto).
- `core/src/` — camada agnóstica + `main.cpp` (lançador: cria as threads, configura, sobe, espera o fechamento da janela e desce).
- `filament/` — render (Google Filament, Vulkan→OpenGL). Classes `FilamentXxx`.
- `CEF/` — UI via Chromium offscreen; frontend React+Vite em `CEF/ui/resources/cef-ui/`. Classes `CEF_Xxx`.
- `assimp/` — importação de modelos 3D.
- `3rd_party/` — deps vendorizadas (filament, cef, SDL2, glm, nlohmann; Jolt e ozz ainda não integrados).
- `*.txt` na raiz — notas de decisão de design (ver ARCHITECTURE.md §7).
- `docs/architecture/threading/` — o handoff da refatoração das threads (`HANDOFF-FINAL-v2.md`), os ajustes locais (`MEMORIA-fluxo-local.md`, que prevalece sobre o handoff), o adendo e o `DESVIOS.md` (o que mudou em relação ao handoff, com as respostas do Pedro).

## Peças centrais

- `lite::EngineThread` (`include/core/threading/EngineThread.h`) — thread de longa duração. Só ela toca os originais que possui (`EngineThreadBounded`); de fora circulam **cópias** (`find`) e **comandos** (commit, create, destroy, evento por `invoke`, find), aplicados num único ponto seguro, o `flush()`, antes de cada `update()`. Quatro threads: `ViewThread` (janela SDL e binds de input), o renderer (`FilamentSceneRenderer`: `filament::Engine`, a Scene e os objetos dela), `SceneThread` (lógica do editor sobre cópias: navegação, seleção e gizmo) e `UIThread` (CEF, bombeada na `TID_UI`). A `main` só lança, espera e desce. Desenho completo em `docs/architecture/threading/`.
- `lite::Scene<Asset, Transform, Factory, UIRenderer>` (`include/core/scene/Scene.h`) — dona das instâncias, na thread do renderer. `create()` (devolve o id na hora; instancia no flush), `find()` (devolve um `future` com cópias profundas) e `destroy()` (marca no flush e destrói no flush seguinte) são comandos e podem ser chamados de outras threads. `get()`, `getNode()` e `getAll()` só valem na dona e não bloqueiam. Todo nó registrado tem `getId()` (a raiz recebe o id do `create()`); `getNode(id)` segue como **paliativo** (busca linear) — o índice definitivo é decisão adiada (ver roadmap em ARCHITECTURE.md §6). Os systems não ficam na Scene.
- `lite::SceneRenderer<SceneType>` (`include/core/scene/SceneRenderer.h`) — facade abstrato; é a `ManagedEngineThread` do render (`setup`/`update`/`cleanup`/`finalizeDeletion` virtuais, todos na render thread). O setup lê da `ViewThread` o handle nativo e o tamanho da janela. `FilamentSceneRenderer` é a implementação. O `filament::Engine` só pode ser usado na render thread, e **não existe `postCommand`**: o que mexe em GPU vive em objetos do renderer (configs, `HighlightSet`, `UISurface`), alterados por cópia + commit.
- `CEF_Filament_UIRendererThreaded` — a `UIThread` da CEF: tudo roda na `TID_UI`, bombeada por `CefPostDelayedTask`; a thread própria só faz `CefInitialize`/`CefShutdown`. Pixels: `OnPaint` → frame do pool → cópia do `UISurface` → `commitAsync`; o renderer sobe uma textura por frame e desenha a UI por cima da cena. C++→JS: `window.liteUI.addElement/updateElement`; JS→C++: `cefQuery` com JSON `{id, type, value}`.
- Systems (`SceneScopeSystem`, 6 hooks) ficam nas threads (`addSystem`): o wireframe no renderer; navegação, seleção e gizmo na `SceneThread`, que só chama `onFrameBegin`/`onFrameEnd`. Quem monta é o `SceneConfigurer::configure(view, scene, ui)`: registra os systems e as tarefas de setup de cada thread, antes de qualquer thread subir.
- Concepts em `include/core/concepts/` (umbrella `EngineConcepts.h`) definem os contratos entre core e implementações.

## Build

- CMake ≥ 3.15, MSVC, runtime estático `/MTd`; alvo único `app`.
- `cmake -B build && cmake --build build --config Debug`.
- **Novo `.cpp` deve ser adicionado manualmente em `target_sources(app ...)`** no CMakeLists.txt (não há glob).
- Frontend da UI: `cd CEF/ui/resources/cef-ui && npm run build` (C++ carrega `dist/index.html` via `file://`).
- Filament/SDL/CEF são consumidos pré-compilados de `3rd_party/`.

## Cuidados ao editar (resumo — detalhes em ARCHITECTURE.md §5)

1. `Scene::get()` (e `getNode`/`getAll`) devolve ponteiro **emprestado** (dono é a Scene) e **não bloqueia**: devolve nulo se o id ainda não foi instanciado. Só vale na thread do renderer — nunca envolver em `unique_ptr`. De outra thread, use `find()` (cópias) e comandos (`create`, `destroy`, commit).
2. Systems (`SceneScopeSystem`, único mecanismo de extensão do frame) vivem nas threads: são registrados com `addSystem` **antes do primeiro launch** (no configurer; o vetor não tem lock). Os hooks rodam na thread dona do system e só tocam originais dela; o resto é cópia + commit, em lote (`queueCommit`/`sendQueuedCommits`). Em Debug, os acessores de estado dos `EngineThreadBounded` verificam afinidade e deleção (`LITE_CHECK_ACCESS`) e disparam assert fora da thread certa.
3. Não há `postCommand`: recursos GPU (materiais, wireframe, buffers, configs, `UISurface`) só são criados/destruídos na render thread — nas tarefas de setup do renderer, nos hooks dele ou no `applyChanges` dos objetos dele. Uma cópia nunca toca o backend.
4. `CefExecuteProcess` deve permanecer a **primeira** instrução do `main()` (subprocessos CEF).
5. Há paths absolutos `D:/Workspace/LiteEngine/...` hardcoded (materiais, IBL, HTML) — não espalhar mais; existe intenção de criar sistema de resource paths.
6. Stubs quebrados que não devem entrar no build sem conserto: `SceneFactory.h`, `UIEvenetsManager.h`, `CEF_UIEditor.h` (e cpps órfãos listados na doc).

## Estado atual

Branch `concurrence`: refatoração das threads (handoff v2 em `docs/architecture/threading/`), com as Fases 0–8 escritas; falta a validação em runtime (Fase 9, pelo Pedro). A `main.cpp` virou lançadora. Na subida, o renderer carrega `D:/lite_resources/default_scene.le`, cria IBL, luz, viewport, `HighlightSet` e `UISurface`; a UI de teste (campo de path + Carregar/Deletar/Salvar) é montada no `ui_ready`. Navegação (botão direito + WASD/Espaço/Ctrl), seleção por clique (picking em duas fases: fase larga no `find` do renderer, fase fina nas cópias) e gizmo rodam na `SceneThread`, alimentados pelos binds da `ViewThread`; o wireframe de seleção reage ao `HighlightSet`. O Deletar continua sem efeito (TODO). Objetivo declarado: mover tudo para facades/interfaces (serviços de materiais/assets, física Jolt, animação ozz).

A validação de runtime de 2026-07-20 (cena + UI + wireframe + seleção, sem PanicLog) é **anterior** à refatoração das threads. Backlog de refinos pendentes (hit mais próximo, backface culling, índice id→nó etc.) está na memória do projeto (`perf-architecture-backlog`).
