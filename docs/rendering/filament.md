# LiteEngine — Módulo de Renderização: Filament

> Parte da [documentação de arquitetura](../ARCHITECTURE.md). Interfaces do core: [core.md](../core.md).

Implementação concreta de renderização usando **Google Filament** (backend Vulkan com fallback OpenGL). Código em `filament/**` (fontes) e `include/filament/**` (headers). Tudo no namespace `lite`, exceto `FilamentScene` e `FilamentUtils` (namespace global).

## 1. Mapa de implementação — interface do core → classe Filament

Esta tabela é o contrato do módulo. Toda classe daqui ou **implementa uma interface do core** ou é **facade/amarração** sem contraparte abstrata:

| Interface / template do core | Implementação Filament | Concept satisfeito | Arquivos |
|---|---|---|---|
| `lite::Asset3dTransform` | `lite::FilamentAsset3dTransform` | `TransformConcept` | `include/filament/data/assets/FilamentAsset3dTransform.h` + `filament/data/assets/FilamentAsset3dTransform.cpp` |
| `lite::Asset3dInstance<T>` | `lite::FilamentAsset3dInstance` | `Asset3dConcept` | `include/filament/data/assets/FilamentAsset3dInstance.h` + `filament/assets/instanceFactory/FilamentAsset3dInstance.cpp` |
| `lite::MeshAsset3dInstance<T>` | `lite::FilamentMeshAsset3dInstance` | `MeshAsset3dConcept` | `include/filament/data/assets/FilamentMeshAsset3dInstance.h` + `filament/assets/instanceFactory/FilamentMeshAsset3dInstance.cpp` |
| `lite::CameraAsset3dInstance<T>` | `lite::FilamentCameraAsset3dInstance` | (via `Asset3dConcept`) | `include/filament/data/assets/FilamentCameraAsset3dInstance.h` + `filament/data/assets/FilamentCameraAsset3dInstance.cpp` |
| `lite::Asset3dInstanceFactory<A,T>` | `lite::FilamentInstanceFactory` | `Asset3dInstanceFactoryConcept` | `include/filament/assets/instanceFactory/FilamentInstanceFactory.h` + `filament/assets/instanceFactory/FilamentInstanceFactory.cpp` |
| `lite::Scene<A,T,F,U>` | `FilamentScene` (classe de **amarração**) | — | `include/filament/scene/FilamentScene.h` (header-only) |
| `FilamentScene` (cena de overlay) | `FilamentOverlayScene` (não abre frame nem se desenha) | — | `include/filament/scene/FilamentOverlayScene.h` (header-only) |
| `lite::IBL` | `lite::FilamentIBL` | — | `include/filament/lightning/FilamentIBL.h` + `filament/lightning/FilamentIBL.cpp` |
| `lite::WireframeSystem<M>` (→ `SceneScopeSystem`) | `lite::FilamentWireframeSystem` | consome `MeshAsset3dConcept` | `include/filament/editor/FilamentWireframeSystem.h` + `filament/editor/FilamentWireframeSystem.cpp` |
| `lite::ObjectSelectorSystem<S,T>` (→ `SceneScopeSystem`) | `lite::FilamentObjectSelectorSystem` (só fixa `<FilamentScene, FilamentAsset3dTransform>`) | — | `include/filament/editor/FilamentObjectSelectorSystem.h` (header-only) |
| `lite::GizmoSystem<S,T>` (→ `SceneScopeSystem`) | `lite::FilamentGizmoSystem` (fixa `<FilamentOverlayScene, FilamentAsset3dTransform>`) | — | `include/filament/editor/FilamentGizmoSystem.h` + `filament/editor/FilamentGizmoSystem.cpp` |
| `lite::TransformUtils<T>::build()` (especialização) | `TransformUtils<FilamentAsset3dTransform>::build()` | — | `filament/utils/FilamentTransformUtils.cpp` |
| `lite::SceneRenderer<S>` (→ `ManagedEngineThread`) | `lite::FilamentSceneRenderer` (= `SceneRenderer<FilamentScene>`) | consome `SceneConcept` | `include/filament/scene/FilamentSceneRenderer.h` + `filament/scene/FilamentSceneRenderer.cpp` |
| `lite::ViewportConfig` (→ `EngineThreadBounded`) | `lite::FilamentViewportConfig` (aplica viewport + projeção) | — | `include/filament/scene/config/FilamentViewportConfig.h` + `filament/scene/config/FilamentViewportConfig.cpp` |
| — (objetos do renderer, → `EngineThreadBounded`) | `lite::IblConfig`, `lite::DirectionalLightConfig` (o `setIBL` e o `addDirectionalLight` de antes) | — | `include/filament/scene/config/` + `filament/scene/config/` |
| — (superfície da UI, → `EngineThreadBounded`) | `lite::UISurface` (textura, quad, material e view da UI) | — | `include/filament/ui/UISurface.h` + `filament/ui/UISurface.cpp` |
| — (transform das cópias) | `lite::TransientTransform` (nunca toca o `TransformManager`) | — | `include/filament/data/assets/TransientTransform.h` (header-only) |
| — (tradução de input) | `lite::SdlInputTranslator` (o único lugar com tipos do SDL) | — | `include/filament/view/SDL/SdlInputTranslator.h` + `filament/view/SDL/SdlInputTranslator.cpp` |
| `lite::MPBRLitMaterialInstance` (→ `MaterialInstance`) | `lite::FilamentMPBRLitMaterialInstance` | — | `include/filament/data/assets/FilamentMPBRLitMaterialInstance.h` + `filament/data/assets/FilamentMPBRLitMaterialInstance.cpp` |
| `lite::View` | `lite::SDLFilamentView` | — | `include/filament/view/SDL/SDLFilamentView.h` (header-only) |
| `lite::EditorSceneConfigurer<7>` (→ `SceneConfigurer<S>`) | `lite::FilamentEditorSceneConfigurer` | — | `include/filament/editor/FilamentEditorSceneConfigurer.h` (header-only) |
| `lite::SceneDTOMapper<A,T,F,U>` | `FilamentSceneDTOMapper` — **stub quebrado, fora do build** | — | `filament/data/assets/IO/FilamentSceneDTOMapper.cpp` |
| — (utilitário global) | `FilamentUtils` | — | `include/filament/utils/FilamentUtils.h` + `filament/utils/FilamentUtils.cpp` |

Em todo o módulo, a fronteira de tipos é: **GLM na assinatura (lado core), tipos `filament::math` só internamente** — conversões `toFilament()` privadas no factory.

## 2. `FilamentSceneRenderer` — implementa `lite::SceneRenderer<FilamentScene>`

É a implementação Filament do facade abstrato **`lite::SceneRenderer<SceneType>`** ([core.md §4.9](../core.md)) e, desde 2026-11, a **render thread** do modelo de threads donas ([ARCHITECTURE.md §4](../ARCHITECTURE.md)): uma `ManagedEngineThread`. É dona do `filament::Engine`, da swapchain, da `FilamentScene` e dos objetos dela, da cena de overlay (e das peças do gizmo), da câmera e dos **objetos do renderer** (configs, `HighlightSet`, `UISurface`). Todo trabalho de GPU acontece aqui; **não existe `postCommand`**.

**Divisão de responsabilidades com a base**: a base fornece a thread, o laço (`flush` → `update` → 1 ms), o handshake `launch/waitReady/start/stop` e os comandos; esta classe fornece as fases virtuais — todas executando na render thread:

| Fase | Implementação Filament |
|---|---|
| `setup() → bool` | engine (VULKAN→OPENGL fallback) + `FilamentUtils::setEngine`; swapchain no **handle nativo publicado pela `ViewThread`** (DV-48); `FilamentScene` (factory + a UI emprestada); câmera; view (viewport e projeção 45°, near 0.1, far 2000, com o tamanho da `ViewThread`); a cena de overlay e a view dela. `false` em falha → a base pula direto para `cleanup()` |
| tarefas de setup (do configurer) | carregar o `default_scene.le`; criar `IblConfig`, `DirectionalLightConfig`, `ViewportConfig`, `HighlightSet` e `UISurface`; completar o wireframe (DV-49) |
| `update(dt)` | o frame: os 6 hooks dos systems da thread intercalados com as fases da Scene, o render do overlay e o da UI (ordem em [core.md §4.9](../core.md)) |
| `finalizeDeletion(ids)` | passo 2 do flush: cada id marcado no flush anterior vai para a Scene dona (`getOwnerScene()`), que libera a GPU e faz o `erase` (D69) |
| `cleanup()` | `destroySystems()` (o wireframe morre aqui, antes do Engine); os objetos do renderer; a cena de overlay, a view e a `filament::Scene` dela; a scene, a câmera, o renderer, a view, a `filament::Scene` e a swapchain; o engine; zera `FilamentUtils`. Tolerante a setup parcial. O `stop()` da UI saiu daqui: a descida é da `main` (DV-54) |

**Por que a thread affinity manda no desenho**: o Filament exige que toda chamada ao `filament::Engine` venha da thread que o criou. Logo o engine é criado *dentro* de `setup()` (render thread), e o que precisa de GPU fica em objetos do renderer, alterados por cópia + commit: o `applyChanges` deles roda no flush, na render thread.

**Contrato de construção/destruição** (imposto pela base, ver comentário `THREADING` em `SceneRenderer.h`): o construtor **não** lança a thread — quem chama `launch()` é a `main` — e o destrutor chama `stop()` (o join precisa completar antes da parte derivada ser destruída).

### Ciclo de vida

```cpp
ViewThread viewThread(std::make_unique<SDLFilamentView>(w, h));  // a janela nasce no setup DELA
auto ui = std::make_unique<CEF_Filament_UIRendererThreaded>(w, h);
FilamentSceneRenderer renderer(&viewThread, ui.get());           // não lança
// ... configurer->configure(...): addSystem / addSetupTask, com nenhuma thread ativa ...
viewThread.launch(); viewThread.waitReady();   // handle nativo + tamanho REAL publicados
renderer.launch();   renderer.waitReady();     // setup + tarefas de setup; o pré-início já faz flush
// ... SceneThread e UI sobem; depois start() em view, render e scene ...
renderer.stop();     // na descida, depois da UI e da SceneThread: flush final, cleanup na render thread
```

Nota: a UI chega **emprestada** no construtor (a dona é a `main`, DV-44), e a `FilamentScene` também a recebe assim. Os recursos GPU da UI são do `UISurface`, criado pela tarefa de setup ([ui/cef.md §4](../ui/cef.md)).

### API pública

| Método | Mecanismo |
|---|---|
| `launch()` / `waitReady()` / `start()` / `stop()` | herdados da `ManagedEngineThread` |
| `getScene() → FilamentScene*` | herdado da base; ponteiro estável depois do `waitReady()` (nulo se o setup falhou) |
| `getOverlayScene() → FilamentOverlayScene*` | a cena de overlay genérica (DV-30); o gizmo cria e busca nela por comando (`create`/`find`) |
| `createIblConfig` / `createDirectionalLightConfig` / `createViewportConfig` / `createHighlightSet` / `createUISurface` | criam os originais (o renderer é o dono e os destrói no `cleanup`). **Só na render thread**: são chamados pelas tarefas de setup |
| comandos da `EngineThread` (`enqueue`, `invoke`...) | qualquer `EngineThread` pode mandar; os finds de outras threads trazem cópias dos objetos daqui |

Saíram (D34, D38, DV-54): `setCameraState`, `postCommand`, `getCurrentCamera`, `setIBL`, `addDirectionalLight` e `resize`.

### Objetos do renderer (2026-11)

Originais do renderer, criados na tarefa de setup dele; as outras threads os alteram por cópia + commit, e o `applyChanges` de cada um reproduz o que o método antigo fazia (D38), comparando antes (D37):
- **`IblConfig`** (caminho + intensidade): recarrega o `FilamentIBL` quando o caminho muda e ajusta a intensidade (o `setIBL` de antes).
- **`DirectionalLightConfig`** (cor, intensidade, direção, sombras): cria a luz `SUN` e atualiza cada valor (o `addDirectionalLight`).
- **`FilamentViewportConfig`** (deriva do `ViewportConfig` do core): aplica o viewport da view e a projeção da câmera (o `resize`). O valor inicial é o tamanho publicado pela `ViewThread`, que comita o resize da janela numa cópia; o selector e o gizmo leem o tamanho de cópias próprias.
- **`HighlightSet`** (core): os ids destacados; a seleção escreve na cópia e comita, e o wireframe reage (§8).
- **`UISurface`**: textura, quad, material e view da UI. O `applyChanges` troca o ponteiro do frame e marca sujo; o `update` faz **um** upload por frame (o callback do descriptor solta o frame) e desenha a UI por cima da cena. A cópia, da UI, só carrega o ponteiro do frame ([ui/cef.md §4](../ui/cef.md)).

## 3. `FilamentScene` — amarração `Scene` + Filament

`include/filament/scene/FilamentScene.h` (header-only). É a **instanciação concreta única** do template `Scene` do core:

```cpp
class FilamentScene : public lite::Scene<
    lite::FilamentAsset3dInstance,          // Asset3dConcept
    lite::FilamentAsset3dTransform,         // TransformConcept
    lite::FilamentInstanceFactory,          // Asset3dInstanceFactoryConcept
    lite::CEF_Filament_UIRendererThreaded>  // UIRendererConcept
```

Guarda ponteiros crus (não-donos — o dono é o `FilamentSceneRenderer`) para `filament::Renderer/Scene/View/SwapChain` e implementa as **fases de render** da `Scene`, que o `update` do renderer chama (2026-11):

| Fase do core | Implementação |
|---|---|
| `prepareRender()` | `renderer->beginFrame(swapChain)` (retorno `false` pula o frame — comportamento previsto pelo core) |
| `renderScene()` | `renderer->render(view)` (a view 3D) |
| `finishRender()` | `renderer->endFrame()` |

Saíram em 2026-11: o `renderUI()` (a UI é desenhada pelo `UISurface`, chamado pelo renderer) e o flush de deleções do `finishRender()` (a deleção é do flush da thread, §6). A thread dona da Scene é o renderer (D68), e a UI chega emprestada.

Acessores Filament-specific (`getFilamentRenderer/Scene/View`) existem para os pontos ainda não abstraídos (ex.: o wireframe recebe a `filament::Scene` na tarefa de setup do renderer). Nota: este header inclui `CEF_Filament_UIRendererThreaded.h`, criando a única dependência rendering→UI do módulo — é a classe de amarração, não o padrão a seguir.

## 4. `FilamentAsset3dTransform` — implementa `Asset3dTransform`

**Facade puro sobre `filament::TransformManager`** (comentário no código). Não guarda estado de transform próprio: cada get/set lê/escreve a matriz local da entity no TransformManager, decompondo/recompondo position/rotation/scale (método privado `modifyComponent`).

- Construtor: `(TransformManager&, optional<Entity>)` — pode nascer **sem entity**; `of(entity)` liga depois (padrão usado pelo factory: o transform raiz é construído pela main via `TransformUtils::build()` sem entity, e o factory chama `of(rootEntity)` na instanciação).
- `getWorldMatrix()` percorre os pais no TransformManager.
- **Armadilha**: qualquer operação sem entity ligada lança `const char*` (`assertEntity`) — não é `std::exception`.

Contrato implementado (tudo de `Asset3dTransform`): `setPosition/getPosition`, `setRotation/getRotation` (quat), `setScale/getScale`, `setLocalMatrix/getLocalMatrix/getWorldMatrix` (herda os Euler default da base). Desde 2026-07-25 os acessores de componente (`setPosition/getPosition/setRotation/getRotation/setScale/getScale` + os Euler) recebem um flag `bool isWorldSpace = false` (default = local, preserva os chamadores antigos), e a impl concreta ganhou `setWorldMatrix(mat4)` — ambos **em implementação (WIP)**, ver §4.3.

### 4.1 Propagação: mexer num nó move a subárvore inteira

Este é o comportamento mais importante do transform e **não está implementado em nenhuma linha de código `lite`** — é herdado do `filament::TransformManager`, que mantém a hierarquia de entities e calcula o world transform subindo a cadeia de pais.

**Como a hierarquia nasce.** O `FilamentInstanceFactory` cria cada entity já apontando para o pai:

```cpp
// raiz do asset: sem pai
transformManager.create(rootEntity);
// cada nó filho (mesh ou intermediário): com o instance do pai + transform local
auto parentTransformInstance = transformManager.getInstance(parentEntity);
transformManager.create(meshEntity, parentTransformInstance, toFilament(mesh.localTransform));
```

Ou seja, a árvore de `Asset3dInstance` (lado `lite`) e a árvore de transforms (lado Filament) são **espelhadas**, montadas no mesmo percurso do `processNode`. Fora do factory, o mesmo efeito se obtém com `TransformManager::setParent(childInstance, parentInstance)` — é assim que o `GizmoSystem` prende as 9 peças ao root do gizmo, já que cada peça é uma raiz separada na cena de overlay.

**O que acontece ao escrever.** `setPosition/setRotation/setScale/setLocalMatrix` escrevem **só a matriz local daquele nó** (`TransformManager::setTransform`). Nenhum filho é tocado, nenhum valor é recalculado na hora. A propagação é *lazy* e acontece na leitura: `getWorldMatrix()` chama `TransformManager::getWorldTransform(instance)`, que compõe a cadeia `raiz → … → nó`. Consequências práticas:

- mover a raiz de um asset **move todos os meshes descendentes** — inclusive os que já foram instanciados, sem nenhum trabalho extra;
- mover um nó intermediário move só a subárvore dele; os irmãos ficam parados;
- a escala e a rotação também compõem — escalar a raiz escala as posições dos filhos (é o mecanismo que o gizmo usará para escala constante em tela, mexendo só no root);
- não há evento/callback de "meu pai mudou": quem depende de world (picking via `getWorldMatrix`, bounds agregados, wireframe) simplesmente lê de novo no frame seguinte e enxerga o valor novo;
- **quem cacheia world precisa invalidar por conta própria.** O `FilamentWireframeSystem` copia o world transform do mesh para a entity do wireframe a cada frame (`update()` no hook `preRenderScene`) exatamente por isso.

**Bounding boxes não são afetados**: `getBoundingBox()` do mesh é em **espaço local** (cache lazy sobre as posições CPU), então mover/rotacionar/escalar não invalida nada — o picking transforma o raio para o espaço local do mesh usando `inverse(getWorldMatrix())` a cada consulta.

### 4.2 Armadilhas de `modifyComponent` (decompose/recompose)

`setPosition`, `setRotation` e `setScale` não escrevem "só aquele componente": os três passam por `modifyComponent`, que **lê a matriz local, decompõe, troca o componente pedido e recompõe** — e **só grava se o decompose suceder**:

```cpp
if (glm::decompose(current, scale, rotation, position, skew, perspective)) {
    if (newPosition) position = *newPosition;   // (idem rotation/scale)
    glm::mat4 result = glm::translate(I, position) * glm::mat4_cast(rotation) * glm::scale(I, scale);
    setLocalMatrix(result);
}   // decompose falha (matriz singular) → não escreve nada, mantém o transform anterior
```

O guard `if (glm::decompose(...))` foi adicionado depois de um bug real: sem ele, quando o decompose **falhava** (matriz (quase) singular — ex.: escala ~0), `position`/`rotation` ficavam com **lixo de stack (`0xCCCCCCCC`)** e eram gravados, corrompendo o transform (o gizmo, ao aplicar escalas pequenas, entrava em cascata até o Filament abortar). **Atenção**: os getters `getScale()`/`getRotation()` ainda ignoram o retorno do decompose (mesmo risco, não corrigido).

Duas consequências que persistem mesmo quando o decompose sucede:

- **Perda de informação**: `skew` e `perspective` saem da decomposição e **são descartados** na recomposição. Uma matriz importada com shear (cisalhamento) perde o shear no primeiro `setPosition` — mesmo que a intenção fosse só transladar.
- **Ordem imposta**: o resultado é sempre `T * R * S`. Se a matriz original tinha outra ordem de composição (ex.: escala aplicada depois da rotação), ela é normalizada silenciosamente para essa forma.

Quem precisa preservar a matriz exata (ou evitar o decompose de vez) deve usar `setLocalMatrix()` com a matriz montada pelo chamador, que escreve direto no TransformManager. É o que o gizmo faz para a escala do seu root (`setLocalMatrix(glm::scale(I, escala))`), fugindo do decompose por completo.

### 4.3 Local × world: só a raiz pode tratar os dois como iguais

Historicamente todos os setters eram **locais** (relativos ao pai): `getPosition()` devolve `m[3]` da **matriz local** e o único acesso a world era `getWorldMatrix()`. Isso incomoda em **sub-nós** (o que o picking devolve), onde local ≠ world:

- **Raiz de asset** (criada com `transformManager.create(rootEntity)`, sem pai): local == world. Escrever `setPosition(p)` põe o nó em `p` no mundo.
- **Sub-nó** (mesh ou intermediário): local ≠ world. O caso concreto que expôs a lacuna é o **posicionamento do gizmo**: `ObjectSelectorSystem::getSelectionMedianPoint()` somava `getPosition()` (local) dos selecionados, então o gizmo ficava preso em 0,0,0 mesmo com o objeto já deslocado. Hoje ele lê em world (`getPosition(true)`) e delega a média a `MathUtils::centroid` ([core.md §4.17](../core.md)); o gizmo usa o mesmo cálculo para congelar o pivô do drag, e escreve o resultado por `setWorldMatrix` — que desde 2026-09-20 é parte do contrato base e, aqui, cai na conversão world→local descrita abaixo.

**A Filament não tem setter em world.** `TransformManager::setTransform` grava **sempre** a matriz local (relativa ao pai); o world (`getWorldTransform`) é derivado/somente-leitura. Logo, escrever em world **obriga a converter para local** e gravar via `setTransform`:

```cpp
// local = inverse(parentWorld) · world
utils::Entity parent = transformManager.getParent(instance);   // null entity se raiz
if (!parent.isNull()) {
    const glm::mat4 parentWorld = /* getWorldTransform(getInstance(parent)) → glm via memcpy */;
    local = glm::inverse(parentWorld) * world;
}                                                              // raiz: local == world
```

**Contrato novo (decisão de 2026-07-25, WIP).** Em vez de métodos world separados, os acessores de componente do contrato base ganharam um flag `bool isWorldSpace = false` (default = local), e a impl concreta `FilamentAsset3dTransform` ganhou `setWorldMatrix(mat4)` (só no concreto; header tem TODO `FAZER VIRTUAL NO PAI?` para promover à base). A ideia é `setPosition(p, /*isWorldSpace=*/true)` posicionar em mundo sem o chamador fazer a conversão à mão.

> ⚠️ **Estado em 2026-07-25 — em implementação, NÃO funcional ainda:**
> 1. `setWorldMatrix` está idêntico ao `setLocalMatrix` (memcpy + `setTransform`, **sem a conversão** acima);
> 2. `modifyComponent` ganhou o param `isWorldSpace` mas tem um `if(isWorldSpace)` **sem corpo** — o `setLocalMatrix(result)` roda sempre e, com `isWorldSpace==true`, grava em local uma matriz recomposta em mundo;
> 3. `setPosition/setRotation/setScale` **não repassam** o flag ao `modifyComponent` (e, como o 4º param não tem default, **não compila** como está).

Enquanto o flag não fecha, o contorno no chamador continua sendo levar o `delta` (calculado em world) para o espaço do pai antes de escrever:

```cpp
const glm::mat4 parentWorld = node->parent->getWorldMatrix();
const glm::vec3 deltaLocal  = glm::vec3(glm::inverse(parentWorld) * glm::vec4(delta, 0.0f));
node->getTransform()->setPosition(node->getTransform()->getPosition() + deltaLocal);
```

(`vec4(delta, 0)` porque é direção, não ponto.) **Ponto de design em aberto:** `setScale`/rotação em world são mal definidos sob escala não-uniforme/rotação nos ancestrais — talvez só posição (e rotação) valham a pena.

### 4.4 Aplicar rotação: o quatérnion tem que ser unitário

`setRotation(quat)` espera um quatérnion **unitário** (`|q| = 1`). Um quatérnion não unitário **vaza escala**: `glm::mat4_cast` não normaliza, então gera a rotação **multiplicada por `|q|²`** — o `modifyComponent` recompõe `T·R·S` com essa matriz e o objeto aparece escalado (estica/some), dando a falsa impressão de que `setRotation` mexeu na escala.

**Erro comum a evitar:** tratar o quatérnion como Euler e somar ângulos aos componentes (`q.x += θ`). Os componentes de `q` são `eixo·sin(θ/2)`, não ângulos por eixo — somar quebra a norma.

**Forma correta** — montar o delta com `angleAxis` (já unitário) e compor por multiplicação:

```cpp
glm::quat delta   = glm::angleAxis(glm::radians(anguloEmGraus), eixoUnitario); // angleAxis usa RADIANOS
glm::quat rotated = delta * transform->getRotation(true);   // delta * inicial = gira em world
transform->setRotation(rotated, true);
```

Ordem da multiplicação: `delta * inicial` aplica o giro no **espaço de mundo**; `inicial * delta`, no espaço **local** do objeto.

## 5. Instâncias — `FilamentAsset3dInstance` / `FilamentMeshAsset3dInstance` / `FilamentCameraAsset3dInstance`

### `FilamentAsset3dInstance` — implementa `Asset3dInstance<FilamentAsset3dTransform>`
Nó raiz ou intermediário. Além do contrato do core:
- `getEntity()` — a `utils::Entity` do nó (base da hierarquia de transform no TransformManager);
- `materialInstances : vector<filament::MaterialInstance*>` — instâncias de material **compartilhadas pela árvore**; a raiz é dona (destruídas pelo factory no flush). ⚠️ São as do **Filament**, não as `lite::MaterialInstance` criadas em 2026-08-10 (§11): o wrapper agnóstico existe, mas o nó ainda guarda o tipo concreto. *TODO no código: mover para um serviço de Materiais*;
- `textures : vector<Texture*>` — referências ao cache do factory (**não-dono**). *TODO: serviço de Assets*;
- `isDeleted()` — vem da `EngineThreadBounded` (2026-11): o flush marca a raiz e a subárvore, e as cópias compartilham o flag (D57);
- `setVisible(bool)` override — mostra/esconde os renderables da subárvore;
- **`copy()` / `applyChanges(cópia)`** (2026-11): a cópia é profunda (o `TransientTransform` e os filhos copiados, ligados pelo `setParent`, DV-15); nela, a entidade é só um número (R19), e os materiais e as texturas não vão. O `applyChanges` aplica o pai (o id dele viaja como dado, DV-31), o nome, o local e o visível, comparando antes.

### `FilamentMeshAsset3dInstance` — implementa `MeshAsset3dInstance<FilamentAsset3dTransform>`
Recursos GPU de um mesh: `vertexBuffer`, `indexBuffer`, `materialInstance` (aponta para os compartilhados da raiz), entity própria + `initializeTransform(entity)` (liga o transform wrapper após criar o renderable). **Mantém cópia CPU da geometria**, privada desde 2026-11 (`m_positions/m_normals/m_indices`, preenchida pela factory com `setGeometry`, DV-19), consumida pelo `FilamentWireframeSystem` e pelos **contratos de geometria da base** (`getVertex/getIndex/getBoundingBox` — picking do `ObjectSelectorSystem`). Overrides de geometria: `getVertex()` devolve as posições (por valor); `getIndex()` converte os índices (uint32→int64); `getUVS()` retorna **vazio** (não há UVs CPU-side — decisão pendente); bounding box com **cache lazy** (`m_boundsSet`: `getBoundingBox()` chama `calcBoundingBox()` sobre as posições na 1ª chamada; `setBoundingBox()` sobrescreve e marca a flag). Expõe `getEngine()/getScene()` para sistemas que precisam operar sobre ele. **Na cópia** (2026-11): a geometria é copiada inteira (D56 — não é ótimo; o TODO aponta para o futuro `Asset3dDataManager`, P22), e o `setVisible` só grava o campo: quem chama o `setLayerMask` é o `applyChanges` do original.

### `FilamentCameraAsset3dInstance` — implementa `CameraAsset3dInstance<FilamentAsset3dTransform>`
Envolve `filament::Camera` + entity própria. Implementa o contrato puro do core: `getViewMatrix/getProjectionMatrix/lookAt(center)/setProjection(fov, aspect, near, far)`. O eye do `lookAt` vem do transform. Desde 2026-11 o original também guarda o alvo e a projeção (DV-17), e a cópia os carrega: nela, `lookAt`/`setProjection` só gravam os campos, e as matrizes e o FOV saem deles (glm). A navegação escreve na cópia (o local inteiro e o alvo) e comita; o `applyChanges` do original refaz o `lookAt`/`setProjection` da Filament.

### `TransientTransform` — o transform das cópias
`include/filament/data/assets/TransientTransform.h` (2026-11, D50): sobrescreve todos os getters e setters de `FilamentAsset3dTransform` sobre um local próprio e o mundo do pai, e **nunca toca o `TransformManager`**. Abaixo do topo da cópia, o encadeamento passa pelo `setParent` dos transitórios.

## 6. `FilamentInstanceFactory` — implementa `Asset3dInstanceFactory<FilamentAsset3dInstance, FilamentAsset3dTransform>`

O coração da instanciação GPU. Tipos associados exigidos pelo concept: `AssetType = FilamentAsset3dInstance`, `TransformType = FilamentAsset3dTransform`.

### `instantiateAsset(rootNode, transform, materials, ownerThread, rootId)` — contrato do core
Executa **na render thread**: desde 2026-11, é chamado pelo `CreateCommand` da Scene, no passo 3 do flush, e registra todos os nós na thread dona, com a raiz no id que o `create()` já devolveu (D51). Desde 2026-08-10 `materials` é `const vector<unique_ptr<MaterialData>>&` (base polimórfica — [core.md §3.1](../core.md)):
1. Cria entity raiz + transform no TransformManager; `transform.of(rootEntity)`.
2. Cria `filament::MaterialInstance` para cada `MaterialData` (mapa **nome → instância**; a raiz guarda todos em `materialInstances`). `createMaterialInstance` faz **`dynamic_cast` para `MPBRLitMaterialData`**, porque o material base é o `lit.filamat` (modelo MPBR lit) e só essa filha carrega os fatores PBR; material de outro modelo cai nos defaults do material base, com aviso em `cerr`.
3. `processNode` recursivo sobre a árvore de `Asset3dData` — a travessia do lado **instância** usa `dynamic_cast` sobre `Node*`, já que a hierarquia passou a ser de `lite::Node` (2026-08-12):
   - **Nó mesh** (`isMesh()`): cria `FilamentMeshAsset3dInstance` filho; copia dados CPU; cria `VertexBuffer` (atributos POSITION/TANGENTS/UV0, dados copiados para vetores heap liberados no callback do BufferDescriptor) e `IndexBuffer` (UINT32); resolve material **por nome** com fallback (primeiro material da raiz → instância nova do material base); constrói o renderable (`culling(false)`, `castShadows(false)`, `receiveShadows(true)`); cria transform **com parent** no TransformManager; adiciona a entity à `filament::Scene`.
   - **Nó vazio com filhos/transform**: cria `FilamentAsset3dInstance` intermediário (entity + transform hierárquico).
   - **Nó vazio sem transform**: é **achatado** — filhos processados direto no pai (a árvore de instâncias pode ser mais rasa que a de dados).
4. Material base: `lit.filamat` carregado no construtor (**path hardcoded** `D:/Workspace/LiteEngine/core/resources/filament/materials/lit.filamat`). Parâmetros setados por material: `baseColorFactor/metallicFactor/roughnessFactor/emissiveFactor` + samplers `baseColorMap/normalMap/metallicRoughnessMap/occlusionMap/emissiveMap`.
5. Texturas: cache por path (`m_textureCache`), decodificadas com `image::ImageDecoder` do Filament (sRGB ou linear conforme `TextureInfo::sRGB`). O cache é do factory e vive até `cleanup()` (destrutor).

### `destroyAsset(instance)` — contrato do core (deleção em DUAS passadas do flush, 2026-11)
**Passada 1**: o `destroy()` da Scene é comando (de qualquer thread); o flush do renderer marca a raiz e a subárvore (passo 4). Durante o update seguinte, os systems veem a marca: o wireframe limpa pelos `markedForDeletion()`, e a seleção solta as cópias com `isDeleted()`.

**Passada 2**: no flush seguinte (passo 2), o `FilamentSceneRenderer::finalizeDeletion` roteia cada id para a Scene dona (`getOwnerScene()`), e o `Scene::finalizeDeletion` chama o `destroyAsset`, que libera a GPU **na hora**: percorre a árvore bottom-up (meshes: remove da cena, destrói VB/IB, transform e entity; nós: transform e entity) e por fim destrói os `MaterialInstance` compartilhados da raiz. Depois, a Scene faz o `erase` do mapa, e os destrutores desregistram a subárvore. Saíram o `m_deleted3dInstances` e o `flushDeletedFilament3dAssets`.

## 7. `FilamentIBL` — implementa `lite::IBL`

Contrato do core: `bool load(const std::string& path)`. Detecta o formato e delega:
- `loadFromEquirect` — HDR equirectangular;
- `loadFromKtx` — par `<prefix>_ibl.ktx` / `<prefix>_skybox.ktx`;
- `loadFromDirectory` — diretório com faces do cubemap (ex.: os IBLs de sample do Filament, como `lightroom_14b` usado na main).

Cria `IndirectLight` + `Skybox` na `filament::Scene`, com suporte a spherical harmonics (`getSphericalHarmonics`). Getters Filament-specific para uso avançado (`getIndirectLight/getSkybox/getFogTexture`). Destrutor libera texturas/luz/skybox. Instanciado pelo `IblConfig` (2026-11), criado na tarefa de setup do renderer; o `applyChanges` dele recarrega o IBL quando o caminho muda (§2).

## 8. `FilamentWireframeSystem` — implementa `WireframeSystem<FilamentMeshAsset3dInstance>`

Sistema de editor (overlay wireframe). Cadeia de herança completa: `SceneScopeSystem → WireframeSystem<FilamentMeshAsset3dInstance> → FilamentWireframeSystem`. É o **exemplo canônico do lifecycle de sistemas** ([core.md §4.10](../core.md)) — usa três fases:

| Fase | O que faz |
|---|---|
| `onFrameBegin(dt)` | `ensureGpuResources()` (materialização preguiçosa do material — 1ª execução) e a **reação ao `HighlightSet`** (2026-11, D46): resolve cada id para o original (`findObject`), cria o wireframe dos meshes que entraram no conjunto e remove o dos que saíram. O auto-track continua comentado |
| `preRenderScene(dt)` | herdado da base: `update()` sincroniza transforms das entidades wireframe com os meshes fonte |
| `onFrameEnd(dt)` | remove os wireframes dos meshes marcados para deleção (`markedForDeletion()`, a subárvore incluída, D53) — as entidades wireframe têm buffers próprios |

**Configuração em dois tempos** (2026-11, DV-49): o configurer o cria no `configure` (na `main`, antes de qualquer launch), ainda sem o Engine e sem a cena — `FilamentWireframeSystem(nullptr, nullptr)`, `setMaterialPath(path)` (guarda a string; o load GPU acontece no primeiro hook, na render thread) e `setWireframeColor/Width` — e faz o `addSystem` no renderer. A tarefa de setup do renderer o completa: `setEngine`, `setFilamentScene`, `initialize(w,h)` (com o tamanho da `ViewThread`), `attachTo(FilamentScene*)` e `setHighlightSet` (o original). `loadMaterial(path)` continua público, mas só pode ser chamado na render thread.

**Técnica**: para cada mesh rastreado cria uma **entidade duplicada** (`WireframeEntity`) com vértices expandidos por triângulo — cada triângulo ganha 3 vértices únicos com coordenadas baricêntricas `(1,0,0),(0,1,0),(0,0,1)` no atributo COLOR — e o material desenha só as arestas (distância baricêntrica). Usa a geometria CPU mantida pelo `FilamentMeshAsset3dInstance`, pelos getters `getVertex/getIndex` (que copiam).

**Teardown** (resolvido em 2026-11): o destrutor destrói recursos GPU, e o system morre no `cleanup()` do renderer (`destroySystems()`, DV-07), na render thread, antes do Engine.

## 9. Gizmo — `FilamentGizmoSystem` + `FilamentOverlayScene`

Implementação Filament do gizmo de transformação ([core.md §4.15](../core.md)). Cadeia: `SceneScopeSystem → GizmoSystem<FilamentOverlayScene, FilamentAsset3dTransform> → FilamentGizmoSystem`.

**Desde 2026-11 (DV-30), o gizmo é lógica da cena**: roda na `SceneThread`, trabalha sobre cópias e não toca o Filament. O `FilamentGizmoSystem` implementa as duas virtuais da base: `createPart(data, materials)` (o `create` na cena de overlay) e `viewportSize()` (a cópia do `ViewportConfig` que ele possui, `setViewportConfig`).

**Padrão de overlay — uma SEGUNDA cena, agora do renderer.** Ao contrário do wireframe (que injeta entidades na cena 3D), as peças do gizmo vivem numa `filament::Scene` + `View` próprias, compostas **por cima** da cena 3D. Desde 2026-11 elas são um recurso **genérico do `FilamentSceneRenderer`**, criado no setup dele (`getOverlayScene()`):
- A view do overlay usa a **mesma câmera** da cena 3D (nada a sincronizar por frame), `BlendMode::TRANSLUCENT`, `setPostProcessingEnabled(false)`, `setShadowingEnabled(false)`, `setScreenSpaceRefractionEnabled(false)`.
- Um render pass extra: o `update` do renderer chama `renderer->render(overlayView)` **dentro** do frame já aberto, depois da cena 3D e antes da UI.
- A `FilamentOverlayScene` (subclasse de `FilamentScene`) **neutraliza as fases de frame**: `prepareRender()`, `renderScene()` e `finishRender()` são no-op — ela NÃO abre `beginFrame`/`endFrame` (o frame é da cena principal) e NÃO se desenha (quem desenha é o renderer). Os creates dela são instanciados no flush, **fora** do frame, porque instanciar dentro do frame quebraria o commit das `MaterialInstance` do Filament (feito no `beginFrame`).

**As 9 peças e a raiz** (DV-34). O `createGizmo` (tarefa de setup da `SceneThread`) faz **um `create` só**: uma raiz (`gizmo_root`) com os clones das 9 peças como filhas, cada uma com o nome do slot e o slot na frente do nome dos seus materiais (a factory acha o material pelo nome, num mapa único da árvore). A factory própria do overlay aponta para a `filament::Scene` dele, então tudo nasce lá. Depois, um `find` com espera traz a **cópia profunda da raiz**, e as peças são achadas nela pelo nome. O `createRoot`, o `attachPartToRoot` e o duplo dono antigo saíram.

**Picking dos eixos.** O `intersectGizmo` da base usa um `ObjectSelectorSystem` interno sobre a cópia da raiz (sem `find`); o id da folha (mesh) atingida é casado num mapa `id→GizmoAction` montado sobre a cópia — **sem subir a hierarquia**, imune à estrutura da árvore.

**Escala em tela** (`calcGizmoScaleFactor`): escreve a escala no transitório da cópia da raiz e só comita quando ela muda (o commit leva uma cópia profunda da raiz).

**Teardown**: o gizmo não tem recurso de GPU — morre no `cleanup()` da `SceneThread`. A cena de overlay, a view e as peças são destruídas no `cleanup()` do renderer, antes do Engine.

## 10. `SDLFilamentView` — implementa `lite::View`

`include/filament/view/SDL/SDLFilamentView.h` (header-only, 2026-08-31). É quem tirou o SDL da `main` no que diz respeito à **janela**:

| Método | O que faz |
|---|---|
| `Init()` | `SDL_Init(SDL_INIT_VIDEO)` + `SDL_CreateWindow` (`ALLOW_HIGHDPI \| SHOWN \| RESIZABLE \| FULLSCREEN_DESKTOP`) |
| `getDimensions()` | `SDL_GetWindowSize` — o tamanho **real**, que com `FULLSCREEN_DESKTOP` não é o pedido no construtor |
| `getNativeWindow()` | handle nativo por `SDL_GetWindowWMInfo`, com os três ramos de plataforma (Win32 / Cocoa / X11). A `ViewThread` o publica no setup, e o `setup()` do renderer o passa ao `createSwapChain` |
| `PollEvents(frame, quit, resized)` (2026-11, DV-36) | o laço de `SDL_PollEvent`, chamado pelo update da `ViewThread`: `SDL_QUIT` e o fechamento da janela viram o pedido de saída; o `SDL_WINDOWEVENT_SIZE_CHANGED`, o resize; o resto vai ao **`SdlInputTranslator`**, que monta o `InputEvent` do frame (o `switch` do laço da main antiga + o `sdlKeyToInputKey`) |
| `Shutdown()` (2026-11) | `SDL_DestroyWindow` + `SDL_Quit`, no `cleanup()` da `ViewThread`, depois que o renderer destruiu a swapchain |

Desde 2026-11, toda chamada à janela acontece na `ViewThread`, que possui a `View`. O `Init()` devolve `false` quando o `SDL_Init` falha (antes devolvia `-1`, convertido para `true`), e o `m_window` começa nulo, porque o `Shutdown` roda mesmo com o `Init` falho. A roda do mouse continua sem tradução. O header inclui `FilamentScene.h` sem precisar.

## 11. `FilamentMPBRLitMaterialInstance` — implementa `MPBRLitMaterialInstance`

Lado instância do material (2026-08-10), par do `MPBRLitMaterialData`. É um **wrapper sem estado e não-dono** da `filament::MaterialInstance`: os getters/setters dos quatro fatores PBR (`baseColorFactor`, `metallic`, `roughness`, `emissive`) escrevem direto nos parâmetros do material do backend. **Não tem set de textura** (decisão registrada no contrato) e **exige a render thread do chamador** — nada é enfileirado. Quem continua possuindo as `filament::MaterialInstance` é a raiz do asset (`FilamentAsset3dInstance::materialInstances`), não um serviço de materiais.

## 12. Utilitários

- **`FilamentUtils`** (namespace global) — singleton estático do `filament::Engine*`. Setado pela render thread na criação do engine; usado onde ainda não há injeção de dependência (ex.: o `setEngine` do wireframe na tarefa de setup do renderer, e o `TransformUtils` abaixo). Candidato a remoção quando as facades cobrirem esses casos.
- **`TransformUtils<FilamentAsset3dTransform>::build()`** (`filament/utils/FilamentTransformUtils.cpp`) — especialização exigida pelo core: constrói um `FilamentAsset3dTransform` a partir do TransformManager do engine global (via `FilamentUtils::getEngine()`), **sem entity** (o factory liga depois com `of()`). É o que permite à main escrever `TransformUtils<FilamentAsset3dTransform>::build()` sem tocar no engine.

## 13. Recursos (materiais)

Materiais fonte `.mat` são compilados para `.filamat` com o `matc` do Filament. Local: `core/resources/filament/`:

| Arquivo | Uso |
|---|---|
| `materials/lit.filamat` | material PBR base de todos os assets (carregado pelo factory) |
| `materials/ui_overlay.filamat` | quad de composição da UI (usado pelo `UISurface`, no renderer) |
| `editor/materials/wireframe.filamat` | overlay de wireframe (baricêntrico) |

## 14. Dívidas específicas do módulo

- Paths hardcoded: `lit.filamat` (ctor do factory); IBL, material do wireframe e os **9 FBX do gizmo** migraram da `main` para o `FilamentEditorSceneConfigurer` — continuam hardcoded, agora inclusive apontando para `C:/Users/pixqu/Downloads/`.
- A `main` instancia `FilamentSceneRenderer` pelo tipo concreto (o ponto de composição) e declara o configurer pelo tipo abstrato (`EditorSceneConfigurer<...>*`). O `getSystemOfType` saiu com os systems da Scene (2026-11).
- ~~Teardown de systems com GPU sem dono definido~~ — resolvido em 2026-11: `destroySystems()` no `cleanup()` do renderer (§8).
- O `FilamentEditorSceneConfigurer` faz `static_cast<FilamentSceneRenderer*>` no renderer do configurer genérico para chegar à cena de overlay e aos `create*` das configs.
- `FilamentSceneDTOMapper.cpp` é stub quebrado: o único mapper que existe de verdade é o `DummySceneDTOMapper` **dentro da `main.cpp`**.
- `FilamentScene` expõe getters crus do Filament (usados pelo renderer e pelo configurer Filament) — pontos de vazamento da abstração a fechar.
- `instantiateAsset` tem FIXME ("should receive the transform") e código morto comentado (contagem de meshes).
- `FilamentAsset3dTransform` lança `const char*` em vez de exceção tipada.
