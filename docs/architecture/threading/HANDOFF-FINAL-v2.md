# LiteEngine — HANDOFF FINAL v2: refatoração das threads

> **Data:** 2026-11-16 · **Repositório:** `PedroXSQueiroz/LiteEngine`. Referência do desenho: branch `abstract_scene`, commit `f2176d2`. Trabalho: a branch criada na Fase 0 (a v1 mandava `refactor/engine-threads`).
> **Origem:** várias semanas de discussão entre o Pedro (dono do projeto) e um agente Claude na nuvem, mais a revisão do Pedro sobre a v1.
> **Este documento substitui o `HANDOFF-FINAL.md` (v1, 2026-11-15). Descarte a v1.** Ela tinha uma seção de "decisões" que o agente da nuvem tomou **sem o consentimento do Pedro** (D56–D64, apresentadas como "defaults que o Pedro deixou seguir") e alguns detalhes mecânicos inventados (nomes de ações, intervalos, um andaime de transição, uma classe `EngineSystem`, uma struct `MeshCpuData`). O Pedro reabriu esses pontos e decidiu cada um deles (rodadas R27–R29). O **Apêndice A** lista tudo o que mudou em relação à v1.
> **É autossuficiente.** Substitui, para fins de implementação, todos os documentos anteriores (`HANDOFF-IMPLEMENTACAO.md`, `ARQUITETURA-CONSOLIDADA.md`, `DESENHO-ATUAL.md`, `HANDOFF-FINAL.md` v1), que ficam só como histórico. **Em qualquer conflito, vale este documento.**
> **A Fase 0 já foi implementada (por um agente local) e aprovada pelo Pedro** (D72). O trabalho recomeça na Fase 1.

---

# PARTE 0 — LEIA ANTES DE QUALQUER COISA

## 0.1 As regras do Pedro (permanentes; valem para você)

Estas regras vêm do Pedro, com as palavras dele. Elas valem para o agente da nuvem e **também para você**, o agente local que implementa.

1. **"NUNCA TOME A DECISÃO POR MIM A NÃO SER QUE EU TENHA EXPLICITAMENTE LIBERADO ANTES."**
   - Decisão é só o que está na **Parte 2**, com origem no Pedro. Nada mais é decisão.
   - Uma proposta, uma sugestão ou um "default razoável" **não** é decisão.
2. **"Não adicione perguntas se não forem realmente necessárias."** E isso **não** é liberdade para decidir: se uma questão não é necessária, "só finja que não existe e não faça nada, haja como se a pergunta não estivesse no seu contexto".
3. **Não pergunte nada sobre o desenho e não tente mudar o plano.** Nas palavras do Pedro: "todas as decisões já foram tomadas, muito bem pensadas e têm boas razões para serem como são". Um agente anterior "cismou de tentar mudar o plano", e o Pedro não quer isso de novo.
4. **Uma questão não respondida só volta para o Pedro se for impeditiva.** Caso contrário, fica registrada como **indefinida**. A §0.4 diz como fazer as duas coisas sem perguntar e sem decidir.

## 0.2 O que você NÃO faz

- **Não troque mecanismos decididos** por outros que você ache melhores. Por exemplo:
  - não troque o mutex por produtor por uma fila lock-free;
  - não troque o handle por `weak_ptr`;
  - não troque as cópias por proxies;
  - não reintroduza o orquestrador;
  - não adicione máscara de bits;
  - não compartilhe a geometria por ponteiro (a D56 manda **copiar** os arrays).
- **Não implemente itens adiados** (Parte 6), mesmo que pareçam fáceis. Em especial:
  - a lógica do botão **Deletar** (P20);
  - o `Asset3dDataManager` (P22);
  - o `TransformManager` próprio (P17);
  - o registro de cópias por thread (P19).
- **Não crie classes, structs ou camadas que este documento não pede.** A v1 inventou duas, `EngineSystem` e `MeshCpuData`, e as duas foram rejeitadas.
- **Não renomeie** classes, métodos ou conceitos existentes ou definidos aqui (`applyChanges`, `invoke`, `findObject`, `TransientTransform`, `UISurface`, `HighlightSet`...). Os systems existentes **mantêm o nome**: `EditorNavigationSystem`, `ObjectSelectorSystem`/`FilamentObjectSelectorSystem`, `GizmoSystem`/`FilamentGizmoSystem`, `WireframeSystem`/`FilamentWireframeSystem`.
- **Não suba o padrão C++** (C++20 é obrigatório) e não adicione bibliotecas novas.
- **Não faça refatorações fora do escopo** de cada fase.
- **Não crie andaimes de transição** para manter o app funcionando entre as fases (D64).
- **Não mexa no registro de elementos da UI** (`UIRenderer::registerElement(id, UIElementHandler)` com `void*`, o item O4). Mudar isso não foi aprovado.
- **Não "corrija" decisões** porque um texto do repositório diz outra coisa. O `CLAUDE.md` e o `docs/` descrevem o estado **antigo**; você vai atualizá-los na Fase 8.
- **Não use a v1, o `DESENHO-ATUAL.md` nem documentos anteriores como fonte de decisão.** Eles contêm propostas que o Pedro não aprovou.
- **Não introduza esperas dentro do `flush`** (dentro de handlers de evento, predicados de `find`, `applyChanges`). Isso **não** é uma regra decidida: o tema "esperas dentro do flush" (3.9) está **em aberto**, e o Pedro disse que vai pensar depois. Como nada no plano precisa disso, o tema fica intocado; introduzir uma espera ali seria decidir por ele.

## 0.3 O que você pode fazer sem perguntar (liberdade mecânica, e só ela)

**"Mecânico"** é o que **não** muda nenhuma destas coisas:
- o comportamento;
- uma API definida aqui;
- a posse ou o tempo de vida de algo;
- a thread em que algo roda;
- a ordem do flush ou a ordem dos hooks;
- uma regra da Parte 3.

A lista é **fechada**:
1. Ler o código livremente (leitura não precisa de autorização).
2. Escolher nomes de variáveis locais, de membros privados e de helpers privados.
3. Organizar internamente `.h`/`.cpp`: includes, forward declarations, separar a implementação num `.cpp`. Lembre do `target_sources` (§0.7).
4. Ajustar números de linha e trechos citados aqui que tenham mudado (o código evolui; a intenção da citação continua valendo).
5. Os **nomes que este documento declara explicitamente como mecânicos** (lista na §2.8). Siga o padrão de nomes do código ao redor (`FilamentXxx` no backend, sem prefixo no core).
6. **Constantes numéricas de ajuste que este documento não fixa** (lista na §2.8). Ponha cada uma numa constante nomeada, com o comentário `// [AJUSTE NAO DECIDIDO PELO PEDRO]`, e cite-as no relatório da fase. O valor é provisório e fica visível para o Pedro.
7. Gravar as memórias da **Parte 7**. É uma ordem, não uma sugestão.

Tudo o que não está nesta lista **não** é mecânico: siga a §0.4.

## 0.4 Quando a realidade não bate com o documento (no lugar de perguntar e no lugar de decidir)

Classifique a situação num destes três casos.

**(a) Divergência de código.** O código não está exatamente como descrito (um método mudou de nome, um trecho mudou de lugar), mas **a intenção do documento é inequívoca** e o ajuste é mecânico (§0.3).
- Faça o ajuste.
- Registre em `docs/architecture/threading/DESVIOS.md` (crie se não existir): o que o documento dizia, o que o código tinha e o que você fez.

**(b) Lacuna não impeditiva.** O documento não decide algo, e a fase pode ser concluída e compilada sem decidir isso.
- **Não decida e não pergunte.**
- Não implemente esse ponto. Deixe no lugar um comentário `// INDEFINIDO: <descrição curta> (ver DESVIOS.md)`.
- Registre como **INDEFINIDO** no `DESVIOS.md` e cite no relatório da fase.

**(c) Impedimento.** Sem uma decisão, um item não pode ser escrito ou não compila; ou ele é fisicamente impossível dentro das regras (por exemplo, uma limitação da Filament ou do CEF).
- **Pare esse item** (e o que depende dele) e **continue o resto da fase**.
- Registre como **IMPEDIMENTO** no `DESVIOS.md`: a análise feita e as opções que você enxerga, **sem escolher nenhuma**.
- Informe no relatório da fase. O Pedro decide.

**Nunca escolha uma opção de desenho por conta própria**, nem "pela opção mais segura" nem "pela menor mudança". A v1 tinha uma lista de prioridades para você escolher sozinho. Ela foi **removida**, porque contraria a regra 1.

## 0.5 Fluxo de trabalho (D64)

- As fases estão na **Parte 5**. Siga a ordem.
- **O app NÃO precisa funcionar entre as fases.** Se ele quebrar no meio do caminho, tudo bem: o Pedro decide depois o que fazer. **Não crie andaimes** para mantê-lo funcionando.
- **Ao fim de cada fase:**
  1. compile: o alvo `app` em Debug (`cmake --build build --config Debug`) compila sem erros;
  2. faça o commit;
  3. entregue um relatório com:
     - o que foi feito, arquivo por arquivo;
     - as entradas novas do `DESVIOS.md` (divergências, INDEFINIDOS, IMPEDIMENTOS);
     - as constantes de ajuste criadas.
- **O Pedro revisa o código** entre as fases: "se nada absurdo foi escrito e se a sintaxe continua correta". Avance para a fase seguinte depois do ok dele.
- **O funcionamento em runtime só é avaliado no fim** (Fase 9). Não peça validação em runtime nas fases intermediárias.

## 0.6 Idioma e convenções

- **Português** nas mensagens, nos comentários novos e nos commits (o código existente comenta em português).
- **Comentários:** siga a densidade e o estilo do código ao redor. Marque com `// [DECISAO Dxx]` os pontos que implementam uma decisão deste documento, para facilitar a revisão (na Fase 0, o agente local usou `[O1/R14]`; o espírito é o mesmo).
- **Commits:** um por fase (ou mais, se a fase for grande), com a mensagem `refactor(threads): fase N — <resumo>`, como na Fase 0.

## 0.7 Limitações do ambiente

- **Windows + MSVC** (runtime estático `/MTd`), CMake ≥ 3.15, alvo único `app`. Filament, SDL2 e CEF vêm **pré-compilados** de `3rd_party/`.
- **Não há suíte de testes automatizados.** Entre as fases, a validação é só compilar; o runtime é avaliado pelo Pedro no fim.
- **Todo `.cpp` novo precisa ser adicionado à mão** em `target_sources(app PRIVATE ...)` no `CMakeLists.txt` (por volta da linha 211; não há glob).
- **Invariante do projeto:** `include/core/**` **nunca** inclui Filament, CEF, SDL ou Assimp. As classes base de threading vão em `include/core/threading/`.
- `CefExecuteProcess` continua sendo a **primeira** instrução do `main()`.
- Há caminhos absolutos `D:/Workspace/LiteEngine/...` e `D:/lite_resources/default_scene.le` no código. Não espalhe mais; mantenha os existentes.
- **Fora do build** (não incluir): `SceneFactory.h`, `UIEvenetsManager.h`, `CEF_UIEditor.h`.
- **Macros de Debug (D58):** use `NDEBUG`, que o CMake já define na configuração Release. **Não mude o CMake** por causa disso.

---

# PARTE 1 — CONTEXTO

## 1.1 O projeto

Engine em **C++20** com foco em modularidade: um `core/` agnóstico (interfaces, concepts e GLM) e integrações por tecnologia:
- `filament/`: render;
- `CEF/`: UI Chromium offscreen, com React em `CEF/ui/resources/cef-ui`;
- `assimp/`: importação;
- `flatbuffers/`: serialização.

Hoje o `core/src/main.cpp` é um **sandbox de editor**:
- carrega `D:/lite_resources/default_scene.le` na subida;
- IBL e luz direcional;
- UI de teste: texto, campo "Modelo" e os botões:
  - **Carregar** importa o caminho digitado;
  - **Deletar** é um TODO vazio, não faz nada;
  - **Salvar** serializa a cena;
- câmera FPS: **segurando o botão direito** do mouse, o delta do mouse olha e **W/A/S/D** movem; **Espaço** sobe e **Ctrl esquerdo** desce;
- **picking** com clique esquerdo; seleção múltipla com **Shift esquerdo**;
- **wireframe** no mesh selecionado;
- **gizmo** de mover, girar e escalar: arrasta-se com o botão esquerdo nas peças, e a escala acompanha a distância da câmera.

## 1.2 O problema que motivou tudo

Uma varredura de concorrência encontrou **19 pontos potenciais (12 ativos)**. **Nove têm a mesma raiz:** um evento (input na main, clique no CEF) é tratado **fora do dono do mundo** (a render thread) e mexe direto em estado compartilhado.

- **A main**, no laço `core/src/main.cpp:423-~556`:
  - lê a câmera do renderer;
  - chama `navigation->digestInputEvent`, que corre contra o `onFrameBegin` da render (a corrida está documentada em `docs/core.md`), e `gizmoSystem->digestInput`;
  - faz o picking inteiro (`objectSelector->intersect`, que trava o `m_instancesMutex`);
  - chama `getScene()->getNode(id)` (ponteiro cru) e `clearSelected`/`addSelected`, que via callback reescrevem o `m_operatingAssets` do gizmo;
  - chama `getGizmoTransform()->setPosition(...)`, que **toca o `TransformManager` da Filament fora da render thread**;
  - só o wireframe passa por `postCommand`.
- **O CEF** chama `scene->create` e `sceneMapper->toDto(scene)` (Salvar) **a partir da thread de UI do CEF**.
- **Sem mutex, uma corrida não trava:** ela corrompe em silêncio (leituras rasgadas, campos incoerentes, iteradores inválidos).
- **A Filament exige afinidade de thread:** o `filament::Engine` só aceita chamadas da thread que o criou.

Uma **varredura de posse** encontrou:
- **O1 (crítico):** em `EditorSceneConfigurer::configureUI`, os callbacks de Carregar e Deletar capturavam `[&]` (referências a `scene` e `uiInput`, que vivem na pilha de uma função que já retornou). O Salvar captura por valor e está certo. **Corrigido na Fase 0.**
- **O2:** `Scene::destroy` tem o `erase` **comentado**. A GPU é liberada, mas o objeto C++ fica como "zumbi" no mapa, o que esconde usos depois de liberar no selector, no gizmo e no wireframe. Esta refatoração reativa o `erase`.
- **O3:** `Node::addChild(Node*)` adota um ponteiro cru. Adiado.
- **O4:** os `UIElement` são criados com `new`, ninguém é dono deles, e o registro usa `void*`.
  - Nesta refatoração, **os painéis passam a ser donos dos filhos** (`unique_ptr`), o que foi aprovado.
  - O **registro `void*` não muda** (não foi aprovado).
- **O5:** vários `new` sem dono no `main.cpp`. Adiado.
- **O6:** os ponteiros para objetos da Filament estão ok.

## 1.3 Mapa do código atual (o que vai mudar)

| Arquivo | Hoje | O que acontece |
|---|---|---|
| `include/core/scene/SceneRenderer.h` | Template Method com a render thread: `launchRenderThread`, `setup`/`renderFrame`/`cleanup`; `waitStart` processa o `postCommand` antes do `start` (com sleep de 1 ms); `renderLoop` = `processCommands` → `renderFrame` → sleep de 1 ms; `setCameraState`/`takePendingCamera` com mutex. | O ciclo de vida é generalizado em `ManagedEngineThread` (D1). O renderer passa a **herdar** de `ManagedEngineThread` (D61). |
| `filament/scene/FilamentSceneRenderer.cpp` | `setup` (Engine Vulkan→OpenGL, swapchain com a janela do `SDLFilamentView`, `FilamentScene`, UI, câmera, view); `renderFrame` = câmera pendente + `m_scene->update(dt)`; `cleanup`; `setIBL`/`addDirectionalLight`/`resize` via `postCommand`. | Vira a `SceneRendererThread`. `setIBL`/`addDirectionalLight`/`resize` dão lugar às configs (D38). |
| `include/core/scene/Scene.h` | Dona das raízes (`map<int, unique_ptr>`). `create` enfileira sob mutex (`m_lastId`); `get` bloqueia (condition variable); `getNode` linear; `find`; `getAll` (com trava desde a Fase 0); `destroy` só marca (`erase` comentado). `update` = `instantiate` + hooks + render (l.163-201). `addSystem`/`removeSystem`/`getSystemOfType` (l.205+). | Criação, deleção e busca viram comandos; os ids vêm da thread; `get` não bloqueia; os systems saem da Scene e vão para as threads (D39, D63). |
| `include/filament/scene/FilamentScene.h` | `prepareRender`=`beginFrame`; `renderScene`=`render(view)`; `renderUI`; `finishRender`=`endFrame` + **`flushDeletedFilament3dAssets()`** (só roda se o `beginFrame` deu certo). | O flush de deleção sai daqui (vai para o `finalizeDeletion`, D69). |
| `include/filament/scene/FilamentOverlayScene.h` | Scene do gizmo; tem o próprio `m_lastId` e o próprio flush de deleção (l.56). | Perde o contador (D51) e o flush (D69); continua no renderer. |
| `filament/assets/instanceFactory/FilamentInstanceFactory.cpp` | `instantiateAsset`; `processNode` (`new` + `addChild`); `destroyAsset` (marca + push; idempotente desde a Fase 0); `destroyFilament3dAsset` (percorre a árvore e destrói buffers e entidades). | Chamado pelo `finalizeDeletion`. |
| `include/core/data/assets/Node.h` | `parent` cru; `children` em `unique_ptr`. | Inalterado (O3 adiado). |
| `include/core/data/assets/Asset3dInstance.h` | id, nome, `unique_ptr<Transform>`, `m_visible`. | Herda de `EngineThreadBounded` (D62) e ganha a referência da Scene dona (D52). |
| `include/filament/data/assets/FilamentAsset3dInstance.h` | entidade, materiais, texturas, **`m_isDeleted`/`markAsDeleted`**. | O flag de deleção sobe para o core (D23). Ganha `copy`/`applyChanges`. |
| `include/filament/data/assets/FilamentAsset3dTransform.h` | **Fachada pura** do `TransformManager` (`TransformManager& m_transformManager` + `optional<Entity>`), sem estado. | Ganha a subclasse `TransientTransform`, usada nas cópias (D50). |
| `include/filament/data/assets/FilamentMeshAsset3dInstance.h` / `filament/assets/instanceFactory/FilamentMeshAsset3dInstance.cpp` | Buffers e material da Filament; arrays de CPU `cpuPositions`, `cpuNormals`, `cpuIndices`; `boundsMin`/`boundsMax`/`m_boundsSet`; **`setVisible` chama `RenderableManager::setLayerMask` (`.cpp:65-75`)**. | A cópia **copia os mesmos arrays** do original, com um TODO (D56). A visibilidade da cópia é transitória (D50). |
| `include/filament/data/assets/FilamentCameraAsset3dInstance.h` | Câmera fora da Scene (id −1); `lookAt`/`setProjection` chamam a `filament::Camera`. | Vira `EngineThreadBounded` com commit (D34); o estado é transitório na cópia (D50). |
| `include/core/SceneScopeSystem.h` | 6 hooks: `onFrameBegin`, `onRenderPrepared`, `preRenderScene`, `postRenderScene`, `onSceneRendered`, `onFrameEnd`. | **Inalterado.** Continua sendo o tipo dos systems, agora guardados pela `EngineThread` (D39, D63). |
| `include/editor/systems/EditorNavigationSystem.h` | `digestInputEvent(SDL_Event)` (chamado pela main) mexe em flags; o `onFrameBegin` (render) integra o movimento com um timer SDL `static` próprio e chama o callback `onUpdateNavigationCallback`. | Vai para a `SceneThread` (D46); recebe eventos de input (D42); altera a cópia da câmera e comita. |
| `include/editor/ObjectSelectorSystem.h` + `include/filament/editor/FilamentObjectSelectorSystem.h` (subclasse vazia) | `intersect(origin, ray, coneHalfAngle)` (l.79-130: fase larga no predicado do `find` + fase fina); `intersect(origin, ray, roots)` (fase fina, o mesh mais próximo); `m_selectedObjects`; `m_onSelectedObjectsChange`. Chamado pela main. | Vai para a `SceneThread` (D60 b). O picking é partido em dois, reaproveitando a lógica que já existe. A seleção guarda cópias. |
| `include/editor/GizmoSystem.h` (902 linhas) + `include/filament/editor/FilamentGizmoSystem.h`/`.cpp` | Lógica (`digestInput(SDL_Event, pixel)` l.238, `intersectGizmo`, ações, arrasto, `applyGizmoTransforms`, escala pela distância da câmera) + render próprio (`FilamentOverlayScene`, view, render pass extra em `postRenderScene`). A raiz e as peças são criadas **de forma preguiçosa no primeiro frame** (`onFrameBegin` → `initializeOverlay`/`createRoot`/`createPart`/`attachPartToRoot`). | **Dividido** (D46 + D63): a lógica vai para a `SceneThread`; o render do overlay e a criação das peças ficam no renderer (D66). |
| `include/editor/WireframeSystem.h` + `filament/editor/FilamentWireframeSystem.cpp` | Entidades próprias; ponteiros para os meshes de origem; sincroniza transforms no `preRenderScene`; limpa no `onFrameEnd` via `find(isDeleted)` + `forEachMesh`; auto-track comentado. | Fica no renderer; limpa pela lista de marcados; recebe a seleção pelo `HighlightSet` (D46). |
| `include/editor/EditorSceneConfigurer.h` + `include/filament/editor/FilamentEditorSceneConfigurer.h` | `configure`: cria os systems e liga o callback seleção → gizmo (l.58-71); `configureUI` (corrigido na Fase 0); `loadScene3dInstances`; IBL e luz. | Passa a usar `addSystem` + `addSetupTask` nas threads (D39, D49). |
| `CEF/ui/CEF_Filament_UIRendererThreaded.cpp`/`.h` | `start()` cria a `m_cefThread`: `CefInitialize` com **`multi_threaded_message_loop = true`** (l.132), de modo que o CEF cria a **própria** thread de UI (`TID_UI`); a `m_cefThread` dorme num laço de 100 ms (l.163-166). Depois o `start()` **espera** `m_cefReady && m_uiAppReady` (o `ui_ready` vem do JavaScript). `OnPaint` (na `TID_UI`) faz BGRA→RGBA + double buffer (l.329-354); `update()` (render) copia para o `m_uploadBuffer` + `setImage` (l.357-378); `render()`; `sendInputEvent(InputEvent)` (l.595+, chamado pela main); `processModifiers`. | **Dividido:** `UIThread` (CEF) + `UISurface` (renderer) (D44, D45, D55). |
| `include/core/ui/UIRenderer.h`, `UIInstance.h`, `elements/*`, `include/CEF/ui/elements/CEF_UIElements.h` | `nextElementId`, `registerElement(id, UIElementHandler{void*})`; os elementos registram o `changeValue` no construtor. | Os `UIElement` passam a ser `EngineThreadBounded`, com dono = `UIThread`. Os painéis passam a ser donos dos filhos. O registro `void*` **não muda**. |
| `core/src/main.cpp` | `CefExecuteProcess`; `SDLFilamentView` (janela `FULLSCREEN_DESKTOP`, `getDimensions`); renderer; serializer e mappers (`DummySceneDTOMapper`, `DummyMeshAsset3dDTOMapper`); `uiInstance`; configurer; laço (l.423-~556), que **não trata `SDL_QUIT`**; `sdlKeyToInputKey`. | Vira só a **lançadora** (D54). |
| `include/filament/view/SDL/SDLFilamentView.h` | `Init` (`SDL_Init` + `SDL_CreateWindow`), `getNativeWindow`, `getDimensions`. | Usado dentro da `ViewThread` (D47). |
| `include/core/input/InputEnums.h` | `INPUT_KEYS` (letras e dígitos ASCII; especiais a partir de 256: `KEY_ESCAPE`, `KEY_LSHIFT`, `KEY_LCTRL`...; `MOUSE_LEFT=400`, `MOUSE_RIGHT`, `MOUSE_MIDDLE`; gamepad a partir de 500; `KEY_UNKNOWN=0`), `INPUT_KEY_STATES` (NONE, DOWN, PRESSED, UP), `INPUT_ANALOGS` (MOUSE, MOUSE_WHEEL, GAMEPAD_LSTICK, GAMEPAD_RSTICK). Existe também `include/core/input/InputEvent.h`. | Base dos binds (D48). |
| `include/core/data/assets/IO/SceneDTOMapper.h` | `toDto(scene)` (usa `getAll`), `buildInstace3dDtos(const std::vector<AssetType*>&)`, `populateFromDto(scene, dto)` (usa `create`). | O Salvar passa a usar `buildInstace3dDtos(cópias)` (D59). |
| `include/core/data/DTOs/MeshAsset3dInstanceDTO.h` + `DummyMeshAsset3dDTOMapper::nodeToDto` (`main.cpp`) | O DTO tem posições, normais, uvs, índices, bounds e `materialName`. O mapper lê `getId`, `name`, `getLocalMatrix`, `isVisible`, `materialName`, `getVertex`, `getNormals`, `getUVS` (vazio: não há UV na CPU), `getIndex` e os bounds. | O Salvar monta o DTO a partir de **cópias**, então tudo o que o mapper lê precisa estar na cópia (D56, D59). |

## 1.4 Estado atual: Fase 0 concluída (D72)

A Fase 0 foi implementada por um agente local (commit `refactor(threads): fase 0 — correções independentes`), e o Pedro **viu o código e concorda**:
1. **O1:** em `EditorSceneConfigurer::configureUI`, os callbacks de Carregar e Deletar capturam por valor (`[this, scene, uiInput]`), com comentários `[O1/R14]`.
2. **`Scene::getAll()`** trava o `m_instancesMutex`.
3. **`FilamentInstanceFactory::destroyAsset`** é idempotente (se o objeto já está marcado, não empurra de novo).

Daqui em diante, o trabalho começa na **Fase 1** (Parte 5). Antes dela, grave as memórias da Parte 7.

---

# PARTE 2 — COMO CHEGAMOS AQUI E POR QUÊ (registro das decisões)

> Para cada decisão: **o que é**, **por quê**, **alternativas rejeitadas** e **consequências**. Todas foram tomadas ou aprovadas pelo Pedro. Os ids D1–D72 são os usados nas discussões; os itens adiados são P0–P22 (Parte 6).
> **Leia o "por quê" antes de implementar.** Ele existe para você entender a intenção, **não** para você reinterpretar a decisão. Se a letra e a intenção parecerem divergir no código real, é o caso (a), (b) ou (c) da §0.4, nunca uma escolha sua.

## 2.1 A jornada, em resumo

1. **Diagnóstico:** as corridas vinham de eventos tratados fora do dono do mundo. A primeira ideia foram 3 contextos (Mundo, Plataforma, UI) com uma caixa de entrada.
2. **Ferramentas da linguagem, descartadas como solução:**
   - `shared_ptr`, `weak_ptr` e `atomic<shared_ptr>` protegem o **tempo de vida**, não o objeto: as corridas nos campos continuam, e o objeto morreria na thread errada (fatal com a Filament).
   - `boost::synchronized_value` serializa cada acesso com mutex, mas não protege sequências e espalha travas pelo código.
   - Nenhuma ferramenta lança erro em acesso de outra thread. Isso é **verificação de afinidade**, que precisa ser escrita à mão.
   - O operador `.` não pode ser sobrecarregado; só o `->` (execute-around).
3. **v1 do Pedro (`Confined`):** objetos com dono; modos NO_SYNCED, COPY_SYNCED e SOFT_SYNCED; cópias registradas e sincronizadas por um orquestrador. As críticas que levaram à v2:
   - fazer a cópia **lia o original de forma concorrente**;
   - o populate do objeto inteiro **perdia atualizações**;
   - operações estruturais (criar, deletar, mudar o pai) não cabiam;
   - objetos com GPU não podem ser copiados como estão.
4. **v2, "CQRS simplificado":** cópias só para fora (leitura, `find`); escrita por comando (commit); tudo aplicado no `flush` da thread dona. Daí vieram as peças: handle, deleção em duas passadas, flush único, comandos por tipo, etc.
5. **Tensões da consolidação (T1–T9), resolvidas:** sem orquestrador, sem modos de acesso, configs pequenas, câmera com commit, `get` não bloqueante...
6. **Componentes:** opção B, o 5º comando (eventos), envio em lote, `UISurface`, `ViewThread`, binds.
7. **Passo 0 do plano:** tarefas de setup, estado transitório nas cópias (proposta do Pedro + ajustes), ids por thread, referência da Scene, subárvore na deleção, ciclo de vida, UI fechada.
8. **Revisão final:** costuras encontradas ao percorrer cada funcionalidade (D65–D71).
9. **Revisão da v1 (R27–R29):** o Pedro descobriu que a v1 apresentava como decisões dele propostas que ele nunca aprovou (D56–D64). Ele reabriu todas e decidiu cada uma (§2.4). Na mesma revisão, aprovou a Fase 0 já implementada (D72) e definiu as regras da §0.1.

## 2.2 Decisões do núcleo

**D1 — `EngineThread` padronizada.** Toda thread de longa duração deriva de uma base comum.
- *Por quê:* antes, cada módulo rodava a própria thread sem padrão nenhum. O `SceneRenderer` já tinha um ciclo de vida bom (Template Method: setup, laço, cleanup), que vale generalizar.
- *Rejeitado:* thread pool. Essas threads não se revezam: são sempre as mesmas, sempre ativas.

**D2 — `ThreadRegistry` global + `current()` via `thread_local`.**
- *Por quê:* qualquer código precisa saber em que thread está (para a afinidade e para o `caller` dos comandos). Um mapa `thread::id → EngineThread*` exigiria trava em cada consulta; o `thread_local` não.
- O **índice** de registro de cada thread é a chave dos mapas de comandos e define a **ordem dos produtores** no flush.
- `bindCurrent` liga a thread corrente a uma `EngineThread` (necessário para a UI, cujo laço não é nosso).

**D3/D62 — `EngineThreadBounded` é a classe base (por herança) dos objetos de runtime. No 3D, é a base de `Asset3dInstance` (não de `Node`).**
- *Por quê herança:* o Pedro rejeitou uma classe de estado separada para cada classe de instância (difícil de estender).
- *Por quê `Asset3dInstance` (D62, resposta (b) do Pedro na R27):* o `Node` é só o elo da árvore (pai e filhos); id, nome e transform vivem no `Asset3dInstance`.
- Os `UIElement` são outra hierarquia e herdam diretamente. As configs, a câmera, o `HighlightSet`, o `UISurface` e os binds também são `EngineThreadBounded`.

**D4, D24 — Afinidade e deleção são verificadas por assert, não por exceção.**
- *Por quê:* uma exceção que atravessa um callback do CEF ou da Filament (código C ou de terceiros) derruba o processo.
- A forma concreta da verificação é a D58.

**D5 — Sem máscara de bits manual.**
- *Por quê:* é difícil de estender: uma flag e uma condicional por campo, e na herança é preciso saber qual foi o último bit do pai.
- *Consequência:* o problema das **atualizações perdidas (P1)** fica em aberto. O Pedro decidiu **conviver** com ele por enquanto: "a última escrita vence" (D14).

**D6 — CQRS simplificado.** As cópias saem pela leitura (`find`); as escritas entram por comando (commit).
- *Por quê:* elimina as travas nos objetos. A dona aplica tudo num ponto seguro, e quem está fora trabalha numa cópia própria, sem corrida.
- *Rejeitado:*
  1. mutex por objeto: disperso e sujeito a deadlock;
  2. a cópia feita sob demanda **na thread estrangeira**: lia o original enquanto a dona escrevia;
  3. proxy: repassar chamadas ainda exige trava.

**D7/D42 — Conjunto fechado de comandos: Commit, Create, Destroy, Find e Event.**
- *Por quê:* comandos arbitrários entre threads (lambdas soltas) reintroduzem o caos que motivou tudo. Um conjunto fechado é auditável.
- O `Event` (o 5º) foi aberto conscientemente na D42.

**D8, D26, D67 — Flush único, na thread dona, ANTES do `update`, em toda iteração; também no laço de pré-início; o `cleanup` drena.**
- *Por quê antes do update:* os comandos postados durante o setup (configs, cena) já valem no primeiro frame, e os systems enxergam no update um estado consistente.
- *Por quê no pré-início (D67):* as tarefas de setup da `SceneThread` (e da UI) fazem `find` no renderer e **esperam**. Se o renderer não fizer flush antes do `start()`, a subida trava. O `waitStart` atual já processa comandos; isso vira obrigatório.

**D9, D28 — Um mapa por tipo de comando, com chave = índice da thread produtora e um mutex por produtor, segurado só no push e na troca.**
- *Por quê:* a arquitetura elimina travas nos **objetos**, mas passar uma mensagem entre threads exige algum ponto de sincronização. O mutex por produtor só é disputado entre aquele produtor e a dona, por nanossegundos. É ele que garante a **visibilidade**: o par unlock/lock cria a relação happens-before, e a dona enxerga a cópia inteira.
- *Separar por tipo* perde a ordem de chegada **entre tipos**, e isso não faz falta:
  - um commit nunca depende de um create do mesmo flush (para ter a cópia, o objeto precisa ter existido num find anterior);
  - commit → destroy é ordenado pelas fases do flush.
- *Rejeitado:* uma struct única com todos os campos (sem segurança de tipos); fila lock-free SPSC agora (fica como **P13**, se uma medição justificar).

**D10 — Todo `find` recebe uma entrada de resultado, mesmo vazia; toda promise é cumprida.**
- *Por quê:* no desenho original do Pedro, um find sem resultado nunca cumpria a promise, e quem esperava travava para sempre.

**D11 — Id sequencial do comando.** O contador fica na dona e é atômico, porque os produtores chamam o push concorrentemente.

**D13 — `commitSync` = promise + wait, sem cópia extra; `commitAsync` = o comando leva uma cópia própria.**
- *Por quê:* se o comando guardasse um ponteiro para a cópia de quem chamou, essa pessoa poderia editá-la ou destruí-la antes do flush (corrida ou uso depois de liberar).
  - No `commitSync`, quem chama fica bloqueado, então não há risco.
  - No `commitAsync`, o comando leva a sua própria cópia.
- *Rejeitado:* passar a posse da cópia por movimento, porque ponteiros ou referências guardados antes do movimento ficariam pendurados. O Pedro prefere segurança por construção.
- A dona nunca faz `commitSync` em si mesma (ela esperaria o próprio flush): assert.

**D14 — A consistência entre commits concorrentes é de quem chama** (documentada). Vale "a última escrita vence".

**D15 — `copy()` e `applyChanges()` são virtuais; cada classe decide o que copiar e com que profundidade.**
- Para `Asset3dInstance`, a profundidade foi decidida na R26: cópia **profunda** (D50).

**D16 — As promises ficam em `std::shared_ptr`.**
- *Por quê:* a `std::promise` não pode ser copiada, e as lambdas precisam caber em `std::function` (que exige callables copiáveis). O `std::move_only_function` é C++23, e o Pedro não quer subir o padrão.

**D22 — O handle `{thread dona, id}` liga a cópia ao original; só a dona o resolve.**
- *Por quê:* um `commitAsync` feito com uma cópia antiga pode chegar **depois** de o original ter sido apagado. Com ponteiro, seria uso depois de liberar; com handle, a dona procura o id, não acha e descarta.
- Os ids são monotônicos e nunca reaproveitados, então o handle não precisa de "geração".

**D23 — O flag `isDeleted` é privado, no core; o getter é público; só o flush o altera (`friend EngineThread`).**
- *Por quê:* marcar no meio de um frame deixaria systems que já rodaram sem ver a marca. Marcar só no flush garante que todos a vejam durante um update inteiro.
- Até a própria dona deleta via comando (o efeito começa no próximo flush). Isso vale para todo comando: a dona também enfileira para si mesma.

**D25, D53 — Deleção em duas passadas; marcar a raiz marca a subárvore inteira.**
- *Por quê:* os systems (wireframe, selector, gizmo) guardam referências. Hoje existe uma "carência" implícita: marcar no frame, destruir no `finishRender`, o wireframe limpar no `onFrameEnd`. Ao reativar o `erase` (O2), essa carência precisa ser explícita: o flush N marca, o update N é a carência e o flush N+1 destrói.
- *Por quê a subárvore (D53):* o wireframe segura ponteiros para meshes **filhos**; marcando só a raiz, os filhos ficariam fora da lista de carência.
- *Rejeitado:* destruir no mesmo flush em que marca (nenhum system vê a marca); um hook "estou destruindo" que empurra a notificação (foi escolhida a lista de marcados, que os systems consultam).
- *Fora do escopo:* deletar um subnó que não é raiz (P5).

**D27 — Thread gerenciada × não gerenciada.**
- Gerenciada (`ManagedEngineThread`): a thread e o laço são nossos.
- Não gerenciada (`UnmanagedEngineThread`): o laço é de terceiros (CEF). Uma "bombada" postada nesse laço chama `flush()` e depois `update()`.

**D30 — Sem `ProducerOnlyThread`.**
- *Por quê:* o Pedro considerou desnecessária, porque a main vai ser refatorada e vai deixar de produzir comandos (vira só lançadora).
- *Consequência:* só `EngineThread`s produzem comandos. Até a main virar lançadora (Fase 7), o caminho antigo da main pode ficar quebrado. Isso é aceito (D64), e **não há andaime**.

**D31 — Mantidos:**
- `findObject(id)`: é a consulta interna do handle; a busca por predicado é o comando Find;
- `m_affinityThread`;
- `m_copies`;
- as duas listas de deleção, `m_markedThisFlush` e `m_markedLastFlush`. São um double buffer porque, no mesmo flush, o passo de destruição consome a lista antiga enquanto o passo de marcação enche a nova.

**D32 — Os modos de acesso (NO_SYNCED/SOFT_SYNCED) foram removidos.**
- *Por quê:* na v2, todo acesso estrangeiro a um original é proibido, então os modos não têm mais papel.

**D33 — Sem orquestrador** (P7).
- *Por quê:* com o flush rodando em toda iteração, o orquestrador perdeu função. Cada thread faz o próprio flush, e a ordem entre threads não é garantida, o que é aceito.

**D34 — Câmera com commit.** A câmera vira `EngineThreadBounded`. Quem a move (a navegação) altera uma **cópia** e comita; o `applyChanges` na dona chama a Filament.
- Saem `setCameraState`, `m_pendingCamera` e `takePendingCamera`.

**D35 — `Scene::get(id)` não bloqueia: devolve nulo; só na dona.**
- *Por quê:* na dona, esperar a instanciação travaria (ela esperaria o próprio flush). Fora dela, devolver o original é proibido (R1). Quem está fora espera o `future` do `find`.

**D37 — `applyChanges` (ex-`populateFrom`):** aplica os valores **e as lógicas consequentes** (recarregar o IBL, ajustar o viewport...). Compara o valor antigo com o novo para não refazer trabalho pesado.
- **Isso não evita atualizações perdidas** (P1).

**D38 — Objetos de configuração pequenos, um assunto cada:** `IblConfig`, `DirectionalLightConfig` e `ViewportConfig`, no lugar de `setIBL`/`addDirectionalLight`/`resize`.
- *Por quê:* reduz as atualizações perdidas (campos sem relação, editados por threads diferentes, não ficam no mesmo objeto) e elimina o `postCommand` arbitrário.

**D39 — Toda `EngineThread` tem `addSystem`; sem validação de thread; os systems não são `EngineThreadBounded`; são adicionados só antes do início e nunca modificados depois.**
- *Por quê:* o SceneConfigurer adiciona tudo com nenhuma thread ativa. Não há concorrência, então não há o que validar.
- **O tipo guardado é o `SceneScopeSystem` que já existe** (`include/core/SceneScopeSystem.h`): `addSystem(std::unique_ptr<SceneScopeSystem>)`. Não existe classe nova de system (D63).
- Os systems saem da `Scene` (`m_systems`, `addSystem`, `removeSystem`, `getSystemOfType`) e passam a viver na thread.

**D40 — Passkey `FlushAccess`** (construtor privado, `friend EngineThread`).
- *Por quê:* o `applyChanges` lê a cópia na thread **dona**, mas a afinidade da cópia é de **quem pediu**; a destruição precisa ler um objeto marcado. Os dois acessos são legítimos e precisam passar pela verificação de acesso (D58) sem disparar o assert.

**D41 — Opção B primeiro:** os objetos da cena continuam no renderer, e a `SceneThread` só tem systems (que trabalham com cópias).
- *Por quê:* os objetos atuais misturam lógica e GPU (o transform escreve direto no `TransformManager`). Separar a lógica do proxy de render (opção A) é uma refatoração grande; a B valida o modelo sem ela.
- *Futuro:* algo próximo da A (com o P17).

**D42 — 5º comando, `EventCommand`, + `invoke`.**
- *Por quê:* o input precisa chegar a quem está em outra thread. Alternativas avaliadas:
  1. um callback na `ViewThread` (a lógica de navegação iria parar lá);
  2. polling de estado publicado (um find por frame; toques curtos se perdem; mais latência);
  3. um comando novo, que executa o handler **na thread dona do handler**, no flush.

  O Pedro escolheu (3).
- O payload é `shared_ptr<const EventType>`: uma base polimórfica vazia, com os dados nas filhas, imutável e compartilhável entre threads sem cópia.
- O `invoke` é **adiado** (o nome é para ficar transparente para quem chama).
- O bind guarda **a function e a thread de destino**.
- Fase no flush: depois do Destroy e antes do Find. Assim o handler enxerga o estado já atualizado, e os finds daquele flush enxergam o efeito dos eventos.
- Servirá para a física no futuro.

**D43 — Envio em lote.**
- *Por quê:* sem lote, o renderer pode trocar as filas no meio dos N commits de um frame do gizmo e desenhar 3 objetos movidos e 2 não.
- O lote é **por `update`** (o movimento continua frame a frame); não é "pipocar" commits soltos.

**D44, D45 — `UISurface`; o `m_uploadBuffer` sai.**
- O original do `UISurface` pertence ao **renderer** (textura + quad).
- A `UIThread` guarda uma cópia, põe os bytes do `OnPaint` nela (`shared_ptr<const Frame>`, com um pool de 2–3 frames) e faz `commitAsync`.
- O `applyChanges` troca o ponteiro e marca sujo, e o `update` do renderer faz **um** upload por frame.
- *Por quê:* elimina o canal especial (o double buffer + atomics, tocado por três threads). Copiar a cópia copia só o ponteiro.
- *Por quê tirar o `m_uploadBuffer`:* o `PixelBufferDescriptor` da Filament consome o buffer de forma assíncrona, e reescrevê-lo no frame seguinte pode corromper um upload pendente. Com o frame compartilhado, o callback do descriptor solta a referência.
- *Ideia original do Pedro:* os bytes como propriedade do `UIElement` raiz. Foi ajustada porque o commit aplica **no original, na thread dona**, e a textura é do renderer.

**D46 — Navegação e gizmo vão para a `SceneThread`; o wireframe fica no renderer; um `HighlightSet` substitui o `postCommand` do wireframe.**
- O `HighlightSet` é um objeto do renderer (ids destacados). Quem seleciona comita nele, e o wireframe, no renderer, cria e remove as entidades.

**D47 — `ViewThread`** (gerenciada): SDL + janela + laço de eventos + binds.
- *Por quê:* no Windows, as mensagens de janela vão para a thread que **criou** a janela, e o `SDL_PollEvent` precisa rodar nela (que não precisa ser a main).
- Ela mistura view e input; a separação fica para depois (P11). Uma futura thread de input só **consome** o que a thread da janela repassa.

**D48 — Binds em duas camadas** (o modelo da Unreal Enhanced Input, do Unity Input System e do Godot InputMap). Detalhes na §3.12.

## 2.3 Decisões do passo 0

**D49 — Tarefas de setup (`addSetupTask`).** O configurer, rodando na main, entrega funções a cada thread, e cada thread as executa **na própria thread**, no fim do setup. A main continua criando e subindo as threads.
- *Problema:* os objetos iniciais (cena do arquivo, configs, UI) têm afinidade, e a main não é `EngineThread` (não tem `caller`).
- *Alternativas rejeitadas:* (b) `setup` virtual em subclasses por aplicação, porque tira a configuração do configurer; (c) a main como produtora, porque ressuscita a `ProducerOnlyThread`.
- Na UI, as tarefas rodam no `ui_ready` (D65).

**D50 — Estado transitório nas cópias de objetos ligados à Filament** (proposta do Pedro, "provisória, que provavelmente vai durar").
- A cópia guarda o transform num **`TransientTransform`**, e o commit o aplica na Filament.
- **Ajustes, todos decididos (R24–R26):**
  1. **(R25)** O `getTransform()` da cópia devolve o `TransientTransform`.
     - Ele é **subclasse** de `FilamentAsset3dTransform`, com um construtor que não exige o `TransformManager&`, e sobrescreve o `setParent`.
     - Ele **nasce no `copy()`, na dona** (é o único lugar onde o retrato pode ser lido sem corrida) e depois vive na thread que recebeu a cópia.
     - Fica guardado no próprio `m_transform` da cópia, então o `getTransform()` funciona **sem nenhuma condicional**.
     - *Por quê:* os systems usam `getTransform()->...` diretamente (`GizmoSystem.h:301,302,321,322,454,657`; `ObjectSelectorSystem.h:170`).
  2. **(R24) A leitura também é transitória:** ler o `TransformManager` de fora é corrida.
  3. **(R26) Mundo do pai:** cópia **profunda** (descendentes, nunca ancestrais) + retrato do mundo do pai (`parentWorld`) **só no nó do topo** da subárvore copiada. Abaixo do topo, o mundo é calculado **por encadeamento** das matrizes locais das cópias. `setWorldMatrix(M)` faz `local = inverse(mundo do pai) × M`.
     - *Rejeitado:* copiar os ancestrais. Daria árvores incompletas (só o caminho, sem irmãos) ou a árvore inteira copiada a cada find, além de dono invertido, commit de ancestrais por engano e duplicação.
     - O Pedro registrou que ter um transform a mais para manter em dia não é bom (P18) e uma ideia de reaproveitar cópias (P19). Os dois ficam para depois.
  4. ~~Flag de sujo~~ **retirado (R24):** é o P1, com o qual o Pedro decidiu conviver.
  5. **(R24) Todo estado ligado à Filament é transitório na cópia:** visibilidade (`setVisible` chama `setLayerMask`), câmera (`lookAt`, projeção, FOV)... Regra R19: **numa cópia, nenhum método toca a Filament.**
- **Definitivo (P17):** um TransformManager próprio, em SoA, como fonte da verdade.

**D51 — Os ids vêm do contador da thread dona** (atômico; o `create` chamado de fora devolve o id na hora). As Scenes perdem o `m_lastId`.
- *Por quê:* a Scene principal e a `FilamentOverlayScene` teriam contadores começando em 1, no **mesmo** registro do renderer, e colidiriam.

**D52 — Cada `Asset3dInstance` guarda a referência da Scene dona; o `Scene::find` filtra por ela.**
- *Por quê:* as peças do gizmo são `FilamentMeshAsset3dInstance` (o mesmo tipo dos objetos), então um cast não as separa. Sem o filtro, o Salvar gravaria o gizmo, e o picking o acertaria.
- O Pedro primeiro achou que ids contíguos + cast bastavam; ao saber disso, mudou de ideia: "pode pôr a referência da Scene".

**D53** — ver D25.

**D54 — Ciclo de vida mínimo** (§3.3). Ele está amarrado à Filament, ao SDL e ao CEF → P16.

**D55 — A etapa da UI (D21) está fechada.**
- A UI é **não gerenciada**: o CEF cria a `TID_UI` por causa do `multi_threaded_message_loop`, e a bombada é feita com `CefPostDelayedTask(TID_UI)`.
- `UISurface` (D44); input por evento (D42); o dono dos elementos é a `UIThread`.
- O Assimp continuar travando a UI durante o Carregar é aceito por ora.

## 2.4 Decisões das rodadas R27–R29 (revisão da v1)

> Na v1, estes itens apareciam como "defaults que o Pedro deixou seguir". **Eram propostas do agente da nuvem, não decisões.** O Pedro reabriu todos e decidiu como está abaixo. O texto da v1 para estes itens **não vale**.

**D56 — Dados de geometria da cópia: copiar os mesmos arrays do original.** (R27)
- O Pedro: "Não crie MeshCpuData, copie os mesmos arrays do objeto original para o objeto cópia. Não é ótimo mas resolve."
- No `copy()` de `FilamentMeshAsset3dInstance`, copiar `cpuPositions`, `cpuNormals`, `cpuIndices`, `boundsMin`, `boundsMax` e `m_boundsSet`, do jeito que estão (os mesmos tipos, por valor).
- **TODO obrigatório**, logo acima dessa cópia, dizendo:
  - que **não é ótimo**;
  - **por quê**: cada cópia duplica a geometria inteira (o picking e o Salvar copiam MBs);
  - que será **trocado pelo `Asset3dDataManager`**;
  - **o endereço da memória P22** (o caminho do arquivo `asset3d-data-manager.md` que você vai criar, Parte 7).

  Modelo (ajuste o caminho para o real):
  ```cpp
  // TODO [D56/P22]: NAO E OTIMO. Cada copia duplica a geometria inteira do mesh
  // (posicoes, normais, indices e bounds); o picking e o Salvar copiam MBs por find.
  // Sera trocado pelo Asset3dDataManager (pool SoA de dados de asset, fonte da verdade).
  // Ver memoria P22: <caminho completo>/memory/asset3d-data-manager.md
  ```
- *Solução definitiva pensada pelo Pedro (P22):* um pool gigante de dados de asset em estrutura SoA, parecido com o futuro TransformManager (P17); o I/O ainda vai ser pensado.
- *Rejeitado:* a struct `MeshCpuData` compartilhada (proposta da v1, que o Pedro não reconheceu como decisão dele).

**D57 — O flag de deleção compartilhado tem que existir.** (R27, confirmado na R28: "é isso")
- Cada original tem um `std::shared_ptr<std::atomic<bool>>`, criado no construtor do original e ligado pelo flush ao marcar.
- As cópias recebem **o mesmo ponteiro** no construtor de cópia (o `shared_ptr` não copia o bool: todas apontam para o mesmo `atomic`).
- Na cópia, `isDeleted()` = flag local (ligado por `destroy()` na própria cópia, D23) **ou** flag compartilhado.
- *Por quê:* sem isso, quem segura cópias (a seleção da `SceneThread`) continuaria mostrando, por exemplo, o gizmo num objeto já deletado. Os commits seriam descartados pelo handle, mas isso confunde.
- *Rejeitado:* consultar o mapa de deleção da dona (exige trava, e o id sai do mapa depois da destruição).
- **A lógica do botão Deletar fica para depois** (P20). O Pedro: "prefiro ter o resto pronto e rodando antes". A **mecânica** de deleção (D23, D25, D53, D57, o `erase` reativado, D69) é implementada normalmente.

**D58 — Verificação de acesso por macro, em Debug.** (R28, R29)
- Uma **macro** (`LITE_CHECK_ACCESS()`) chamada nos acessores dos objetos `EngineThreadBounded`.
- Verifica **afinidade** (o objeto está sendo usado na thread de afinidade dele) **e deleção** (o objeto não está deletado), **inclusive nas cópias**.
  - Foi informado ao Pedro, e ele aceitou: numa cópia, o flag compartilhado (D57) muda de forma assíncrona. Se a deleção acontecer entre o teste de `isDeleted()` de quem usa e o acesso, o assert dispara (falso positivo).
- **Só em Debug:** a macro vira vazia com `NDEBUG`. O Pedro perguntou se macro exigia mudar o CMake: **não exige** (é pré-processador comum, num header, e o `NDEBUG` já é definido pelo CMake na Release).
- As sobrecargas com `FlushAccess` (D40) liberam os acessos legítimos do `applyChanges` e da destruição.
- `isDeleted()` nunca dispara o assert (R4).

**D59 — Salvar = `find` das raízes + cópias profundas + DTO e serialização na `UIThread`.** (R27, resposta (a))
- `find` das raízes da Scene principal: filtro da Scene (D52) + `parent == nullptr` + `!isDeleted()`.
- As cópias vêm profundas (D50.3), com a geometria copiada (D56).
- `buildInstace3dDtos(cópias)` → serialização **na `UIThread`**, fora do frame de render.

**D60 — Seleção e picking na `SceneThread`, com o picking partido em dois.** (R27 → R28 → R29, resposta (b))
- **O system de seleção vai para a `SceneThread`, junto com o gizmo.**
  - O Pedro perguntou se o system de picking já pertence a uma thread, por ser adicionado à Scene. Sim: um system pertence à thread que chama os hooks dele (hoje, a render thread; o `intersect`, porém, é chamado pela main). A resposta do Pedro, (b), foi levá-lo para a `SceneThread`.
- **Manter a lógica que já funciona**, de `ObjectSelectorSystem::intersect` (`include/editor/ObjectSelectorSystem.h:79-130`), **partida em dois**:
  - **fase larga** = o predicado do `find`, executado **no renderer, sobre os originais**: a esfera envolvente da raiz e dos descendentes (`accumulateWorldBounds`) dentro do cone em volta do raio do clique (`alpha - beta <= coneHalfAngle`), mais o teste de alcance. É exatamente o lambda que já existe. O raio, a origem e o cone são calculados na `SceneThread`, com a cópia da câmera e o tamanho do `ViewportConfig` (D70), e **capturados por valor** no predicado;
  - **fase fina** = o raycast nos triângulos que já existe (`intersect(origin, ray, roots)`), executado na `SceneThread` **sobre as cópias** (profundas, com a geometria copiada, D56), devolvendo o mais próximo. Antes, como hoje, as peças do gizmo (cópias) são testadas com o mesmo raio.
- A seleção guarda **cópias**. O gizmo recebe a seleção na mesma thread (o mesmo callback de hoje, `m_onSelectedObjectsChange`). O wireframe recebe por commit no `HighlightSet` (D46).
- O Pedro tinha um rascunho alternativo (testar os cantos da bounding box contra o volume de visão). Ele mesmo o descartou: "Só esqueça isso, mantenha a lógica que já funciona partindo em dois".
- O custo de copiar a geometria para a fase fina é temporário: "de qualquer forma é temporário, resolveremos depois" (P22).
- A v1 descrevia outra coisa (o teste do raio inteiro dentro do predicado, com a escolha do mais próximo na `SceneThread`). Era proposta do agente da nuvem, não decisão; **não implemente**.

**D61 — A `SceneRendererThread` herda de `ManagedEngineThread`.** (R27, resposta (a))
- *Por quê:* o `SceneRenderer` já é um Template Method com o mesmo formato (setup, frame, cleanup).

**D62** — ver D3. (R27, resposta (b))

**D63 — Sem classe nova de system; a thread específica chama os hooks.** (R28, R29)
- O entendimento do Pedro, confirmado: "o EngineThread não traz nenhum dos hooks de SceneSystemScoped, eles são chamados no filho específico EngineThread". O `update` virtual de cada `EngineThread` executa a lógica específica daquela thread.
- **Não existe `EngineSystem`.** A `EngineThread` base guarda os systems (D39, tipo `SceneScopeSystem`) e **não chama hook nenhum**.
- **`SceneRendererThread`:** chama os **6 hooks** dos systems dela, na **mesma ordem e nos mesmos pontos do frame** de hoje (`Scene::update`, `Scene.h:175-198`). Systems dela: o wireframe e o render do overlay do gizmo.
- **`SceneThread`:** chama **só `onFrameBegin` e `onFrameEnd`** dos systems dela.
  - O Pedro: "a SceneThread não renderiza... ela contém a lógica de acontecimentos da cena não atribuída a nenhum asset3dInstance, algo que é mais global da cena".
  - Systems dela: navegação, seleção e a lógica do gizmo.
- **Consequência:** o gizmo é dividido em duas partes. A **lógica** vai para a `SceneThread` (D46); o **render do overlay** fica no renderer (a `SceneThread` não renderiza). Ver §3.10.
- `ViewThread` e `UIThread` não têm systems nesta refatoração.

**D64 — O app não precisa funcionar entre as fases; entre elas, só compilar.** (R27, R28)
- O Pedro: "o app não vai funcionar entre fases, se quebrar vou decidir depois o que fazer".
- E: "Sim, só compilar. No meio do caminho só vou avaliar se nada absurdo foi escrito e se a sintaxe continua correta... só vou avaliar funcionamento em runtime no fim."
- **Sem andaimes de transição** (a v1 propunha um "produtor externo −1" e destinos provisórios para os handlers; tudo isso caiu).

## 2.5 Decisões da revisão final (costuras)

**D65 — As tarefas de setup da `UIThread` rodam quando o `ui_ready` do JavaScript chegar.**
- *Por quê:* `window.liteUI.addElement` só existe depois que o React carrega. Hoje o `start()` espera `m_uiAppReady` por isso.
- *Consequência (D49 + D65):* a cópia do `UISurface`, de que a `UIThread` precisa para comitar os pixels (D44), é obtida nessas tarefas. Antes delas, a `UIThread` não tem cópia, então os `OnPaint` anteriores não têm onde ser comitados.

**D66 — As peças do gizmo (cena de overlay, raiz e partes) são criadas na tarefa de setup do renderer**, e não de forma preguiçosa no primeiro frame.
- *Por quê:* a `SceneThread` busca a cópia das peças **no setup dela**; sem isso, a lista viria vazia.

**D67 — Flush obrigatório no laço de pré-início** (ver D8).

**D68 — `create`, `find` e `destroy` da `Scene` podem ser chamados de outras threads.**
- Isso **decorre de decisões do Pedro**: o `find` é chamado "do lado de fora" (v2, item 8); create e destroy viram comandos (D7, D23). Os três **só enfileiram comandos** e não leem o estado da Scene (o ponteiro da thread dona é imutável).
- **A regra restritiva "só esses três" NÃO é decisão:** é o **P21**, que fica **indefinido** (o Pedro "tende a concordar, mas precisa analisar melhor"). Nada no plano precisa de outro método da Scene fora da dona, e a R1 já proíbe ler o estado da Scene fora da dona.

**D69 — O `finalizeDeletion` do renderer roteia cada id para a Scene dona do objeto** (principal ou overlay), pela referência da D52.

**D70 — A `ViewThread` publica o handle nativo da janela e o tamanho real (`FULLSCREEN_DESKTOP`) antes do `ready`.**
- O renderer usa os dois no setup.
- A `SceneThread` lê o tamanho numa cópia do `ViewportConfig`, para o raio do picking e do gizmo.

**D71 — O botão "Deletar" continua como hoje (TODO vazio). NÃO implemente o fluxo de deleção pela UI.**
- *Por quê:* a UI não tem a seleção (ela mora na `SceneThread`). Existe uma sugestão do agente da nuvem (um evento "deletar seleção" da UI para a `SceneThread`), que o Pedro deixou para depois. **Grave a memória P20** (Parte 7).
- A **mecânica** de deleção é implementada normalmente (D57) e fica pronta para o P20.
- A linha do callback que hoje busca o selector na Scene (`scene->getSystemOfType<ObjectSelectorSystem<...>>()`, `EditorSceneConfigurer.h:162`) deixa de compilar quando os systems saem da Scene (D39). Remova **só essa linha** e mantenha o comentário TODO como está.

## 2.6 Decisão da Fase 0

**D72 — Correções independentes da Fase 0** (O1 com captura por valor; trava no `Scene::getAll()`; `destroyAsset` idempotente).
- Foram incluídas pelo agente da nuvem sem aprovação explícita. O Pedro viu o código gerado pelo agente local, concordou e mandou tratá-las como decisões normais (R27).

## 2.7 Quem aprovou o quê (resumo das origens)

| Ids | Origem |
|---|---|
| D1–D48 | Discussões v1, v2 e consolidação (decisões do Pedro item a item) |
| D49–D55 | Passo 0 (R22–R26) |
| D56–D64 | R27–R29 (revisão da v1; o texto da v1 para eles **não vale**) |
| D65–D67, D69–D71 | Revisão final (aprovados um a um pelo Pedro; o Deletar ficou para depois → P20) |
| D68 | Consequência de decisões do Pedro; a regra "só esses" é o P21 (indefinido) |
| D72 | R27 (Fase 0) |

## 2.8 O que este documento deliberadamente NÃO fixa

Nenhum destes pontos é decisão. Eles caem na liberdade mecânica (§0.3), e você não deve transformá-los em perguntas.

- **Nomes mecânicos** (siga o padrão do código ao redor):
  - a classe nova que recebe a parte de render do gizmo (§3.10); no backend, use o prefixo `Filament`;
  - os nomes das ações de input e das classes de evento (filhas de `EventType`) (§3.12);
  - o nome do método ou sinal com que a main espera o pedido de saída vindo da `ViewThread` (§3.3).
- **Constantes de ajuste** (marcadas `// [AJUSTE NAO DECIDIDO PELO PEDRO]` e listadas no relatório):
  - o atraso do reagendamento da bombada da UI no `CefPostDelayedTask` (§3.3).
- **Forma de ligar systems da mesma thread entre si** (por exemplo, o callback seleção → gizmo, que hoje usa `scene->getSystemOfType`): capturar o ponteiro antes do `std::move` ou buscar o system na thread; o resultado é o mesmo.
- **Onde fica a sequência dos hooks do renderer:** pode ir para o `update` da `SceneRendererThread` ou continuar num método da Scene que recebe a lista de systems, **desde que a ordem dos hooks e das fases de render seja idêntica à de hoje**.

---

# PARTE 3 — O DESENHO FINAL (especificação)

## 3.1 Princípio

**Só a thread dona toca o original.** Fora dela circulam **cópias** e **comandos**. Cada thread se sincroniza num único ponto seguro, o `flush()`, que roda antes do `update()`.

## 3.2 As threads

| Thread | Classe | Tipo | Dona de | Systems (hooks chamados) |
|---|---|---|---|---|
| **View** | `ViewThread : ManagedEngineThread` | gerenciada | janela SDL; binds (`InputContext`, `InputAction`, `InputBinding`, `ActionState`) | nenhum |
| **Render** | `SceneRendererThread : ManagedEngineThread` (D61) | gerenciada | `Engine`, swapchain; Scene principal e os objetos dela (opção B, D41); `FilamentOverlayScene` + raiz e peças do gizmo; `IblConfig`, `DirectionalLightConfig`, `ViewportConfig`; câmera; `HighlightSet`; `UISurface` | `FilamentWireframeSystem` e a parte de render do gizmo (classe nova, §3.10). **Os 6 hooks**, na ordem de hoje (D63). |
| **Scene** | `SceneThread : ManagedEngineThread` | gerenciada | nada nesta fase (B); guarda **cópias** | `EditorNavigationSystem`, `FilamentObjectSelectorSystem` (seleção) e a lógica do gizmo (`GizmoSystem`/`FilamentGizmoSystem`, sem o render). **Só `onFrameBegin` e `onFrameEnd`** (D63). |
| **UI** | `UIThread : UnmanagedEngineThread` | **não gerenciada** (a `TID_UI` do CEF) | `UIElement`s (os painéis são donos dos filhos) | nenhum |
| **main** | — | não é `EngineThread` | — | cria, configura, lança, espera e desce |

- A `m_cefThread` continua existindo **só** para chamar `CefInitialize` e `CefShutdown` (o `CefShutdown` precisa rodar na mesma thread do `CefInitialize`). Ela não é uma `EngineThread`.
- **Direções de espera:** a `UIThread` e a `SceneThread` podem esperar o renderer (por exemplo, o `future` de um `find`). **O renderer nunca espera ninguém.** A dona nunca espera a si mesma (o `commitSync` na dona é assert, D13).

## 3.3 Ciclo de vida (D49, D54, D65–D67, D70)

```
main():
  1. CefExecuteProcess(...)            (1ª instrução; mantém o comportamento de subprocesso)
  2. cria ViewThread, SceneRendererThread, SceneThread, UIThread   (construídas, não lançadas)
  3. SceneConfigurer (nenhuma thread ativa):
       addSystem(...) em cada thread                                        [D39, D63]
         render: FilamentWireframeSystem; parte de render do gizmo
         scene:  FilamentObjectSelectorSystem; lógica do gizmo; EditorNavigationSystem
                 (o callback seleção → gizmo é ligado aqui, como hoje)
       addSetupTask(...)                                                    [D49]
         view:   criar os binds padrão (§3.12), que são objetos da ViewThread; sem esperar ninguém
         render: carregar default_scene.le (a mesma lógica de hoje: populateFromDto → create);
                 criar IblConfig, DirectionalLightConfig, ViewportConfig, câmera,
                 HighlightSet, UISurface;
                 criar a cena de overlay, a raiz e as peças do gizmo                [D66]
         scene:  find (com espera) das cópias: câmera, ViewportConfig, HighlightSet,
                 raiz do gizmo (profunda, com as peças)                       [D60, D66, D70]
         ui:     (rodam no ui_ready, D65) find da cópia do UISurface;
                 montar painéis, texto, campo e botões (o configureUI de hoje)
  4. view.launch();   view.waitReady()     → handle nativo + tamanho publicados   [D70]
  5. render.launch(); render.waitReady()   → swapchain criada; o laço de pré-início faz flush [D67]
  6. scene.launch();  scene.waitReady()    (o setup espera finds do renderer: ok por D67)
  7. ui.launch()                            (CefInitialize na m_cefThread; a bombada roda na TID_UI)
  8. start() em view, render e scene        (a UI bombeia sozinha)
  9. espera o pedido de saída vindo da ViewThread (fechar a janela / SDL_QUIT)
 10. descida, na ordem inversa: ui.stop() → scene.stop() → render.stop() (destrói a swapchain)
     → view.stop() (destrói a janela; SDL_Quit)
```

Detalhes:
- **Na dona, o `create` também é comando** (D7, D23). A cena carregada na tarefa de setup do renderer é instanciada no primeiro flush do laço de pré-início (D67), antes de qualquer `find` da `SceneThread` ser respondido. Isso vale também quando os dois chegam no mesmo flush, porque os creates (passo 3) vêm antes dos finds (passo 6).
- **A `ViewThread` não pode esperar o renderer no setup dela.** O renderer só é lançado depois do `view.waitReady()`, então uma espera ali trava a subida.
  - A `ViewThread` precisa de uma cópia do `ViewportConfig` para comitar o resize da janela (§3.15). Ela faz o `find` **depois do `start`**, **sem esperar**: verifica o `future` a cada `update` e passa a usar a cópia quando ela estiver pronta.
  - As tarefas de setup da `ViewThread` só criam os binds, que são objetos dela (D47, D49); nenhuma espera alguém.
  - Os handlers dos binds são lambdas montados pelo configurer, que conhece os systems e as threads de destino. Eles capturam por valor (R14) e só rodam na thread de destino, via `invoke` (D42).
- **A main não trata eventos.** Hoje o laço da main nunca sai (não há `case SDL_QUIT`). Com o ciclo de vida da D54, o fechamento vem da `ViewThread`: ao receber `SDL_QUIT` ou o fechamento da janela, ela sinaliza a main, que faz a descida. O nome do método ou sinal é mecânico (§2.8).

**`stop()` de uma thread** (D54):
1. Para de aceitar comandos. Um `enqueue` depois disso é descartado, com assert em Debug.
2. Flush final.
3. As promises pendentes são **quebradas**: quem espera recebe `std::future_error` e nunca trava.
4. `cleanup()` na própria thread.
5. A entrada no registro fica **morta**; nunca é apagada (os handles continuam válidos como ponteiro).

**Iteração gerenciada** (`ManagedEngineThread`): `flush(); update(dt); espera`. A espera é o sleep de 1 ms do laço atual do `SceneRenderer`, generalizado (D1). O `update` da `ViewThread` faz o `SDL_PollEvent` em laço, como o da main faz hoje.

**Iteração não gerenciada** (`UIThread`): uma tarefa agendada com `CefPostDelayedTask(TID_UI, tarefa, atraso)` (D55).
- O **atraso** é uma constante de ajuste não decidida (§2.8): constante nomeada, marcada `// [AJUSTE NAO DECIDIDO PELO PEDRO]` e citada no relatório.
- Na primeira bombada: `ThreadRegistry::bindCurrent(this)`.
- Em toda bombada: `flush()` → `update(dt)` → reagenda (R6).
- Quando o `ui_ready` chegar, as tarefas de setup rodam (D65), **fora do flush**.

## 3.4 O flush (ordem fechada)

```
flush():                                                          (só na dona)
  1. por produtor (na ordem do registro): sob o mutex DELE, troca os 5 mapas
     (commit, create, destroy, event, find)
  2. finalizeDeletion(m_markedLastFlush)        → GPU + erase, roteado pela Scene dona   [D69]
  3. In: commits (resolve o handle; nulo ou marcado ⇒ descarta, e o commitSync recebe false;
         senão applyChanges(*cópia, FlushAccess))
         → depois, os creates (instantiate)
  4. Destroy: resolve; nulo ou já marcado ⇒ ignora; senão marca a raiz + a subárvore
     (flag privado + flag compartilhado, D57) → m_markedThisFlush                          [D25, D53]
  5. Events: handler(*evento)                                                              [D42]
  6. Out: para cada find, m_copies[id] = {} (a entrada existe sempre, D10);
          para cada objeto do registro × cada find: filtro da Scene (D52) + match(obj)
          → copy() (profundo para Asset3dInstance) → afinidade = caller → m_copies[id];
          set_value de todas as promises; limpa m_copies
  7. m_markedLastFlush = m_markedThisFlush; limpa m_markedThisFlush
```

## 3.5 Deleção (linha do tempo)

```
flush N    passo 4: X e a subárvore marcados   → markedThisFlush = {X, filhos}; flag compartilhado = true
           passo 7:                             → markedLastFlush = {X, filhos}
update N   os systems veem isDeleted() e markedForDeletion() e soltam as referências
           (só em onFrameBegin/onFrameEnd, que rodam mesmo quando o frame é pulado, R8)
flush N+1  passo 2: finalizeDeletion({X, filhos}) → GPU + erase → os destrutores desregistram
```

- O `erase` do `Scene::destroy` volta a valer (O2), agora dentro do `finalizeDeletion`.
- `finalizeDeletion` chama `FilamentInstanceFactory::destroyFilament3dAsset` para a raiz, roteando pela Scene dona (D69), e faz o `erase` no mapa dessa Scene.
- Sai o flush de deleção do `FilamentScene::finishRender` (`flushDeletedFilament3dAssets`) e o da `FilamentOverlayScene` (l.56).
- Nesta refatoração, nada na UI dispara deleção (D71). A mecânica fica pronta para o P20.

## 3.6 Cópias e estado transitório (D15, D50, D56, D57)

O `copy()` roda **na dona** (passo 6 do flush). Para `Asset3dInstance`, ele é **profundo**: copia os descendentes, nunca os ancestrais. Ele cria:
- o **`TransientTransform`** com o retrato `local` do nó;
- **só no nó do topo** da subárvore copiada, também o retrato `parentWorld` (o mundo do pai do original);
- **abaixo do topo**, cada filho copiado tem o `TransientTransform` ligado ao transform transitório do pai copiado pelo **`setParent` sobrescrito** (R25). O mundo é calculado por encadeamento: `mundo = mundoDoPai × local`, onde `mundoDoPai` vem do pai copiado (encadeado) ou, no topo, do `parentWorld`;
- os campos transitórios de **todo** estado ligado à Filament:
  - visível;
  - na câmera: eye, target, fov, aspect, near, far;
- o **flag de deleção compartilhado** (o mesmo `shared_ptr`, D57);
- no mesh, a **cópia dos arrays** `cpuPositions`, `cpuNormals`, `cpuIndices`, `boundsMin`, `boundsMax`, `m_boundsSet`, **com o TODO da D56** acima;
- tudo o que o mapper de DTO lê (D59): id, nome, matriz local (pelo transitório), visível, `materialName`, posições, normais, índices e bounds (`getUVS` já devolve vazio hoje);
- a **afinidade** da cópia = quem pediu (o `caller` do find), ajustada pelo flush.

Regras da cópia:
- **A entidade** na cópia é só um número; nunca é usada para chamar a Filament.
- **Numa cópia, nenhum método toca a Filament** (R19). O destrutor da cópia não libera nada (R9). Os elos da cópia (pai e filhos) apontam só para cópias, nunca para originais (R9).

O **`applyChanges(src, FlushAccess)`** do original, na dona:
- aplica o `local` do transitório no transform real (`setLocalMatrix`);
- aplica a visibilidade e o estado da câmera nas APIs da Filament (`setLayerMask`, `lookAt`, `setProjection`);
- aplica o nome;
- compara antes, para não refazer trabalho (D37);
- **não** aplica os filhos: cada nó alterado recebe o próprio commit. A profundidade da cópia serve à leitura e ao encadeamento.

## 3.7 Comandos (API)

| Comando | Criado por | Na dona | Retorno |
|---|---|---|---|
| `CommitCommand` sync | `copia->commitSync()` | `applyChanges(*borrowedCopy, key)` | `bool` (quem chama espera; assert: quem chama ≠ dona) |
| `CommitCommand` async | `copia->commitAsync()` | `applyChanges(*ownedCopy, key)` | — |
| `CreateCommand` | `scene->create(...)` | `instantiate()` (dados e materiais clonados na entrada, como hoje; id pré-alocado) | o id, na hora |
| `DestroyCommand` | `obj->destroy()` (numa cópia, liga o flag local na hora) / `scene->destroy(id)` | marca a raiz + a subárvore | — |
| `EventCommand` | `destino->invoke(handler, evento)` | `handler(*evento)` | — |
| `FindCommand` | `scene->find(pred)` | percorre, filtra pela Scene, `copy()` | `future<CopyList>` |

- `enqueueBatch(CommandBatch)` empurra vários comandos sob **uma** trava do produtor (D43).
- O `caller` de todo comando é `ThreadRegistry::current()`.
- **Objetos que não estão numa Scene** (câmera, configs, `HighlightSet`, `UISurface`) são buscados com um `FindCommand` **sem filtro de Scene** (`sceneFilter = nullptr`), enviado direto à thread dona (`enqueue(FindCommand)`), com um predicado que reconhece o tipo.

## 3.8 Systems e hooks (D39, D63)

- A `EngineThread` base guarda `std::vector<std::unique_ptr<SceneScopeSystem>>`, preenchido por `addSystem` antes do início. **A base não chama hook nenhum.**
- **`SceneRendererThread`:** chama os 6 hooks na ordem exata de hoje (`Scene.h:175-198`):
  ```
  onFrameBegin → (update da UI) → prepareRender? → onRenderPrepared → preRenderScene → renderScene
  → postRenderScene → renderUI → onSceneRendered → finishRender → onFrameEnd
  ```
  `onFrameBegin` e `onFrameEnd` rodam sempre; os do meio, só se o `prepareRender` deu certo. A sequência pode ficar no `update` do renderer ou num método da Scene que recebe a lista (§2.8), **desde que a ordem seja idêntica**.
- **`SceneThread`:** no `update(dt)`, chama `onFrameBegin(dt)` de todos os systems dela, depois `onFrameEnd(dt)`, **e mais nada**. Ela não renderiza.
- **Ordem dos systems na `SceneThread`:** a mesma ordem relativa de hoje no configurer (`EditorSceneConfigurer.h:68-71`: gizmo, selector, navegação). O gizmo precisa tratar o clique antes da seleção (§3.9).
- A `Scene` perde `m_systems`, `addSystem`, `removeSystem` e `getSystemOfType`. O `main.cpp` e o configurer deixam de usá-los (Fase 7).
- **Limpeza de referências (R8):** só em `onFrameBegin`/`onFrameEnd`. Esses dois rodam mesmo quando o frame é pulado.

## 3.9 Seleção e picking (D60)

Fluxo de um clique esquerdo, reproduzindo `main.cpp:493-541` e `ObjectSelectorSystem::intersect`:

1. **`ViewThread`:** o bind do botão esquerdo (com a posição do mouse e o estado do Shift esquerdo) faz `invoke` do handler na `SceneThread`.
2. **`SceneThread`, flush (passo 5):** os handlers **só registram** o pedido (posição do clique, se é aditivo). É o que a main faz hoje: coleta os eventos e só depois do `SDL_PollEvent` faz o picking.
   - O gizmo trata o clique primeiro, como hoje (`gizmoSystem->digestInput` vem antes do picking, `main.cpp:441`). O teste das peças usa as **cópias** que a `SceneThread` já tem (não há `find` nem espera).
3. **`SceneThread`, `onFrameBegin` do selector:** se há um clique pendente **e** o gizmo não iniciou uma ação (`getCurrentGizmoAction()` vazio, como em `main.cpp:501`):
   1. calcula a origem (posição da **cópia** da câmera) e o raio (`MathUtils::calcScreenPixelRay` com a cópia da câmera, a posição do clique e o tamanho da **cópia** do `ViewportConfig`; alcance `10000.0f`, como hoje), e `coneHalfAngle` = FOV da cópia da câmera × 0,5;
   2. **fase larga:** `scene->find(predicado)`, sendo o predicado o **lambda que já existe** em `intersect` (l.89-118), com `origin`, `rayDir`, `rayLength` e `coneHalfAngle` **capturados por valor**. Ele roda no renderer, sobre os originais, e testa `isDeleted()` primeiro (R5). O resultado são as **cópias profundas** das raízes que passaram;
   3. **espera o `future`**. A espera fica aqui, no update, e não no handler, porque esperar dentro do flush é o tema 3.9, que está em aberto (§0.2). Fora do flush, a `SceneThread` pode esperar o renderer (§3.2);
   4. **fase fina:** `intersect(origin, ray, candidatos)` (a sobrecarga que já existe), sobre as cópias. Devolve o id do mesh mais próximo, ou −1;
   5. se achou: localiza a **cópia** com esse id dentro das cópias recebidas; se o clique não é aditivo, `clearSelected()`; `addSelected(cópia)`. O callback de hoje leva a seleção ao gizmo (`setOperatingAssets`), na mesma thread;
   6. posiciona o gizmo no ponto médio da seleção (`getSelectionMedianPoint`, como em `main.cpp:524-526`), escrevendo no transitório da **cópia** da raiz do gizmo;
   7. atualiza a cópia do `HighlightSet` com os ids selecionados;
   8. os commits do update (raiz do gizmo, `HighlightSet`) vão **em lote** (D43).
- **Posse:** a seleção guarda cópias. Como o mesh atingido pode ser um filho dentro de uma cópia profunda, quem guarda a seleção mantém vivas as cópias de raiz (a `CopyList`) que possuem os nós selecionados. Nada de ponteiro pendurado (R3).
- **Deleção:** no `onFrameBegin`, a seleção solta as cópias com `isDeleted()` (D57; R8).
- A geometria das cópias é a cópia dos arrays (D56). É cara, e isso é aceito por ora (P22).

## 3.10 Gizmo: divisão entre lógica e render (D46, D63, D66)

Hoje o `GizmoSystem` (core, template) + `FilamentGizmoSystem` (backend) fazem tudo nos hooks do renderer (`GizmoSystem.h:157-236` e `463+`). Com a D46 (o gizmo vai para a `SceneThread`) e a D63 (a `SceneThread` não renderiza), ele se divide em duas partes. **Reaproveite o código existente; não reescreva os cálculos.**

**Parte de render** (renderer; classe **nova** no backend, `SceneScopeSystem`, nome mecânico, §2.8):
- o que hoje é render ou recurso de GPU: `initializeOverlay`, a cena de overlay (`FilamentOverlayScene`) e a view dela, o ciclo da cena de overlay fora do frame (`updateOverlay`) e o render pass em `postRenderScene` (`renderOverlay`);
- **a criação da raiz e das 9 peças** (`createRoot`, `createPart`) e o encaixe das peças na raiz (`attachPartToRoot`) saem do primeiro frame e passam para a **tarefa de setup do renderer** (D66). A posse da raiz e das peças (originais) fica no renderer;
- a restrição documentada em `GizmoSystem.h:113-119` continua valendo: nada que crie recurso roda no `postRenderScene`.

**Parte de lógica** (`SceneThread`; continua na hierarquia `GizmoSystem`/`FilamentGizmoSystem`, sem os métodos de render):
- `digestInput` (agora alimentado pelos eventos dos binds, §3.12, em vez de `SDL_Event`), `intersectGizmo`, as ações, o arrasto, `applyGizmoTransforms`, `calcGizmoScaleFactor` e a escala pela distância da câmera, `getGizmoTransform`, `getCurrentGizmoAction`, `setOperatingAssets`, `mapMeshesToAction`;
- trabalha sobre **cópias**:
  - a cópia profunda da raiz do gizmo (com as peças), obtida na tarefa de setup da `SceneThread`;
  - as cópias dos selecionados (`m_operatingAssets`);
  - a cópia da câmera (no lugar do `m_camera`);
  - o tamanho do `ViewportConfig` (no lugar de `m_viewWidth`/`m_viewHeight`);
- `mapMeshesToAction` passa a percorrer a cópia da raiz (as peças vêm nela), em vez de `m_overlayScene->getNode(id)`;
- escreve os transitórios das cópias dos selecionados e da cópia da raiz do gizmo. **Todos os commits do update vão num `enqueueBatch`** (D43), para nenhum objeto "descolar" dos outros num frame.

## 3.11 Navegação e câmera (D34, D46)

- O `EditorNavigationSystem` vai para a `SceneThread`.
- Os handlers dos binds de navegação fazem o que o `digestInputEvent(SDL_Event)` faz hoje (as flags `mov_*`, o botão direito segurado e o acúmulo de `horizontal_direction`/`vertical_direction` com `VELOCITY_LOOK` e `MAX_PITCH`), agora a partir dos eventos dos binds.
- O `onFrameBegin` integra o movimento como hoje, mas o timer passa a ser o `dt` da `SceneThread`, em vez do `static` com o contador de performance do SDL.
- No lugar do `onUpdateNavigationCallback` → `setCameraState`, ele altera a **cópia da câmera** (transitório: eye, target...) e faz o commit no lote do update.
- As constantes (`VELOCITY_LOOK`, `VELOCITY_MOVEMENT`, `MAX_PITCH = 1.5`) continuam iguais.
- Ressalva do código atual: a flag `left_button_down` do `digestInputEvent` é ligada pelo botão **direito** (o nome está trocado). Mantenha o comportamento; não renomeie.

## 3.12 Input: `ViewThread` e binds (D47, D48)

- **`SdlInputTranslator`** é o **único** lugar com tipos do SDL. Ele absorve o `sdlKeyToInputKey` da main e traduz eventos SDL para `INPUT_KEYS`, `INPUT_KEY_STATES` e `INPUT_ANALOGS`.
- **`InputAction`:** Button, Axis1D ou Axis2D.
- **`InputBinding`:**
  - tecla ou eixo (`INPUT_KEYS`/`INPUT_ANALOGS`);
  - modificadores (Ctrl, Shift, Alt);
  - gatilho: Pressed, Released, Hold, Tap ou Chord;
  - processadores: negar, escalar, dead zone; compostos, como WASD → Axis2D.
- **`InputContext`:** um conjunto de binds com prioridade e consumo, numa pilha (Chain of Responsibility). Nesta refatoração, **nenhum contexto consome** (o foco da UI está adiado, P15): os eventos vão para a UI **e** para a cena, como hoje.
- **`ActionState`:** valor + fase (Started, Ongoing, Triggered, Completed).
- **Laço:**
  1. traduz;
  2. atualiza o estado bruto (atual e anterior);
  3. percorre a pilha;
  4. se um bind casou: processa → avalia o gatilho → `invoke` do handler na thread de destino.

  O bind guarda a function **e** a `EngineThread*` de destino. Uma tabela de busca `(tecla, modificadores) → binds` é refeita no `applyChanges` dos binds.
- Os binds são `EngineThreadBounded` da `ViewThread`.
- **Binds padrão.** Eles reproduzem o comportamento atual; os nomes das ações e dos eventos são mecânicos (§2.8):

| Entrada (hoje) | Comportamento a reproduzir | Destino |
|---|---|---|
| Botão **direito** (pressionar/soltar) | habilita e desabilita olhar + mover | `SceneThread` (navegação) |
| Movimento do mouse (delta `xrel`/`yrel`) | olhar, enquanto o botão direito estiver segurado | `SceneThread` (navegação) |
| **W/S/D/A** (pressionar/soltar) | frente, trás, direita, esquerda | `SceneThread` (navegação) |
| **Espaço** / **Ctrl esquerdo** (pressionar/soltar) | sobe / desce | `SceneThread` (navegação) |
| Botão **esquerdo** pressionado (com a posição) | clique: gizmo primeiro; senão picking (§3.9) | `SceneThread` (gizmo, seleção) |
| **Shift esquerdo** segurado no clique | seleção aditiva | `SceneThread` (seleção) |
| Botão esquerdo segurado + movimento; botão esquerdo solto | arrasto do gizmo e fim do arrasto | `SceneThread` (gizmo) |
| Todos os eventos brutos | o que o `sendInputEvent` faz hoje (mouse, roda, teclado, modificadores) | `UIThread` |

- **Fechar a janela / `SDL_QUIT`:** a `ViewThread` sinaliza a main (§3.3).
- **Resize da janela:** a `ViewThread` comita na cópia do `ViewportConfig` (§3.15), quando ela já estiver disponível (§3.3).

## 3.13 Wireframe e `HighlightSet` (D46)

- O `HighlightSet` é um `EngineThreadBounded` do renderer com os **ids** destacados.
- A `SceneThread` altera a cópia dele (§3.9) e comita.
- No renderer, o `FilamentWireframeSystem` reage aos ids: resolve cada id para o original (registro da thread, `findObject`) e, se for `FilamentMeshAsset3dInstance` (o mesmo `dynamic_cast` de `main.cpp:537`), cria a entidade de wireframe; remove as que saíram do conjunto. Isso substitui o `postCommand` com `clearWireframeMeshes`/`addWireframeMesh` de `main.cpp:530-540`.
- A sincronização de transforms continua no `preRenderScene`.
- **Limpeza:** no `onFrameEnd`, via `markedForDeletion()` (a subárvore está incluída, D53), no lugar do `find(isDeleted)` de hoje.
- O auto-track continua comentado.

## 3.14 UI: `UIThread`, `UISurface`, elementos e botões (D44, D45, D55, D65, D71)

- **`UIThread : UnmanagedEngineThread`:** browser, client, `OnPaint`, `OnQuery`, `cef_events`, a ponte JS, a lógica do `sendInputEvent` e o `processModifiers`. Tudo roda na `TID_UI`.
- A `m_cefThread` só faz `CefInitialize`/`CefShutdown` (com `multi_threaded_message_loop = true`, como hoje).
- **`UISurface`** (renderer, criado na tarefa de setup do renderer): textura, quad, material e view da UI.
  - O `applyChanges` troca o ponteiro do frame e marca sujo.
  - O `update` do renderer faz **um** upload por frame (`setImage` com um `PixelBufferDescriptor` cujo callback solta o frame) e desenha a UI depois da cena, como o `renderUI` de hoje.
- **Pixels:** no `OnPaint` (`TID_UI`), BGRA→RGBA num frame do pool → `shared_ptr<const Frame>` na **cópia** do `UISurface` → `commitAsync`.
  - Antes das tarefas de setup do `ui_ready`, ainda não há cópia (D65), então não há o que comitar.
- **Saem (D45):** `m_uploadBuffer`, `m_pixelBuffers`, os índices de escrita e leitura e o `m_swapMutex`.
- **Elementos:** `UIElement : EngineThreadBounded`, com dono = `UIThread`. Os painéis são donos dos filhos (`unique_ptr`). O registro `registerElement(id, UIElementHandler)` com `void*` **não muda** (O4). Os elementos são montados nas tarefas de setup da UI, que rodam no `ui_ready` (D65); o corpo é o `configureUI` de hoje.
- **Botões:**
  - **Carregar:** o import roda na `UIThread` (Assimp travando a UI é aceito, D55) → `scene->create(...)`, com caller = `UIThread`. A captura continua por valor (O1/R14).
  - **Salvar:** D59.
  - **Deletar:** continua um TODO vazio (D71). Só sai a linha `scene->getSystemOfType<...>()`, que deixa de compilar.
- **Input da UI:** o handler do evento bruto (§3.12) aplica, na `TID_UI`, a mesma lógica do `sendInputEvent` de hoje.

## 3.15 Configs (D38)

- **`IblConfig`, `DirectionalLightConfig` e `ViewportConfig`** são `EngineThreadBounded` do renderer, criados na tarefa de setup do renderer (D49).
- O `applyChanges` de cada um reproduz o que hoje fazem `setIBL`, `addDirectionalLight` e `resize` (`FilamentSceneRenderer.cpp`).
- Saem os métodos `setIBL`, `addDirectionalLight` e `resize` do renderer, e o `postCommand` arbitrário.
- O valor inicial do `ViewportConfig` é o tamanho publicado pela `ViewThread` (D70).
- Fato do código atual: hoje **ninguém chama `resize`**. No desenho, o resize da janela chega pela `ViewThread` (§3.12).

## 3.16 Regras (para o código e para a revisão)

| # | Regra |
|---|---|
| R1 | Só a dona toca o original. |
| R2 | Conjunto fechado de comandos (5). |
| R3 | O flag de deleção só muda no flush, por comando. Nada de ponteiro pendurado. |
| R4 | `isDeleted()` nunca dispara assert. |
| R5 | O predicado do find testa `isDeleted()` primeiro. |
| R6 | Thread não gerenciada: flush e depois update, sempre. |
| R7 | Flush antes do update; também no pré-início; o cleanup drena. |
| R8 | Limpeza de referências só em `onFrameBegin`/`onFrameEnd`. |
| R9 | `copy()` não toca a Filament; o destrutor da cópia não libera nada; os elos da cópia não apontam para originais. |
| R10 | Consistência entre commits concorrentes é de quem chama. |
| R11 | `commitSync` nunca na dona. |
| R12 | *(removida: a v1 tinha "nunca esperar dentro de flush, predicado, `applyChanges` ou handler", mas isso nunca foi aprovado. O tema 3.9 está em aberto; ver §0.2.)* |
| R13 | Direções de espera: a UI e a Scene podem esperar o renderer; o renderer nunca espera ninguém. |
| R14 | Callbacks capturam por valor, nunca `[&]` (é a causa do O1). |
| R15 | C++20. |
| R16 | Não passar uma cópia de uma thread estrangeira para outra. |
| R17 | Systems e tarefas de setup só antes do início. |
| R18 | `applyChanges` compara para não refazer trabalho; isso **não** evita perdas (P1). |
| R19 | Numa cópia, nenhum método toca a Filament (tudo é transitório). |
| R20 | `invoke` é adiado; o lote é para as mudanças de um mesmo update. |
| R21 | Da `Scene`, `create`/`find`/`destroy` podem ser chamados de outra thread (D68). Se outros também podem é o P21, indefinido; o plano não precisa de nenhum outro. |

---

# PARTE 4 — CONTRATO DE API (esqueletos obrigatórios)

> Estes esqueletos fixam **nomes, responsabilidades e comportamento**. A implementação interna é sua, desde que respeite os comentários e a Parte 3. O código vai em `include/core/threading/` (o core não inclui backend), mais os `.cpp` necessários (no `target_sources`).
> Diferenças em relação à v1: **não existe `EngineSystem`**; `addSystem` recebe `SceneScopeSystem`; a base não chama hooks; não existe produtor externo −1; a macro da D58 verifica deleção também nas cópias; o encadeamento do `TransientTransform` passa pelo `setParent`.

```cpp
// ===================== include/core/threading/EventType.h =====================
namespace lite {
// [D42] Base polimórfica dos eventos (input; futuramente física). Vazia: os dados ficam nas filhas.
struct EventType { virtual ~EventType() = default; };
}

// ===================== include/core/threading/Handle.h ========================
namespace lite {
class EngineThread; class EngineThreadBounded;
// [D22] Liga a cópia ao original. Só a dona resolve (assert). nullptr = original apagado.
struct Handle {
    EngineThread* owner = nullptr;
    int id = -1;
    EngineThreadBounded* resolve() const;      // = owner->findObject(id), só na dona
};
}

// ===================== include/core/threading/EngineThreadCommand.h ===========
namespace lite {
using CopyList = std::vector<std::unique_ptr<EngineThreadBounded>>;
struct CommandBase   { int id = -1; EngineThread* caller = nullptr; bool executed = false; };
struct CommitCommand : CommandBase {
    Handle target;
    const EngineThreadBounded*           borrowedCopy = nullptr;   // commitSync
    std::shared_ptr<EngineThreadBounded> ownedCopy;                // commitAsync
    std::shared_ptr<std::promise<bool>>  promise;                  // só no sync
};
struct CreateCommand  : CommandBase { std::function<void()> instantiate; };
struct DestroyCommand : CommandBase { Handle target; };
struct EventCommand   : CommandBase {
    std::function<void(const EventType&)> handler;
    std::shared_ptr<const EventType>      event;
};
struct FindCommand    : CommandBase {
    const void* sceneFilter = nullptr;                             // [D52] Scene dona exigida (nullptr = sem filtro)
    std::function<bool(EngineThreadBounded*)> match;               // [R5] testa isDeleted() primeiro
    std::shared_ptr<std::promise<CopyList>>   promise;
};
struct CommandBatch {                                              // [D43]
    std::vector<CommitCommand> commits; std::vector<CreateCommand> creates;
    std::vector<DestroyCommand> destroys; std::vector<EventCommand> events;
    std::vector<FindCommand> finds;
};
}

// ===================== include/core/threading/EngineThreadBounded.h ===========
namespace lite {
struct CopyTag {};
class FlushAccess { friend class EngineThread; FlushAccess() = default; };   // [D40]

class EngineThreadBounded {
public:
    explicit EngineThreadBounded(EngineThread* owner);   // original: registra na dona (id do contador, D51);
                                                         // cria o flag compartilhado [D57]
    virtual ~EngineThreadBounded();                      // original: desregistra; cópia: nada

    int  getId() const;
    EngineThread* getOwnerThread() const;
    bool isCopy() const;                                 // = m_original.has_value()
    bool isDeleted() const;                              // [R4] nunca dispara assert; cópia: local || compartilhado

    void destroy();                                      // [D23] sempre comando; na cópia liga o flag local na hora
    bool commitSync();                                   // [D13] assert(caller != dona)
    void commitAsync();                                  // [D13] o comando leva uma cópia própria

    virtual std::unique_ptr<EngineThreadBounded> copy() const = 0;                       // [D15] roda na dona
    virtual void applyChanges(const EngineThreadBounded& src, const FlushAccess&) = 0;    // [D37]

protected:
    EngineThreadBounded(const EngineThreadBounded& original, CopyTag);  // cópia: NÃO registra; guarda o handle;
                                                                        // compartilha o flag [D57];
                                                                        // a afinidade é ajustada pelo flush
    // [D58] (Fase 8) Debug: afinidade + deleção, inclusive em cópias.
    void checkAccess() const;
    void checkAccess(const FlushAccess&) const {}       // liberado para applyChanges e destruição [D40]

private:
    friend class EngineThread;
    void markDeleted();                                  // liga o local e o compartilhado (só o flush chama)
    EngineThread* m_ownerThread = nullptr;               // original: a dona; cópia: a dona do original
    EngineThread* m_affinityThread = nullptr;            // original: a dona; cópia: quem pediu
    int  m_id = -1;
    bool m_isDeletedLocal = false;
    std::shared_ptr<std::atomic<bool>> m_deletedShared;  // [D57]
    std::optional<Handle> m_original;                    // só nas cópias
};

// [D58] (Fase 8) Só em Debug; usa o NDEBUG que o CMake já define na Release. Sem mudança no CMake.
#ifndef NDEBUG
  #define LITE_CHECK_ACCESS() this->checkAccess()
#else
  #define LITE_CHECK_ACCESS() ((void)0)
#endif
}

// ===================== include/core/threading/EngineThread.h ==================
#include <core/SceneScopeSystem.h>                       // [D39, D63] o tipo de system que já existe
namespace lite {
class ThreadRegistry {                                   // [D2]
public:
    static int add(EngineThread*);                       // devolve o índice (ordem dos produtores)
    static EngineThread* current();                      // thread_local
    static void bindCurrent(EngineThread*);
};

class EngineThread {
public:
    explicit EngineThread(std::string name);             // registra no ThreadRegistry
    virtual ~EngineThread();
    int  index() const;
    bool isOwnerThread() const;

    // Comandos (produtoras). Descartados depois do stop [D54].
    int  enqueue(CommitCommand); int enqueue(CreateCommand); int enqueue(DestroyCommand);
    int  enqueue(FindCommand);   int enqueue(EventCommand);
    void enqueueBatch(CommandBatch);                     // [D43] uma trava só
    void invoke(std::function<void(const EventType&)> handler,
                std::shared_ptr<const EventType> event); // [D42] adiado; caller = current()

    // Configuração (antes do início; sem validação) [D39, D49]
    void addSystem(std::unique_ptr<SceneScopeSystem>);   // a base só GUARDA; não chama hook nenhum [D63]
    void addSetupTask(std::function<void()>);

    // Ids (atômico; o create chamado de fora pré-aloca) [D51]
    int  allocateId();

    // Dona
    EngineThreadBounded* findObject(int id) const;       // [D31] usado pelo Handle
    const std::vector<int>& markedForDeletion() const;   // lista de carência [D25]

protected:
    void flush();                                        // §3.4, passos 1–7
    void runSetupTasks();                                // fim do setup (gerenciada) / ui_ready (UI, D65)
    const std::vector<std::unique_ptr<SceneScopeSystem>>& systems() const;   // a thread específica chama os hooks
    virtual void update(float dt) = 0;                   // a lógica específica da thread [D63]
    virtual void finalizeDeletion(const std::vector<int>& ids) = 0;   // [D69] roteia pela Scene
    void stopAcceptingCommands(); void breakPendingPromises();       // [D54]
private:
    friend class EngineThreadBounded;
    int  registerObject(EngineThreadBounded*);           // id via allocateId()
    void unregisterObject(int id);
    // Mapas por tipo (chave = índice do produtor), um mutex por produtor, contador de comandos,
    // contador de ids (atomic), registro (unordered_map<int, EngineThreadBounded*>, SEM posse),
    // m_markedThisFlush, m_markedLastFlush, m_copies, systems, setupTasks, acceptingCommands (atomic).
};

class ManagedEngineThread : public EngineThread {       // [D27] laço nosso
public:
    void launch(); void waitReady(); void start(); void stop();
protected:
    virtual bool setup() = 0;      // na thread nova; no fim: runSetupTasks()
    virtual void cleanup() = 0;    // na thread nova
    // threadMain: bindCurrent → setup (false → direto para o cleanup, como hoje) → runSetupTasks → ready
    //   → [enquanto !started: flush(); sleep 1 ms]                         [D67]
    //   → [enquanto running: flush(); update(dt); sleep 1 ms]              [D1, D8]
    //   → stop (§3.3): flush final, breakPendingPromises, cleanup, bindCurrent(nullptr); entrada morta
};

class UnmanagedEngineThread : public EngineThread {     // [D27] laço alheio
public:
    void pump(float dt);           // flush(); update(dt);  [R6]
};
}
```

**Notas sobre o esqueleto:**
- **Id da raiz criada por `create` (D51):** o `create` pré-aloca o id e o devolve na hora. Ao instanciar, a raiz recebe esse id (como o `setId(entry.id)` de hoje, `Scene.h:283`), e o registro usa esse id. Os demais nós recebem ids do contador ao se registrar.
- **Verificação de acesso (D58, Fase 8):** o `applyChanges` e a destruição precisam ler os campos sem disparar a verificação (D40). Isso pode ser feito com as sobrecargas `FlushAccess` ou lendo os membros diretamente dentro da própria classe; a forma é mecânica, o efeito é o mesmo.

**`TransientTransform`** (backend, `include/filament/data/assets/TransientTransform.h`):

```cpp
// [D50] Transform das CÓPIAS. Nunca toca o TransformManager.
class TransientTransform : public FilamentAsset3dTransform {
public:
    // Criado no copy(), NA DONA, com o retrato. parentWorld só no nó do TOPO da subárvore copiada [R26].
    TransientTransform(const glm::mat4& local, std::optional<glm::mat4> parentWorld);

    // Sobrescreve TODOS os getters e setters de Asset3dTransform (posição, rotação, escala,
    // local, mundo) sobre m_local, sem TransformManager.
    //   mundo do pai = (m_parent ? m_parent->getWorldMatrix() : m_parentWorld.value_or(I))
    //   getWorldMatrix() = mundo do pai × m_local
    //   setWorldMatrix(M): m_local = inverse(mundo do pai) × M
    // setParent (sobrescrito, R25): guarda o transform do pai COPIADO, para o encadeamento [R26].
    bool setParent(const Asset3dTransform* parentTransform) override;

private:
    glm::mat4 m_local;
    std::optional<glm::mat4> m_parentWorld;               // só no topo
    const Asset3dTransform* m_parent = nullptr;           // o transform transitório do pai copiado
};
// Exige que FilamentAsset3dTransform tenha um construtor protegido sem TransformManager&.
// Para isso, o membro m_transformManager passa de referência a ponteiro (nulo nas cópias).
```

---

# PARTE 5 — PLANO DE IMPLEMENTAÇÃO (fase a fase)

> **Entre as fases: só compilar** (D64). O app pode ficar quebrado no meio do caminho; isso é esperado. **Sem andaimes.**
> Ao fim de **cada** fase: compilar, commit, relatório (§0.5). Avance depois do ok do Pedro (revisão de código).
> Em qualquer imprevisto: §0.4.

### Antes da Fase 1 — Memórias
- Grave as memórias da **Parte 7**, especialmente a **P22** (`asset3d-data-manager.md`): o TODO da D56 (Fase 2) aponta para o caminho dela.
- Crie o `docs/architecture/threading/DESVIOS.md` (vazio, com um cabeçalho) e o `threading-implementation-progress.md` na memória.

### Fase 0 — Correções independentes ✅ (concluída e aprovada, D72)
Não refaça.

### Fase 1 — Núcleo de threading
1. Criar `include/core/threading/` com `EventType.h`, `Handle.h`, `EngineThreadCommand.h`, `EngineThreadBounded.h` e `EngineThread.h`, conforme a **Parte 4**, mais os `.cpp` (no `target_sources`).
2. `ThreadRegistry` (D2): índice, `current()` com `thread_local`, `bindCurrent`; entradas mortas nunca apagadas.
3. `EngineThread`:
   - mapas por tipo (5), chave = índice do produtor, **um mutex por produtor** (D9, D28);
   - contador de comandos (D11) e contador de ids (D51), atômicos;
   - registro `id → EngineThreadBounded*` sem posse; `findObject`;
   - `enqueue` (5 sobrecargas), `enqueueBatch` (D43), `invoke` (D42);
   - `addSystem` (guarda `unique_ptr<SceneScopeSystem>`, sem chamar hooks) e `systems()` (D39, D63);
   - `addSetupTask`/`runSetupTasks` (D49);
   - o `flush()` **exatamente** como na §3.4:
     - a marcação da subárvore (D53) percorre os `children` de `Node`, com `dynamic_cast` para `EngineThreadBounded`;
     - o flag compartilhado (D57);
     - a entrada vazia garantida em todo find (D10);
     - o filtro de Scene (D52);
   - `markedForDeletion()`;
   - `stopAcceptingCommands`/`breakPendingPromises` (D54).
4. `EngineThreadBounded`: construtor do original (registra; cria o flag compartilhado), construtor de cópia (`CopyTag`: não registra; handle; flag compartilhado), `isDeleted`, `destroy`, `commitSync` (assert na dona), `commitAsync` (cópia própria via `copy()`), `markDeleted` (friend).
   - `checkAccess` e a macro ficam para a Fase 8.
5. `ManagedEngineThread`: `launch`/`waitReady`/`start`/`stop` e o `threadMain` da Parte 4, com flush no laço de pré-início (D67) e o sleep de 1 ms do laço atual.
6. `UnmanagedEngineThread::pump` (R6).
- **Aceite:** compila. Nada usa as classes ainda.

### Fase 2 — Objetos de runtime
1. **`Asset3dInstance : EngineThreadBounded`** (D62).
   - O construtor do original recebe a thread dona.
   - A `Scene` passa a ter um ponteiro para a thread dona, **imutável** depois da construção (D68). Quem o preenche é o renderer, na Fase 3. A factory e a Scene passam esse ponteiro aos nós que criam.
2. **Referência da Scene dona** em cada `Asset3dInstance` (D52), preenchida na instanciação (raiz e filhos).
3. **`TransientTransform`** (Parte 4, D50).
   - `FilamentAsset3dTransform` com o `TransformManager` como ponteiro + construtor protegido sem `TransformManager&`.
   - `TransientTransform` sobrescreve todos os getters e setters e o `setParent`.
4. **`copy()` e `applyChanges()`** em `FilamentAsset3dInstance` e `FilamentMeshAsset3dInstance` (e em toda outra subclasse concreta de `Asset3dInstance` que exista; confira no código), conforme a §3.6:
   - cópia profunda (descendentes; os filhos copiados ligados pelo `setParent` dos transitórios);
   - `parentWorld` só no topo;
   - visível transitório: `setVisible` na cópia **não** chama `setLayerMask`;
   - **arrays de geometria copiados, com o TODO da D56** (texto na §2.4, com o caminho real da memória P22);
   - tudo o que o mapper de DTO lê (§3.6).
5. **Câmera (D34, D50):** `FilamentCameraAsset3dInstance` passa a ser `EngineThreadBounded`, com estado transitório na cópia (eye, target, fov, aspect, near, far), e o `applyChanges` chama `lookAt`/`setProjection`. A remoção do `setCameraState`/`takePendingCamera` é na Fase 3.
6. O flag de deleção da Filament (`m_isDeleted`/`markAsDeleted`) **continua** até a Fase 3, onde é removido junto com a mecânica de deleção.
- **Aceite:** compila.

### Fase 3 — Render thread no modelo; API da Scene por comandos; deleção; configs; highlight; render do gizmo; `UISurface` (lado do renderer)
1. **`SceneRendererThread : ManagedEngineThread`** (D61), a partir do `SceneRenderer`/`FilamentSceneRenderer`:
   - `setup`/`cleanup` iguais aos de hoje, mais o preenchimento do ponteiro de thread dona das Scenes (principal e overlay);
   - `update(dt)` = o `renderFrame` de hoje, sem a câmera pendente;
   - a sequência de hooks da §3.8, com os systems da thread (D63);
   - `finalizeDeletion` (D69).

   O `postCommand`/`processCommands` e o `waitStart` antigos saem (o laço de pré-início com flush os substitui, D67).
2. **`Scene`:**
   - sai o `m_lastId` da `Scene` e da `FilamentOverlayScene` (D51);
   - `create` → `CreateCommand` (id pré-alocado; a raiz o recebe; dados e materiais clonados como hoje);
   - `destroy` → `DestroyCommand`;
   - `find` → `FindCommand` com `sceneFilter = this` (D52);
   - `get` não bloqueia (D35): saem `m_instantiatedCV`, `m_creatingObjects` e o `instantiate()` do `update`;
   - saem `m_systems`, `addSystem`, `removeSystem` e `getSystemOfType` (D39).
3. **Deleção (D23, D25, D53, D57, D69):**
   - sai o `m_isDeleted`/`markAsDeleted` da `FilamentAsset3dInstance`; o flag é o do core;
   - o `destroyAsset` da factory deixa de marcar (quem marca é o flush);
   - o `finalizeDeletion` chama `destroyFilament3dAsset` e faz o **`erase` reativado** na Scene dona;
   - sai o flush de deleção de `FilamentScene::finishRender` e da `FilamentOverlayScene` (l.56).
4. **Câmera (D34):** saem `setCameraState`, `m_pendingCamera` e `takePendingCamera`.
5. **Configs (D38):** `IblConfig`, `DirectionalLightConfig` e `ViewportConfig` (§3.15). Saem `setIBL`, `addDirectionalLight` e `resize` do renderer.
6. **`HighlightSet` + wireframe (§3.13):** o wireframe reage aos ids e limpa via `markedForDeletion()`.
7. **Gizmo, parte de render (§3.10):**
   - a classe nova (`SceneScopeSystem` do renderer) com a cena de overlay, a view, o ciclo fora do frame e o `renderOverlay`;
   - uma função de criação da raiz e das peças, para a tarefa de setup do renderer (D66);
   - tire esses métodos da parte de lógica.
8. **`UISurface`, lado do renderer (§3.14):**
   - textura, quad, material e view;
   - `applyChanges` com troca de ponteiro + sujo;
   - um upload por frame com o descriptor que solta o frame;
   - desenho da UI depois da cena.

   O lado do CEF (OnPaint e double buffer) muda na Fase 6.
- **Aceite:** compila.

### Fase 4 — `ViewThread`, tradutor e binds
1. **`ViewThread : ManagedEngineThread`** (D47):
   - o `setup` faz o `SDLFilamentView::Init` (`SDL_Init` + janela) e publica `{handle nativo, largura, altura}` antes do `ready` (D70);
   - o `update` faz o laço de `SDL_PollEvent`;
   - o `cleanup` destrói a janela e chama `SDL_Quit`.
2. O sinal de saída para a main (`SDL_QUIT` / fechar a janela). O nome é mecânico (§2.8).
3. **`SdlInputTranslator`** (a partir do `sdlKeyToInputKey`); é o único lugar com tipos do SDL.
4. **Binds** (§3.12): `InputAction`, `InputBinding`, `InputContext`, `ActionState`, como `EngineThreadBounded` da `ViewThread`; o laço; a tabela de busca refeita no `applyChanges`.
   - As classes de evento de input (filhas de `EventType`) também.
   - Os nomes são mecânicos.
5. **Resize:** a `ViewThread` obtém a cópia do `ViewportConfig` **depois do start, sem esperar** (§3.3) e comita o resize da janela nela.
- **Aceite:** compila.

### Fase 5 — `SceneThread`
1. **`SceneThread : ManagedEngineThread`.** O `update(dt)` chama só `onFrameBegin`/`onFrameEnd` dos systems (D63, §3.8) e faz o `enqueueBatch` dos commits do update (D43).
2. **Navegação (§3.11):** os handlers de evento no lugar do `digestInputEvent(SDL_Event)`; o `dt` da thread no lugar do timer `static`; o commit da cópia da câmera.
3. **Seleção e picking (§3.9, D60):**
   - o handler registra o clique;
   - no `onFrameBegin`: fase larga (o lambda atual como predicado do `find`, capturas por valor) → espera do `future` → fase fina (a sobrecarga atual) sobre as cópias;
   - a seleção guarda as cópias (e as `CopyList` que as possuem);
   - o callback para o gizmo;
   - o ponto médio na raiz do gizmo;
   - o commit no `HighlightSet`;
   - soltar as cópias com `isDeleted()`.
4. **Gizmo, parte de lógica (§3.10):** a entrada pelos eventos dos binds (no lugar de `SDL_Event`); o trabalho sobre as cópias (raiz e peças, selecionados, câmera, tamanho do viewport); a ordem "gizmo antes da seleção"; os commits em lote.
5. **Funções das tarefas de setup da `SceneThread`** (para o configurer registrar na Fase 7): os finds com espera das cópias da câmera, do `ViewportConfig`, do `HighlightSet` e da raiz do gizmo (profunda), entregues aos systems.
- **Aceite:** compila.

### Fase 6 — `UIThread` + `UISurface` (lado da UI)
1. **Dividir o `CEF_Filament_UIRendererThreaded`** (§3.14):
   - `UIThread : UnmanagedEngineThread` com browser, client, `OnPaint`, `OnQuery`, `cef_events`, ponte JS, `sendInputEvent` e `processModifiers`;
   - a `m_cefThread` só com `CefInitialize`/`CefShutdown`;
   - a bombada por `CefPostDelayedTask(TID_UI)`, com o atraso como constante de ajuste (§2.8): `bindCurrent` na primeira; `flush` → `update` → reagenda.
2. **`ui_ready` → `runSetupTasks()`**, fora do flush (D65).
3. **`OnPaint`:** frame do pool → `shared_ptr<const Frame>` na cópia do `UISurface` → `commitAsync`. Saem `m_uploadBuffer`, `m_pixelBuffers`, os índices e o `m_swapMutex` (D45).
4. **`UIElement : EngineThreadBounded`** (dono: `UIThread`). Os painéis passam a ser donos dos filhos (`unique_ptr`). O registro `void*` não muda (O4).
5. **Botões:**
   - Carregar → import → `scene->create` (caller = `UIThread`);
   - Salvar → D59;
   - Deletar → só sai a linha do `getSystemOfType`; o TODO fica (D71).
6. **Input da UI:** o handler do evento bruto aplica a lógica do `sendInputEvent` na `TID_UI`.
- **Aceite:** compila.

### Fase 7 — Main lançadora + configurer
1. **A main** fica só com a sequência da §3.3 (D54):
   - `CefExecuteProcess` primeiro;
   - cria as threads;
   - configurer;
   - launch/waitReady na ordem;
   - start;
   - espera o sinal da `ViewThread`;
   - descida inversa.

   Saem o laço antigo, o picking inline, o `postCommand` do wireframe e o `sdlKeyToInputKey` (que foi para o tradutor).
2. **O configurer** passa a usar `addSystem` (renderer: wireframe e render do gizmo; `SceneThread`: gizmo, selector e navegação, na ordem de hoje) e `addSetupTask` (view, render, scene, ui), com os conteúdos da §3.3. O callback seleção → gizmo continua ligado aqui (§2.8).
3. Remova o que ficou sem uso do `SceneRenderer` antigo.
- **Aceite:** compila.

### Fase 8 — Verificação de acesso, documentação e memórias
1. **D58:** a macro `LITE_CHECK_ACCESS()` e o `checkAccess()`, só em Debug (`NDEBUG`), verificando afinidade **e** deleção, inclusive nas cópias. Chamadas nos acessores dos `EngineThreadBounded` (`Asset3dInstance`, câmera, configs, `HighlightSet`, `UISurface`, `UIElement`, binds). Leitura liberada para o `applyChanges` e a destruição (D40). `isDeleted()` nunca verifica (R4).
2. **Documentação do repositório:**
   - `CLAUDE.md`, cuidados 1–3: o `get` não bloqueia; os systems estão nas threads; não há `postCommand`;
   - `docs/ARCHITECTURE.md` §4 e §12;
   - `docs/core.md`;
   - `docs/rendering/filament.md`;
   - `docs/ui/cef.md`.
3. Copie este documento para `docs/architecture/threading/HANDOFF-FINAL-v2.md` (junto com o `DESVIOS.md`).
4. Atualize as memórias (Parte 7).
- **Aceite:** compila em Debug e em Release.

### Fase 9 — Validação em runtime (pelo Pedro)
- O Pedro roda o app e avalia o funcionamento. Comportamentos de referência (os de hoje, §1.1):
  - a cena carrega na subida;
  - a UI aparece; digitar no campo funciona; Carregar e Salvar funcionam; Deletar continua sem efeito;
  - navegação com o botão direito + mouse + W/A/S/D/Espaço/Ctrl esquerdo;
  - seleção com clique esquerdo; seleção múltipla com Shift esquerdo;
  - wireframe no selecionado;
  - gizmo: arrastar move, gira e escala, com vários objetos, sem "descolar" entre eles;
  - fechar a janela encerra tudo em ordem;
  - em Debug, nenhum assert dispara.
- **Você só corrige o que o Pedro pedir**, com o mesmo protocolo (§0.4).

---

# PARTE 6 — NÃO FAZER (adiado; cada item tem dono e momento)

Nenhum destes itens entra nesta refatoração, mesmo que pareça fácil.

| Id | Assunto |
|---|---|
| (A)/A11 | Separar lógica × proxy de render; posse dos objetos na `SceneThread`. |
| P0 | Travamentos alternativos. |
| P1 | Atualizações perdidas (máscara gerada automaticamente, reflexão, etc.). Por ora, "a última escrita vence". |
| P2 | Comando Out escolhendo a coleção. |
| P3 | Latência do find. |
| P4 | `move_only_function` (C++23). |
| P5 | Deleção de um subnó que não é raiz. |
| P6 | `step()` como entrada única. |
| P7 | Orquestrador. |
| P8 | IBL assíncrono. |
| P9 | Impedir que uma cópia passe para uma terceira thread. |
| P10 | Solução elegante para o overlay no find. |
| P11 | Separar view × input (a `ViewThread` faz os dois por ora). |
| P12 | Acumulação de eventos. |
| P13 | Fila lock-free. |
| P14 | Interpolação no renderer. |
| P15 | Foco da UI (consumo de eventos). |
| P16 | Ciclo de vida genérico, sem depender de Filament, SDL e CEF (dependências declaradas). |
| P17 | `TransformManager` próprio em SoA, como fonte da verdade. |
| P18 | Recalcular o mundo a partir do local e dos ancestrais, sem o retrato `parentWorld`. |
| P19 | Registro de cópias por thread de destino; reaproveitar a cópia do pai. |
| P20 | Fluxo do botão "Deletar" pela UI. |
| P21 | Quais métodos da Scene podem ser chamados de outras threads (a regra "só create/find/destroy"). |
| P22 | `Asset3dDataManager` (pool SoA de dados de asset), no lugar da cópia dos arrays (D56). |
| 3.9 | Esperas dentro do flush (o Pedro: "pensarei depois"). |
| — | O3 (`Node::addChild` cru), O4 (registro `void*` da UI), O5 (`new` sem dono no `main.cpp`). |
| — | Assimp fora da thread de UI. |
| — | Uniformização total dos hooks (D36). |

---

# PARTE 7 — ORDENS DE MEMÓRIA (obrigatório)

Use o diretório de memória do Claude Code do projeto: `~/.claude/projects/<pasta do projeto>/memory/`. **Localize a pasta existente**, que já contém `threading-and-data-races.md` e `perf-architecture-backlog.md`; não adivinhe o nome. **Grave antes da Fase 1** e atualize conforme indicado.

1. **`threading-engine-thread-architecture.md`:** um resumo da Parte 3 + uma referência a `docs/architecture/threading/HANDOFF-FINAL-v2.md`. Se já existir, com base na v1, **substitua** (a v1 está errada nos itens do Apêndice A).
2. **`threading-pending-decisions.md`:** os itens da Parte 6 (P0–P22 e o 3.9), **preservando os ids**. Para P16–P19, copie os textos completos do `MEMORIA-adendo-R22-R29.md` (que acompanha este documento). Para P20–P22, use os textos abaixo.
3. **`threading-implementation-progress.md`:** a fase atual, as entradas do `DESVIOS.md` (divergências, INDEFINIDOS, IMPEDIMENTOS) e as constantes de ajuste criadas. Atualize **a cada fase**.
4. **`threading-pedro-rules.md`:** as regras da §0.1, com as palavras do Pedro. Elas valem para qualquer agente em qualquer sessão futura deste projeto.
5. **P20 (texto obrigatório):**
   > **P20 — Fluxo "Deletar" pela UI. DEPOIS.** O botão Deletar é um TODO vazio. A UI (`UIThread`) não tem a seleção, que mora na `SceneThread` (cópias). O Pedro: "prefiro ter o resto pronto e rodando antes". **Sugestão do agente da nuvem (não é decisão):** o botão faz `invoke` de um evento "deletar seleção" para a `SceneThread`, que chama `destroy()` nas cópias selecionadas (o flag local é ligado na hora; o flush do renderer marca a subárvore; o flush seguinte destrói). A mecânica de deleção (duas passadas, `erase`, subárvore, flag compartilhado D57) já está implementada.
6. **P21 (texto obrigatório):**
   > **P21 — Quais métodos da Scene podem ser chamados de outras threads. ANALISAR.** `create`, `find` e `destroy` podem ser chamados de fora, porque só enfileiram comandos e não leem o estado da Scene; isso decorre de decisões do Pedro (find "do lado de fora"; create e destroy como comandos). A regra restritiva "**só** esses" **não** foi decidida: o Pedro "tende a concordar, mas precisa analisar melhor". Alternativas citadas: expor essa API num objeto à parte da Scene; ou passar sempre pela `EngineThread` dona.
7. **P22 (texto obrigatório; arquivo `asset3d-data-manager.md`, cujo caminho completo vai no TODO da D56):**
   > **P22 — Asset3dDataManager. FAZER DEPOIS** (pedido do Pedro, 2026-11-15).
   > - **Contexto (D56):** hoje a cópia de um mesh copia os arrays de geometria do original (`cpuPositions`, `cpuNormals`, `cpuIndices`, bounds). Não é ótimo: cada cópia duplica a geometria inteira (o picking e o Salvar copiam MBs), mas resolve e facilita a solução definitiva.
   > - **Solução definitiva pensada pelo Pedro:** um **Asset3dDataManager**, um **pool gigante de dados de asset em estrutura SoA**, parecido com o futuro TransformManager (P17), que é a fonte da verdade dos dados de geometria.
   > - **A pensar:** como ele lida com o **I/O** (leitura e gravação: importação, Salvar, carregar a cena), entre outros aspectos.
   > - **No código:** o TODO acima da cópia dos arrays (`FilamentMeshAsset3dInstance::copy`) aponta para esta memória.
8. Uma linha para cada arquivo no `MEMORY.md`.

---

# PARTE 8 — RISCOS E CHECKLIST

**Riscos**
1. **Decidir por conta própria.** É o risco nº 1 deste trabalho, na visão do Pedro. Na dúvida, §0.4: INDEFINIDO ou IMPEDIMENTO, nunca uma escolha.
2. **Afinidade da Filament:** inclui getters (ler o `TransformManager` de fora também é corrida) e setters escondidos (`setVisible` → `setLayerMask`; câmera → `lookAt`/`setProjection`). Numa cópia, nada disso pode ser chamado (R19).
3. **Janela × swapchain:** a janela existe antes do renderer e morre depois dele.
4. **CEF:**
   - `CefExecuteProcess` primeiro;
   - os callbacks chegam na `TID_UI`;
   - o `CefShutdown` roda na thread do `CefInitialize`;
   - `addElement` só depois do `ui_ready`.
5. **`PixelBufferDescriptor`:** o buffer precisa viver até o callback.
6. **Deadlocks da subida:**
   - a `ViewThread` não espera o renderer no setup (§3.3);
   - o renderer nunca espera ninguém;
   - o laço de pré-início do renderer faz flush (D67).
7. **Espera dentro do flush:** não introduza (o tema 3.9 está em aberto).
8. **Lote esquecido:** objetos "descolados" num frame (D43).
9. **Peças do gizmo criadas tarde:** elas precisam vir do setup do renderer (D66).
10. **TODO da D56 sem o caminho da memória P22:** o Pedro pediu explicitamente o endereço no comentário.
11. **Ordem dos hooks do renderer alterada:** precisa ser idêntica à de hoje (§3.8).

**Checklist final**
- [ ] Fases 1–8 concluídas, cada uma compilando e revisada pelo Pedro; Fase 9 validada por ele em runtime.
- [ ] Nenhuma decisão tomada por você; todos os INDEFINIDOS e IMPEDIMENTOS registrados no `DESVIOS.md` e relatados.
- [ ] Nenhuma chamada da Filament fora da render thread; nenhum assert disparado em Debug.
- [ ] A main só lança, espera e desce.
- [ ] `erase` reativado; deleção em duas passadas funcionando (a mecânica; o botão Deletar continua TODO).
- [ ] `UISurface` no lugar do double buffer; `m_uploadBuffer` removido.
- [ ] Binds padrão reproduzindo a navegação, a seleção e o gizmo de hoje.
- [ ] TODO da D56 com o caminho da memória P22.
- [ ] Memórias gravadas (Parte 7), `DESVIOS.md` atualizado, docs do repositório atualizados.

---

# APÊNDICE A — O que mudou em relação à v1 (HANDOFF-FINAL.md de 2026-11-15)

> Para o Pedro conferir e para você, se já leu a v1. **Tudo o que a v1 dizia e este documento não repete não vale.**

**Removido (eram decisões do agente da nuvem, não do Pedro):**
1. A seção "**Decisões adotadas no fechamento (defaults que o Pedro deixou seguir)**" inteira. D56–D64 foram reescritas com as respostas do Pedro (R27–R29, §2.4).
2. **`MeshCpuData`** (geometria compartilhada por `shared_ptr<const ...>`) → a cópia **copia os arrays**, com TODO apontando para a P22 (D56).
3. **Classe `EngineSystem`** → não existe; `addSystem` recebe o `SceneScopeSystem` que já existe; a base não chama hooks (D63).
4. **Andaime de transição** (produtor externo −1; handlers apontando provisoriamente para a render thread; canal interno de comandos) → sem andaimes; o app pode quebrar entre as fases (D64).
5. **Validação em runtime a cada fase** → entre as fases, só compilar e o Pedro revisar o código; runtime só no fim (D64, Fase 9).
6. **Protocolo de decisão por prioridades** (§0.3 da v1, que mandava você escolher sozinho) → substituído pela §0.4: divergência / INDEFINIDO / IMPEDIMENTO, sem escolha sua.
7. **Picking com o raio inteiro no predicado** → fase larga (o lambda atual) no predicado + fase fina nas cópias, na `SceneThread` (D60 b).
8. **D58 "deleção só nos originais"** → a verificação de deleção vale também nas cópias (o Pedro aceitou o falso positivo).
9. **Nomes de ações de input inventados** (`NavLookHold`, `NavLook`, `NavMove*`, `Select`, `SelectAdditive`, `GizmoDrag`, `UiRawInput`) → os binds são descritos pelas teclas de hoje; os nomes são mecânicos.
10. **Nomes de systems inventados** (`NavigationSystem`, `SelectionSystem`, `GizmoLogicSystem`, `GizmoOverlayRenderSystem`) → os systems existentes mantêm o nome; só a parte de render do gizmo é uma classe nova, de nome mecânico.
11. **Intervalo da bombada da UI "~2–5 ms"** → constante de ajuste não decidida, marcada no código e no relatório.
12. **`SDL_WaitEventTimeout` na `ViewThread`** → a `ViewThread` usa o laço gerenciado comum (sleep de 1 ms) e o `SDL_PollEvent`, como hoje.
13. **`waitQuitRequested()`** como nome → o nome é mecânico; o comportamento (a main espera o sinal de saída da `ViewThread`) é o da D54.
14. **"A cópia do `UISurface` é obtida na primeira bombada"** → é obtida nas tarefas de setup da UI, no `ui_ready` (D49 + D65).
15. **"O registro do renderer de UI guarda ids (O4)"** → o registro `void*` não muda; só os painéis passam a ser donos dos filhos.
16. **R12 ("nunca esperar dentro do flush...")** → removida: nunca foi aprovada. O tema 3.9 fica em aberto, e o plano não introduz esperas no flush.
17. **D68 como decisão provisória "só create/find/destroy"** → a permissão desses três decorre das decisões do Pedro; a restrição "só esses" é o P21, indefinido.
18. **`finalizeDeletion` como passo extra no `stop()`** → o `stop()` segue a D54 (5 passos).
19. **"Instanciando direto" na carga da cena do setup** → na dona, o `create` também é comando; a cena é instanciada no primeiro flush do pré-início.

**Acrescentado:**
- A §0.1 com as regras do Pedro, valendo também para você.
- D72 (Fase 0 aprovada, concluída).
- As tarefas de setup da `ViewThread` criam os binds (D49 + D47); a restrição de deadlock da `ViewThread` (§3.3).
- O picking roda no `onFrameBegin` do selector e espera o `future` ali, fora do flush (§3.9). Isso **não** decide o 3.9: só evita depender dele.
- A busca de objetos fora de Scene com `FindCommand` sem filtro (§3.7).
- A memória P22 e a ordem de gravá-la antes da Fase 1; a memória com as regras do Pedro.
- As fases reorganizadas sem andaimes: núcleo → objetos → renderer → view → scene → UI → main → verificação/docs → validação em runtime.
