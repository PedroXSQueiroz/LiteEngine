# LiteEngine — Core (camada agnóstica)

> Parte da [documentação de arquitetura](ARCHITECTURE.md). Implementações concretas: [rendering/filament.md](rendering/filament.md) · [ui/cef.md](ui/cef.md) · [assets/assimp.md](assets/assimp.md).

O core (`include/core/**`, `core/src/**`, mais `include/editor/**`) define **todos os contratos** da engine: interfaces abstratas, templates parametrizados por concepts e tipos de dados agnósticos. Nenhum arquivo de `include/core/**` inclui Filament, CEF, SDL ou Assimp — a única dependência externa é **GLM** (matemática) e a STL.

> ⚠️ **Exceção real, em `include/editor/**`**: `EditorSceneConfigurer.h` cita `FilamentAsset3dTransform` (no botão Carregar). Os `#include <SDL.h>` do `GizmoSystem.h` e do `systems/EditorNavigationSystem.h` saíram em 2026-11: a entrada chega pelos eventos dos binds (§6). `include/core/**` continua limpo.
>
> **2026-11 — refatoração das threads**: as §3, §4.4–4.16, §5, §6, §8.3, §9 e §10 foram atualizadas, e a §11 é nova (threading). Desenho completo em [architecture/threading/HANDOFF-FINAL-v2.md](architecture/threading/HANDOFF-FINAL-v2.md).

## 1. Regra de camadas

```
┌─────────────────────────────────────────────────────┐
│                       core                          │
│  concepts · dados · Scene · threads · UI · input    │
│  (depende só de GLM + STL)                          │
└────────────▲──────────────▲──────────────▲──────────┘
             │              │              │
      filament/        CEF/          assimp/
   (render concreto) (UI concreta) (import concreto)
```

- A direção de dependência é **sempre** das implementações para o core.
- `include/core/concepts/EngineConcepts.h` (umbrella) **nunca** pode referenciar Filament/CEF — os concepts só citam classes abstratas do core.
- O acoplamento entre core e implementações acontece em **um único ponto por combinação**: a classe de "amarração" (ex.: `FilamentScene`, que instancia o template `Scene` com os tipos concretos — documentada em [rendering/filament.md](rendering/filament.md)).

## 2. Concepts — o mecanismo de plugabilidade

Local: `include/core/concepts/`. Umbrella header: `EngineConcepts.h` — hoje inclui **sete**: os cinco originais mais `SceneConcept` e `CameraConcept` (2026-09). Os dois concepts de DTO ficam **fora** do umbrella (§2.8). Histórico: foram extraídos de ~9 concepts duplicados espalhados pelo código (plano em `extraindo_concepts.txt`, na raiz).

Os concepts são a "cola" que permite ao core ser genérico sobre a tecnologia: em vez de herança com ponteiros para interfaces em todos os lugares, os templates do core (ex.: `Scene`, `UIInstance`, `WireframeSystem`) recebem **tipos concretos** como parâmetros e os concepts garantem em tempo de compilação que esses tipos honram os contratos. Isso dá despacho estático (sem custo de vtable nos hot paths dos templates) mantendo o desacoplamento.

### 2.1 `TransformConcept` — `concepts/TransformConcept.h`

```cpp
template<typename T>
concept TransformConcept = std::derived_from<T, Asset3dTransform>;
```

- **Semântica**: T é um transform concreto — implementa a interface abstrata [`Asset3dTransform`](#41-asset3dtransform) (position/rotation/scale/matrizes em GLM).
- **É o concept mais fundamental**: quase todos os outros templates são parametrizados direta ou indiretamente por ele, porque a hierarquia de instâncias (`Asset3dInstance<Transform>`) carrega o tipo do transform.
- **Quem exige**: `Asset3dInstance<T>`, `MeshAsset3dInstance<T>`, `CameraAsset3dInstance<T>`, `Asset3dInstanceFactory<A, T>`, `Scene<..., T, ...>`, `TransformUtils<T>`.
- **Satisfeito por**: `lite::FilamentAsset3dTransform`.

### 2.2 `Asset3dConcept` — `concepts/Asset3dConcept.h`

```cpp
template<typename A>
concept Asset3dConcept =
    requires { typename A::TransformType; } &&
    std::derived_from<A, Asset3dInstance<typename A::TransformType>>;
```

- **Semântica**: A é um nó de instância 3D concreto. O contrato tem duas partes: (1) A **exporta o alias `TransformType`** (definido na base `Asset3dInstance` como `using TransformType = Transform`), e (2) A deriva de `Asset3dInstance` instanciado com *esse mesmo* transform. Isso amarra o asset ao seu transform sem precisar de um segundo parâmetro de template em quem consome.
- **Padrão importante**: o idioma `requires { typename A::TransformType; }` + `derived_from` aparece também em `MeshAsset3dConcept` e `Asset3dInstanceFactoryConcept` — é a forma do projeto de expressar "tipo associado" (mini traits via aliases membros).
- **Quem exige**: `Scene<Asset, ...>` (1º parâmetro), `Asset3dInstanceFactory<Asset, Transform>` (1º parâmetro).
- **Satisfeito por**: `lite::FilamentAsset3dInstance` (e, transitivamente, `FilamentMeshAsset3dInstance` — mas a `Scene` concreta usa o tipo raiz).

### 2.3 `MeshAsset3dConcept` — `concepts/MeshAsset3dConcept.h`

```cpp
template<typename M>
concept MeshAsset3dConcept =
    requires { typename M::TransformType; } &&
    std::derived_from<M, MeshAsset3dInstance<typename M::TransformType>>;
```

- **Semântica**: refinamento de `Asset3dConcept` para meshes — M deriva de `MeshAsset3dInstance<M::TransformType>` (que por sua vez deriva de `Asset3dInstance`). Usado quando o consumidor precisa de geometria, não de um nó qualquer.
- **Quem exige**: `WireframeSystem<MeshType>` (editor).
- **Satisfeito por**: `lite::FilamentMeshAsset3dInstance`.

### 2.4 `Asset3dInstanceFactoryConcept` — `concepts/Asset3dInstanceFactoryConcept.h`

```cpp
template<typename ISF>
concept Asset3dInstanceFactoryConcept =
    requires { typename ISF::AssetType; typename ISF::TransformType; } &&
    std::derived_from<ISF,
        Asset3dInstanceFactory<typename ISF::AssetType, typename ISF::TransformType>>;
```

- **Semântica**: ISF é uma fábrica de instâncias GPU. Exporta **dois** tipos associados (`AssetType`, `TransformType`, definidos como aliases na base `Asset3dInstanceFactory`) e deriva da base instanciada com eles. Assim a `Scene` consegue validar que o factory produz exatamente o `AssetType`/`TransformType` que ela mesma usa.
- **Quem exige**: `Scene<..., InstanceFactory, ...>` (3º parâmetro).
- **Satisfeito por**: `lite::FilamentInstanceFactory` (`AssetType = FilamentAsset3dInstance`, `TransformType = FilamentAsset3dTransform`).

### 2.5 `UIRendererConcept` — `concepts/UIRendererConcept.h`

```cpp
template<typename T>
concept UIRendererConcept = std::derived_from<T, UIRenderer<typename T::RendererType>>;
```

- **Semântica**: T é um renderer de UI concreto. O tipo associado `RendererType` (alias na base `UIRenderer<R>`) é o **tipo do renderer gráfico da engine host** sobre o qual a UI desenha (no caso concreto, `filament::Renderer`). Ou seja: o concept desacopla a UI do core, mas o renderer de UI concreto se declara compatível com um renderer gráfico específico.
- **Quem exige**: `Scene<..., UIRenderer>` (4º parâmetro), `UIInstance<URI>`, e **toda** a família `UIElement<URT>` e derivados.
- **Satisfeito por**: `lite::CEF_Filament_UIRendererThreaded` (`RendererType = filament::Renderer`).

### 2.6 `SceneConcept` — `concepts/SceneConcept.h` (2026-09)

```cpp
template<typename S>
concept SceneConcept =
    requires { typename S::SceneAsset3d; typename S::SceneTransform;
               typename S::SceneAsset3dFactory; typename S::SceneUIRenderer; } &&
    std::derived_from<S, lite::Scene<
        typename S::SceneAsset3d, typename S::SceneTransform,
        typename S::SceneAsset3dFactory, typename S::SceneUIRenderer>>;
```

- **Semântica**: S é uma cena concreta. Os **quatro** aliases exigidos já eram publicados pela `Scene` desde antes (`using SceneAsset3d = AssetType;` etc.) — este concept é o que finalmente os consome. É a "evolução futura" que o §4.9 previa: `SceneRenderer`, `SceneConfigurer` e `SceneFactory` deixaram de receber `typename SceneType` solto e passaram a ser constrainados.
- **Detalhe de implementação**: o header **forward-declara** `lite::Scene` em vez de incluir `Scene.h` — incluir fecharia um ciclo, porque `Scene.h` inclui o umbrella `EngineConcepts.h`. As constraints do forward declare precisam ser **idênticas** às do `Scene.h`; mudar uma sem a outra dá erro de redeclaração.
- **Quem exige**: `SceneRenderer<SceneType>`, `SceneConfigurer<SceneType>`, `SceneFactory<SceneType>`, `EditorSceneConfigurer<...>`.
- **Satisfeito por**: `FilamentScene` e `FilamentOverlayScene`.

### 2.7 `CameraConcept` — `concepts/CameraConcept.h` (2026-09)

```cpp
template<typename C>
concept CameraConcept =
    requires { typename C::TransformType; } &&
    std::derived_from<C, CameraAsset3dInstance<typename C::TransformType>>;
```

- **Semântica**: mesmo idioma de tipo associado do `Asset3dConcept`, aplicado à câmera. Também usa forward declare pelo mesmo motivo de ciclo.
- **Quem exige**: ninguém, desde 2026-11. Era o 2º parâmetro do `SceneRenderer` (para o `getCurrentCamera()`), que saiu com ele (DV-54); o `EditorSceneConfigurer` também perdeu o seu `CameraType`.
- **Satisfeito por**: `lite::FilamentCameraAsset3dInstance`.

### 2.8 Concepts de DTO — fora do umbrella

`InstanceDTOConcept` e `SceneDTOConcept` (`concepts/InstanceDTOConcept.h` / `SceneDTOConcept.h`) são `std::derived_from<D, Asset3dInstanceDTO>` e `std::derived_from<D, SceneDTO>` — aceitam a própria base ou qualquer filha. **Não estão em `EngineConcepts.h`**: pertencem à camada de serialização (§8), não ao contrato de plugabilidade da engine.

### 2.9 Como os concepts se amarram na prática

A instanciação concreta única do projeto hoje é (definida em `include/filament/scene/FilamentScene.h`):

```cpp
class FilamentScene : public lite::Scene<
    lite::FilamentAsset3dInstance,          // Asset3dConcept
    lite::FilamentAsset3dTransform,         // TransformConcept
    lite::FilamentInstanceFactory,          // Asset3dInstanceFactoryConcept
    lite::CEF_Filament_UIRendererThreaded   // UIRendererConcept
> { ... };
```

Os tipos associados garantem a coerência interna: `FilamentInstanceFactory::AssetType == FilamentAsset3dInstance` e `FilamentAsset3dInstance::TransformType == FilamentAsset3dTransform`. Trocar o renderer significa escrever novas implementações desses 4 contratos e uma nova classe de amarração — o core não muda.

## 3. Hierarquias de classes — mapa completo

Legenda: `[A]` = abstrata/interface (métodos puros), `[T]` = template, `(F)` = implementação Filament, `(C)` = implementação CEF, `(As)` = implementação Assimp. Implementações concretas detalhadas nos docs de módulo.

### 3.1 Dados CPU (importação, sem GPU)

```
Asset3dData                          # nó de cena CPU (hierarquia + transform GLM)
└── MeshAsset3dData                  # + geometria, bounds, materialName

MaterialData [A*]                    # base polimórfica: só name + clone() (2026-08-10)
└── MPBRLitMaterialData              # + fatores PBR e as 5 texturas opcionais
TextureInfo                          # struct de textura (path ou dados embutidos)

MaterialInstance [A]                 # par do MaterialData do lado GPU; NÃO é nó (sem transform)
└── MPBRLitMaterialInstance [A]      # get/set dos 4 fatores PBR (sem set de textura)
    └── FilamentMPBRLitMaterialInstance (F)
```

`[A*]` = não tem método puro, mas é usada polimorficamente. **Mudança de 2026-08-10**: `MaterialData` deixou de ser um struct PBR fechado e virou base de modelo de shading; os parâmetros desceram para `MPBRLitMaterialData` ("Metallic-PBR Lit" — o que o `lit.filamat` implementa). Consequência que atravessa o pipeline inteiro: **material agora anda por ponteiro** (`std::vector<std::unique_ptr<MaterialData>>` em `Asset3dImporter::import`, `Scene::create` e `Asset3dInstanceFactory::instantiateAsset`), porque vetor de valores faria slicing. `clone()` virtual existe pelo mesmo motivo do `Asset3dData::clone()`: a fila de criação da `Scene` guarda cópia própria e `unique_ptr` não é copiável.

### 3.2 Transform

```
Asset3dTransform [A]                 # interface pura, 100% GLM
└── FilamentAsset3dTransform (F)     # facade sobre filament::TransformManager
```

### 3.3 Instâncias (GPU, espelham a árvore de dados)

```
Node                                              # base NÃO-template: só parent/children/addChild
└── Asset3dInstance<Transform> [T]                # nó instanciado; exporta TransformType; também EngineThreadBounded (§11)
    ├── MeshAsset3dInstance<Transform> [T]        # + materialName; isMesh()==true; contratos de geometria CPU (getVertex/getIndex/getUVS/boundingBox)
    │   └── FilamentMeshAsset3dInstance (F)       # <FilamentAsset3dTransform> + VB/IB/entity
    ├── CameraAsset3dInstance<Transform> [T][A]   # câmera abstrata (view/proj/lookAt)
    │   └── FilamentCameraAsset3dInstance (F)     # <FilamentAsset3dTransform> + filament::Camera
    └── FilamentAsset3dInstance (F)               # nó raiz/intermediário Filament + entity
```

**`lite::Node` (`include/core/data/assets/Node.h`, 2026-08-12)** é a mudança estrutural desta hierarquia. Existe **só para dar um tipo comum aos elos da árvore**: `Asset3dInstance` é template, e duas instanciações com argumentos diferentes **não têm relação de herança** (invariância de template) — sem uma base não-template, um mesmo vetor de filhos não conseguiria guardar nós de tipos parametrizados diferentes. Consequências práticas:

- `parent` (raw, não-dono), `children` (`vector<unique_ptr<Node>>`) e `addChild(Node*)` **moraram para `Node`** — saíram do `Asset3dInstance`;
- o destrutor de `Node` é `virtual` **obrigatoriamente**: a destruição acontece por `Node*`, e sem isso os destrutores das derivadas (que liberam recursos de backend) não rodam;
- quem percorre a árvore recebe `Node*` e **precisa de `dynamic_cast`** para chegar a id/transform/isMesh — é o que `Scene::getNode`, `Scene::assignOwnerScene`, a marcação da deleção, a afinidade das cópias e os mappers de DTO fazem;
- `addChild` continua **tomando posse do ponteiro cru** (o duplo-dono com a `Scene` segue em aberto).

**Desde 2026-11**, o `Asset3dInstance` também deriva de `EngineThreadBounded` (§11): tem thread dona, id do contador dela, cópia profunda (`copy()`, os descendentes e nunca os ancestrais) e `applyChanges`. Na cópia, o transform é um `TransientTransform` (backend), que nunca toca o `TransformManager`, e os setters só gravam o dado (R19).

> ⚠️ O comentário no topo de `Node.h` diz que `Asset3dInstance` é "template em `<Transform, DTO>`" — **não é**: em `Asset3dInstance.h` ele tem um parâmetro só (`template<TransformConcept Transform>`). O comentário descreve um desenho que não chegou ao código.

### 3.4 Importação e instanciação

```
Asset3dImporter [A]                               # arquivo → Asset3dData + MaterialData
└── AssimpImporter (As)

Asset3dInstanceFactory<Asset, Transform> [T][A]   # Asset3dData → Asset (GPU); exporta AssetType/TransformType
└── FilamentInstanceFactory (F)
```

### 3.5 Cena e sistemas

```
Scene<Asset, Transform, Factory, UIRenderer> [T]  # dona das instâncias (na thread do renderer); fases de render
└── FilamentScene (F)                             # + Renderer/Scene/View/SwapChain do Filament
    └── FilamentOverlayScene (F)                  # cena de overlay do renderer: NÃO abre frame (o gizmo a usa)

SceneRenderer<SceneConcept> [T][A]                # a ManagedEngineThread do render (§4.9):
└── FilamentSceneRenderer (F)                     #   setup/update/cleanup/finalizeDeletion virtuais

SceneConfigurer<SceneConcept> [T][A]              # configure(view, scene, ui) — §10
└── EditorSceneConfigurer<7 params> [T][A]        # systems + tarefas de setup das quatro threads
    └── FilamentEditorSceneConfigurer (F)         # fixa os 7 tipos concretos + as partes Filament das tarefas

SceneFactory<SceneConcept> [T][A]                 # build() → cena; SEM implementação ainda

View [A]                                          # janela/superfície — §9
└── SDLFilamentView (F)                           # SDL_Init + janela + handle nativo + PollEvents (na ViewThread)

SceneScopeSystem [A]                              # 6 hooks de frame; registrado numa EngineThread (addSystem)
├── WireframeSystem<MeshAsset3dConcept> [T][A]    # overlay wireframe agnóstico (editor; no renderer)
│   └── FilamentWireframeSystem (F)               #   reage aos ids do HighlightSet
├── ObjectSelectorSystem<SceneType, Transform> [T] # picking em duas fases, 100% GLM (editor; SceneThread)
│   └── FilamentObjectSelectorSystem (F)          # fixa os parâmetros + o tamanho do viewport
├── GizmoSystem<SceneType, Transform> [T][A]      # gizmo de transformação (SceneThread, sobre cópias)
│   └── FilamentGizmoSystem (F)
└── EditorNavigationSystem<Transform> [T]         # câmera FPS (SceneThread; eventos dos binds; possui a cópia da câmera)

IBL [A]                                           # iluminação baseada em imagem
└── FilamentIBL (F)
```

### 3.6 UI

```
UIThread [A] (§11)                                # UnmanagedEngineThread: bombada na thread de UI do backend
└── CEF_Filament_UIRendererThreaded (C)           # (também UIRenderer<filament::Renderer> + 6 bases CEF)

UIRenderer<R> [T][A]                              # renderer de UI; exporta RendererType=R
└── CEF_Filament_UIRendererThreaded (C)           # R = filament::Renderer

UIInstance<URI:UIRendererConcept> [T][A]          # "documento" de UI; factory method createRoot()
└── CEF_Filament_UIInstance (C)

UIElement<URT:UIRendererConcept> [T]              # base de widget: id, draw(), eventos; EngineThreadBounded (dona: UIThread)
├── UIPanelElement<URT> [T][A]                    # container em grid, dono dos filhos (unique_ptr); drawContainer() puro
│   └── CEF_UIPanelElement (C)
├── UITextElement<URT> [T][A]
│   └── CEF_UITextElement (C)
├── UITextInputElement<URT> [T][A]
│   └── CEF_UITextInputElement (C)
├── UICheckBoxElement<URT> [T][A]
│   └── CEF_UICheckBoxElement (C)
├── UIComboBoxInputElement<URT> [T][A]
│   └── CEF_UIComboBoxInputElement (C)
├── UIButtonElement<URT> [T]
│   └── CEF_UIButtonElement (C)
├── UITreeElement<URT, DataType> [T][A]           # treeview; nós só nascem pela tree; redrawTree() puro
│   └── CEF_UITreeElement<DataType> (C)           # header-only (é template)
└── UITabElement<URT> [T]                         # vazio (placeholder)

UIElementHandler                                  # type-erasure (void* + type_index)
```

### 3.8 Threads e objetos de runtime (2026-11)

```
EngineThread [A] (§11)                            # thread dona: flush + comandos + systems + tarefas de setup
├── ManagedEngineThread [A]                       # laço próprio: launch / waitReady / start / stop
│   ├── ViewThread                                # janela (pela View) + binds — §6, §9
│   ├── SceneRenderer<SceneConcept> [T][A]        # render (§4.9)
│   │   └── FilamentSceneRenderer (F)
│   └── SceneThread                               # lógica do editor sobre cópias (navegação, seleção, gizmo)
└── UnmanagedEngineThread [A]                     # laço alheio: pump
    └── UIThread [A]                              # §5.7
        └── CEF_Filament_UIRendererThreaded (C)

EngineThreadBounded [A] (§11)                     # objeto com thread dona: id, copy(), applyChanges()
├── Asset3dInstance<Transform> [T]                # §3.3 (e a câmera)
├── ViewportConfig                                # tamanho do viewport (core)
│   └── FilamentViewportConfig (F)                #   aplica viewport + projeção
├── IblConfig (F), DirectionalLightConfig (F)     # o setIBL e o addDirectionalLight de antes
├── HighlightSet                                  # ids destacados (a seleção que o wireframe desenha)
├── UISurface (F)                                 # textura, quad e view da UI, do lado do renderer
├── UIElement<URT> [T]                            # §3.6
└── InputAction, ActionState, InputBinding, InputContext   # binds — §6
```

### 3.7 Facades

Classes que escondem subsistemas inteiros (padrão Facade). O facade da render thread agora **tem** contraparte abstrata no core (`SceneRenderer<SceneType>`, §4.9); os demais ainda não:

| Facade | Interface no core | Esconde | Doc |
|---|---|---|---|
| `FilamentSceneRenderer` | `SceneRenderer<FilamentScene>` | render thread + `filament::Engine` + SwapChain + ciclo de vida da `FilamentScene`, da cena de overlay, da câmera e dos objetos do renderer (configs, `HighlightSet`, `UISurface`) | [rendering/filament.md §2](rendering/filament.md) |
| `SDLFilamentView` | `View` | `SDL_Init`, janela e handle nativo | [rendering/filament.md §10](rendering/filament.md) |
| `FilamentAsset3dTransform` | `Asset3dTransform` (é simultaneamente implementação e facade) | `filament::TransformManager` | [rendering/filament.md §4](rendering/filament.md) |
| `FilamentUtils` | — | singleton global do `filament::Engine*` | [rendering/filament.md §8](rendering/filament.md) |
| `CEF_Filament_UIRendererThreaded` | `UIThread` + `UIRenderer<filament::Renderer>` | a `UIThread` (`TID_UI`), browser offscreen, ponte JS↔C++, pool de frames do `OnPaint`; a textura/quad de composição saiu para o `UISurface` do renderer | [ui/cef.md §3](ui/cef.md) |

A intenção do projeto (ver `create_sceneRenderer.txt`) é que a `main` só converse com facades — nunca com Filament/CEF diretamente. **Progresso em 2026-09-19**: os pontos que violavam isso (`getFilamentScene()`, `FilamentUtils::getEngine()` no setup do wireframe e do gizmo) **saíram da `main`** — mas foram para o `FilamentEditorSceneConfigurer`, que é o lugar certo para eles (é a classe de amarração do editor com o backend). **2026-11**: o que sobra de concreto na `main` é a construção das threads (`SDLFilamentView`, `FilamentSceneRenderer`, a UI da CEF), o `DummySceneDTOMapper` e o configurer Filament; a lógica de clique saiu.

## 4. Classes do core em detalhe

### 4.1 `Asset3dTransform` — `include/core/data/assets/Asset3dTransform.h`

Interface pura de transform, 100% GLM. Contrato:

| Método | Assinatura | Obrigatório |
|---|---|---|
| Posição | `setPosition(vec3, bool isWorldSpace=false)` / `getPosition(bool isWorldSpace=false)` | puro |
| Rotação | `setRotation(quat, bool isWorldSpace=false)` / `getRotation(bool isWorldSpace=false)` | puro |
| Escala | `setScale(vec3, bool isWorldSpace=false)` / `getScale(bool isWorldSpace=false)` | puro |
| Euler | `setEulerAngles(vec3 graus, bool isWorldSpace=false)` / `getEulerAngles(bool isWorldSpace=false)` | virtual com default (converte via quat) — impl. em `core/src/data/assets/Asset3dTransform.cpp` |
| Matrizes | `setLocalMatrix(mat4)` / `setWorldMatrix(mat4)` / `getLocalMatrix()` / `getWorldMatrix()` | puros |

O flag `isWorldSpace` (default `false` = local, adicionado em 2026-07-25) permite ler/escrever em espaço de mundo; a impl Filament ainda tem essa via **em implementação (WIP)** — ver [rendering/filament.md §4.3](rendering/filament.md). `setWorldMatrix` **subiu para o contrato base em 2026-09-20** (antes existia só em `FilamentAsset3dTransform`): é por ele que o `GizmoSystem` escreve o resultado do drag, já que a transformação de um conjunto é calculada como matriz e não como T/R/S separados (§4.15).

Note que a interface **não** define hierarquia — parent/child é responsabilidade do `Asset3dInstance` (e, no Filament, do `TransformManager` por baixo).

### 4.2 `Asset3dData` / `MeshAsset3dData` — dados CPU

`Asset3dData` **é** o nó da cena (comentário no código: "This IS the node - no separate SceneNode concept"):
- `name`, `localTransform` (`glm::mat4`, relativo ao pai);
- `parent` (raw pointer, **não-dono**) + `children` (`vector<unique_ptr<Asset3dData>>` — a árvore é dona dos filhos);
- `addChild<T>(args...)` — cria filho tipado e seta parent automaticamente;
- `getWorldTransform()` — recursivo até a raiz (`core/src/data/assets/Asset3dData.cpp`);
- `clone()` **virtual e profundo** — essencial: `Scene::create` clona a árvore para a fila de criação, então o chamador pode descartar/reusar a original;
- `isMesh()` virtual (RTTI manual usado em todo o pipeline em vez de `dynamic_cast` no hot path).

`MeshAsset3dData` acrescenta: `positions/normals/uvs` (`vector<glm::vec3/vec2>`), `indices` (`vector<uint32_t>`), bounding box (`boundsMin/boundsMax/center/radius`) e **`materialName`** — materiais são referenciados **por nome, não por índice** (o importer nomeia; o factory resolve num mapa nome→instância).

### 4.3 `MaterialData` / `TextureInfo`

PBR agnóstico: `baseColorFactor` (vec4), `metallicFactor`, `roughnessFactor`, `emissiveFactor` (vec3), e cinco texturas opcionais (`std::optional<TextureInfo>`): baseColor, normal, metallicRoughness, occlusion, emissive. `TextureInfo` carrega `path` **ou** `embeddedData`, dimensões e flag `sRGB`. `name` do material é a chave de lookup.

### 4.4 `Asset3dInstance<Transform>` — nó instanciado

Template parametrizado por `TransformConcept`. Exporta `using TransformType = Transform` (base do idioma de tipos associados dos concepts). Estado e API:
- **`getId()` vem da `EngineThreadBounded`** (2026-11, §11): todo nó registrado recebe um id do contador da thread dona, e a raiz criada pelo `create()` entra com o id pré-alocado (chave de `m_3dInstances`). Não há mais `setId()` nem `deepIds`; nós fora de cena (ex.: câmera do renderer) também têm id;
- `m_transform` (`unique_ptr<Transform>`) — acessível via `getTransform()`, que devolve `Transform*`, o **tipo concreto do template** (sobrecarga const devolve `const Transform*`);
- conveniências `getLocalMatrix()/getWorldMatrix()/setLocalMatrix()` delegando ao transform (com fallback identidade se nulo);
- **hierarquia não mora mais aqui** (2026-08-12): `parent`, `children` e `addChild` foram para a base não-template `lite::Node` (§3.3). A semântica é a mesma — `parent` raw não-dono, `children` de `unique_ptr<Node>`, **`addChild(ptr)` toma posse do ponteiro cru** (quem chama não pode deletar) — mas o vetor agora é de `Node*`, então percorrer a árvore exige `dynamic_cast` para chegar a id/transform. Há um `TODO` no `Node::addChild` para torná-lo virtual e deixar o filho concreto parentear também as entities do backend;
- `isMesh()` virtual, `setVisible/isVisible`;
- **objeto de runtime** (2026-11, §11): thread dona, `copy()` profunda (o `TransientTransform` e os filhos copiados, ligados pelo `setParent`; nunca os ancestrais), `applyChanges(cópia)` (o pai — cujo id viaja como dado, `getParentId()`, DV-31 —, o nome, o local e o visível, comparando antes) e a Scene dona (`getOwnerScene()`, `const void*`, lida pelo filtro do `find`). Os acessores de estado chamam `LITE_CHECK_ACCESS()`.

**Invariante do pipeline**: a árvore de `Asset3dInstance` espelha a árvore de `Asset3dData` que a originou (com nós vazios possivelmente achatados pelo factory).

### 4.5 `MeshAsset3dInstance<Transform>` / `CameraAsset3dInstance<Transform>`

- `MeshAsset3dInstance`: acrescenta `materialName`, força `isMesh()==true` e define os **contratos virtuais puros de geometria CPU** (2026-07): `getVertex() → vector<vec3>`, `getIndex() → vector<int64_t>`, `getUVS(int canal) → vector<vec2>` e o trio de bounding box **por mesh** `{min, max}` — `getBoundingBox()` (lazy: calcula via `calcBoundingBox()` na 1ª chamada se não setado; **espaço LOCAL do mesh**), `setBoundingBox()`, `calcBoundingBox()`. São a base do picking agnóstico (`ObjectSelectorSystem`, §4.12). Os recursos GPU e o armazenamento de fato ficam na subclasse concreta. Além do bound por mesh, expõe **`getCompleteBoundingBox()`** (não-virtual, na base): AABB `{min, max}` **agregada** deste nó + todos os meshes descendentes, no **espaço LOCAL deste nó** (cada mesh entra pela transform relativa `inverse(this.world) * mesh.world`, então o resultado independe da world transform do próprio nó); traversal igual ao do picking (nó sem geometria não contribui, mas a recursão desce pelos filhos); **sem cache** (recalcula a cada chamada). Usado pelo gizmo para dimensionar a escala em tela.
- `CameraAsset3dInstance`: câmera **é um nó da cena** (deriva de `Asset3dInstance`). Contrato puro: `getViewMatrix()`, `getProjectionMatrix()`, `getFieldOfViewInRadians()` (abertura vertical da lente, em radianos), `lookAt(center)` (eye vem do transform, up é mundo (0,1,0)), `setProjection(fovDeg, aspect, near, far)`. Desde 2026-11 o original é do renderer, e a `SceneThread` usa uma **cópia** (a navegação a possui): nela, `lookAt`/`setProjection` só gravam os campos, e as matrizes saem deles; o `applyChanges` do original chama o backend.

### 4.6 `Asset3dImporter` — `include/core/assets/importer/Asset3dImporter.h`

Interface de importação (não-template — trabalha só com tipos CPU agnósticos):

```cpp
virtual bool import(const std::string& filePath,
                    Asset3dData& rootNode,                 // preenchido por referência
                    std::vector<std::unique_ptr<MaterialData>>& materials) = 0;
virtual bool canImport(const std::string& extension) const = 0;
virtual std::vector<std::string> getSupportedExtensions() const = 0;
```

Desenhada para múltiplos importers coexistirem (dispatch por extensão via `canImport`). Implementação atual: [`AssimpImporter`](assets/assimp.md).

### 4.7 `Asset3dInstanceFactory<Asset, Transform>` — `include/core/assets/instanceFactory/Asset3dInstanceFactory.h`

Interface da fábrica de instâncias GPU. Exporta `AssetType`/`TransformType` (exigidos pelo concept). Contrato:

```cpp
virtual std::unique_ptr<Asset> instantiateAsset(
    const Asset3dData& rootNode, Transform transform,
    const std::vector<std::unique_ptr<MaterialData>>& materials,
    EngineThread* ownerThread, int rootId) = 0;   // 2026-11: a thread dona e o id pré-alocado da raiz
virtual bool destroyAsset(Asset* instance) = 0;
```

O vetor passou a ser de `unique_ptr` em 2026-08-10, quando `MaterialData` virou base polimórfica (§3.1) — a implementação precisa fazer `dynamic_cast` para `MPBRLitMaterialData` antes de ler os fatores PBR. Os dois últimos parâmetros (2026-11) registram todos os nós criados na thread dona, com a raiz no id que o `create()` já devolveu (D51).

**Semântica de `destroyAsset` (2026-11)**: quem adia a destruição é o flush. O `destroy()` da Scene só marca (passo 4), e o `destroyAsset` é chamado no flush seguinte (passo 2), pela `Scene::finalizeDeletion`, que libera a GPU e faz o `erase` (ver [rendering/filament.md §6](rendering/filament.md)).

### 4.8 `Scene<Asset, Transform, Factory, UIRenderer>` — `include/core/scene/Scene.h`

O coração do core. Parametrizada pelos 4 concepts. **Possui** (`unique_ptr`) o factory; a UI chega **emprestada** (a dona é a `main`, DV-44). Desde 2026-11 a Scene vive **na thread do renderer**, a `ownerThread` recebida no construtor (D68): só ela toca as instâncias, e as outras threads falam com a Scene por comandos.

**Estado**:
- `m_3dInstances : map<int, unique_ptr<Asset>>` — as raízes vivas, chaveadas pelo id pré-alocado do `create()`;
- `m_instancesMutex` — protege o mapa. A fila de criação, a CV e os systems saíram.

**API de assets**:
- `create(data, materials, transform) → int` — **comando** (D7): clona `data` e os materiais (`clone()` polimórfico; o comando leva cópias próprias), pré-aloca o id no contador da thread dona, enfileira um `CreateCommand` e devolve o id **na hora**. A instanciação roda no passo 3 do flush da dona (`factory->instantiateAsset`, com a raiz no id pré-alocado), e a Scene grava a si mesma como dona de toda a subárvore. Pode ser chamado de outra thread: só enfileira e não lê o estado. O parâmetro `deepIds` ficou sem efeito, porque todo nó registrado recebe um id. O índice definitivo de subobjetos por id segue adiado — o paliativo é o `getNode` abaixo;
- `get(id) → Asset*` — empréstimo (dono continua sendo a Scene), **só na dona** (R1). **Não bloqueia** (D35): nulo se o id ainda não foi instanciado;
- `getNode(id) → Asset3dInstance<T>*` — busca por id em **toda a hierarquia**. Retorna o tipo **base** dos nós (filhos, ex.: meshes, não são `Asset`). Fast-path no mapa + DFS linear O(nós) — paliativo até o índice. Só na dona;
- `find(predicate) → future<CopyList>` — **comando**: no passo 6 do flush da dona, o predicado roda sobre os objetos desta Scene (filtro `sceneFilter = this`), e quem chama recebe as **cópias profundas** dos que passaram, com a afinidade dele na subárvore inteira. O predicado testa `isDeleted()` primeiro (R5). Pode ser chamado de outra thread; o `future` só pode ser esperado fora do flush e nunca no renderer;
- `getAll() → vector<Asset*>` — todas as raízes vivas (empréstimo); trava o mutex e só vale na dona. O Salvar não o usa mais (usa o `find`, D59);
- `destroy(id)` / `destroy(unique_ptr)` — **comando** (D23): o flush marca a raiz e a subárvore (passo 4); no flush seguinte (passo 2), o renderer chama o `finalizeDeletion(id)`, que libera a GPU (`destroyAsset`) e faz o `erase` (D25, D69).

**Os systems saíram da Scene** (D39; 2026-11): `addSystem`, `removeSystem`, `getSystemOfType` e o vetor `m_systems` não existem mais. Os systems ficam na `EngineThread` que os roda (`EngineThread::addSystem`, §11), e quem precisa de um system pega o ponteiro **antes** do `std::move` para a thread (é o que o configurer faz para ligar seleção → gizmo, §10).

**Fases de render**: `prepareRender()` (ex.: `beginFrame`), `renderScene()` (virtual puro) e `finishRender()` (ex.: `endFrame`). Quem as chama é o `update` do renderer, intercaladas com os hooks dos systems dele, na ordem de sempre (D63; o frame completo está em §4.9). A Scene não tem mais `update()` nem `instantiate()`: a instanciação é o passo 3 do flush, e o laço é das threads.

### 4.9 `SceneRenderer<SceneType>` — `include/core/scene/SceneRenderer.h`

Facade abstrato do render (header-only). Desde 2026-11 é uma **`ManagedEngineThread`** (§11, D61): a thread, o laço, o handshake de subida e o flush vêm da base, e a implementação concreta (ex.: `FilamentSceneRenderer`) fornece as fases, todas **na render thread**:

```
threadMain (ManagedEngineThread):
    setup()            → virtual (bool): engine, swapchain, cena, câmera, overlay; false → direto pro cleanup
    runSetupTasks()    → as tarefas do configurer (carregar a cena, criar as configs, completar o wireframe)
    [ready]            → libera o waitReady()
    pré-início         → while (!started) { flush(); sleep 1 ms }   — os finds das outras threads já são respondidos (D67)
    laço               → while (running)  { flush(); update(dt); sleep 1 ms }
    stop               → flush final, promises pendentes quebradas, cleanup() (destroySystems antes do engine)
```

**`update(dt)` é o frame**: os 6 hooks dos systems da thread, na ordem de sempre, intercalados com as fases de render da Scene (D63):

```
systems[].onFrameBegin(dt)       // os assets criados no flush já existem
uiSurface->upload()              // um upload da UI por frame (D44)
if (scene->prepareRender())      // beginFrame
  systems[].onRenderPrepared(dt)
  systems[].preRenderScene(dt)
  scene->renderScene()
  systems[].postRenderScene(dt)
  render(overlayView)            // a cena de overlay (o gizmo), por cima da cena 3D
  uiSurface->render()            // a UI por cima de tudo
  systems[].onSceneRendered(dt)
  scene->finishRender()          // endFrame
systems[].onFrameEnd(dt)         // roda SEMPRE (mesmo com frame pulado)
```

**`finalizeDeletion(ids)`** (passo 2 do flush): cada id marcado no flush anterior vai para a Scene dona, que libera a GPU e faz o `erase` (D69).

**Construção** (DV-48): `SceneRenderer(ViewThread*)`. A `ViewThread` chega emprestada, e o setup lê dela o handle nativo e o tamanho publicados (D70); a `main` só lança o renderer depois do `view.waitReady()`. **Saíram** (D34, D38, DV-54): a `View*`, o `m_width/m_height`, o `getCurrentCamera()` (e com ele o parâmetro `CameraType`), o `setCameraState`, o `postCommand`, o `setIBL`, o `addDirectionalLight` e o `resize`. O que mexe em GPU é feito por objetos do renderer (configs, `HighlightSet`, `UISurface`), criados nas tarefas de setup e alterados por cópia + commit.

**API pública**: `launch()`, `waitReady()` (destravado com o setup completo *ou* falho; `getScene()` nulo indica falha), `start()`, `stop()` (idempotente), `getScene() → SceneType*` e os comandos da `EngineThread` (§11).

**Contrato de threading com a filha** (comentário `THREADING` no header):
1. O construtor **não** lança a thread: quem chama `launch()` é a `main` (§3.3 do handoff).
2. A filha chama `stop()` no **próprio destrutor** (o join precisa completar antes da parte derivada ser destruída; o `stop()` do destrutor da base é só cinto de segurança).
3. `setup()`, `update()`, `finalizeDeletion()` e `cleanup()` executam **na render thread** — é aí que recursos GPU podem ser criados/destruídos.

O parâmetro `SceneType` resolve o problema de `Scene` ser template sem base comum: `getScene()` fica tipado sem o core conhecer o backend. É constrainado por `SceneConcept` (§2.6).

### 4.10 `SceneScopeSystem` — `include/core/SceneScopeSystem.h`

**Único ponto de extensão do frame** (padrão Interceptor / lifecycle hooks — os antigos 4 vetores públicos de callbacks foram absorvidos aqui). Sete hooks: o `postInit`, que roda uma única vez, e seis de frame. Todos têm implementação default que não faz nada — implemente só o que precisar:

| Hook | Quando dispara | Roda com frame pulado? |
|---|---|---|
| `onFrameBegin(dt)` | após o flush (os assets criados nele já existem), antes do `prepareRender` | ✅ |
| `onRenderPrepared(dt)` | após `beginFrame` | ❌ |
| `preRenderScene(dt)` | antes de `renderScene()` | ❌ |
| `postRenderScene(dt)` | depois de `renderScene()` | ❌ |
| `onSceneRendered(dt)` | após a composição da UI (`renderUI`), antes do `endFrame` | ❌ |
| `onFrameEnd(dt)` | após `finishRender()` | ✅ |

Desde 2026-11, registrado por **`unique_ptr`** via **`EngineThread::addSystem`** (D39), antes do primeiro launch (o vetor não tem lock); a thread é a dona e o destrói no próprio `cleanup()` (`destroySystems()`, DV-07). Quem chama os hooks é a thread (D63): o renderer chama os seis, na ordem da tabela, e a `SceneThread` só `onFrameBegin`/`onFrameEnd`. **Regras**: os hooks rodam na thread dona do system e só tocam originais dela; o resto é cópia + commit, em lote (`queueCommit`/`sendQueuedCommits`). Exemplo completo de uso das fases: `FilamentWireframeSystem` ([rendering/filament.md §8](rendering/filament.md)).

### 4.11 `WireframeSystem<MeshType>` — `include/editor/WireframeSystem.h`

Sistema de editor agnóstico (overlay de wireframe), parametrizado por `MeshAsset3dConcept`. Deriva de `SceneScopeSystem` e liga `preRenderScene → update()`. Contrato puro: `initialize(w,h)`, `resize(w,h)`, `setWireframeColor(vec4)`, `setWireframeWidth(float)`, `addWireframeMesh(MeshType*)`, `removeWireframeMesh`, `clearWireframeMeshes`, `update()`. Estado protegido na base: cor, largura, dimensões e `unordered_set<MeshType*>` dos meshes rastreados. Implementação: [FilamentWireframeSystem](rendering/filament.md).

### 4.12 `ObjectSelectorSystem<SceneType, TransformType>` — `include/editor/ObjectSelectorSystem.h`

Sistema de editor agnóstico de **picking por raio**, no mesmo molde do `WireframeSystem` (deriva de `SceneScopeSystem`, liga-se à cena via `attachTo`), **header-only** — toda a lógica é GLM sobre os contratos do core: meshes são detectados por `isMesh()` + `dynamic_cast` para a classe **pai** `MeshAsset3dInstance<TransformType>` (cujos virtuais `getVertex()/getIndex()/getBoundingBox()` fornecem a geometria), então qualquer subclasse de mesh é selecionável sem reinstanciar o template. Desde 2026-11 roda na `SceneThread` e implementa o `onFrameBegin`: o picking do clique registrado e a soltura das cópias deletadas. `SceneType` segue o idioma do `SceneRenderer<SceneType>` (Scene é template sem base comum); `TransformType` existe porque `Asset3dInstance` também é template — quando a `Scene` exportar aliases (§4.9), pode colapsar para um parâmetro só. A subclasse `FilamentObjectSelectorSystem` (`include/filament/editor/FilamentObjectSelectorSystem.h`, header-only) fixa `<FilamentScene, FilamentAsset3dTransform>` e entrega o tamanho do viewport (a cópia do `ViewportConfig` que ela possui, pelo `viewportSize()`); não toca recursos Filament.

API: `attachTo(scene)` (feito na tarefa de setup da `SceneThread`, quando a Scene já existe); `setCamera(câmera)` (2026-11: a **cópia** da câmera, emprestada da navegação; posição e view vêm da world matrix do nó, **nunca** da view do renderer; só a projeção usa o contrato agnóstico `getProjectionMatrix()`); `getCameraPosition()`; `setHighlightSet(cópia)` (a seleção a possui e comita nela os ids selecionados); `setPickingAllowed(predicado)`; `requestPick(pixel, aditivo)`; e **duas sobrecargas de `intersect`**:
- `intersect(origin, ray, coneHalfAngle)` — **fase larga no `find`** (D60): o predicado (o cone de meio-ângulo `coneHalfAngle` em torno da direção do raio e o alcance do segmento, sobre a esfera envolvente agregada dos meshes descendentes) roda **no renderer**, sobre os originais, testando `isDeleted()` primeiro; voltam as cópias profundas das raízes que passaram, a fase fina roda sobre elas, e elas são descartadas no fim. O `coneHalfAngle` é calculado pelo chamador a partir do FOV da câmera (`CameraAsset3dInstance::getFieldOfViewInRadians()`).
- `intersect(origin, ray, roots)` — pública, recebe um **conjunto de nós já escolhido** (sem broad phase); absorve toda a lógica posterior ao `find()`. Usada pelo gizmo, que a chama com as peças do overlay antes de cair no picking da cena principal (ver [rendering/filament.md §9](rendering/filament.md)).

Ambas fazem, por mesh: leva o segmento ao espaço local (direção não normalizada → t∈[0,1] válido mesmo com escala não uniforme), broad phase segmento×AABB (slab test sobre `getBoundingBox()`) e narrow phase **Möller–Trumbore** por triângulo; varrem TODOS os candidatos e retornam o `getId()` do mesh de **menor t** (mais próximo da origem), ou −1.

**O clique** (2026-11; §3.9 do handoff): o handler do bind do clique chama `requestPick(pixel, aditivo)`, que só registra o pedido. No `onFrameBegin`, se o predicado do `setPickingAllowed` deixar (o configurer o liga ao gizmo: o picking só roda sem ação de gizmo em curso), o selector calcula a origem, o raio (`MathUtils::calcScreenPixelRay` com a cópia da câmera e o `viewportSize()`, alcance 10000) e o cone (FOV × 0,5) e chama o `pick`: fase larga no `find` → espera do `future` → fase fina nas cópias → seleção (aditiva com o Shift esquerdo) → commit da cópia do `HighlightSet`.

**Estado da seleção e notificação** (2026-09-20): o sistema guarda a seleção corrente em `m_selectedObjects` (`set<Asset3dInstance<TransformType>*>`) e expõe `addSelected(node)`, `clearSelected()` e `getSelectionMedianPoint()` — este último delega a `MathUtils::centroid` (§4.17), o mesmo ponto de cálculo que o gizmo usa como pivô, sobre posições lidas em **world** (`getPosition(true)`). Desde 2026-11, a seleção guarda **cópias**: ela mantém vivas as cópias de raiz que possuem os nós selecionados e solta, no `onFrameBegin`, as marcadas para deleção (`isDeleted()`). O `addSelected` compara por id, porque cada `find` traz cópias novas.

Mudanças de seleção são publicadas por **callbacks**: `m_onSelectedObjectsChange` é um `vector<function<void(set<Asset3dInstance<TransformType>*>)>>` percorrido por `broadcastSelectionChange()`, chamado por `addSelected` e `clearSelected`. É assim que o `EditorSceneConfigurer` liga seleção → `GizmoSystem::setOperatingAssets` sem que o selector conheça o gizmo.

Duas características do disparo que importam para quem registra callback:
- `addSelected` só insere **e só notifica** quando o objeto ainda não está na seleção (`if(!contains)`);
- `clearSelected` notifica **sempre**, então um clique simples (que limpa e seleciona) emite duas notificações: primeiro com o conjunto vazio, depois com o novo. Até 2026-09-20 o `clearSelected` chamava `empty()` no lugar de `clear()` — só perguntava se o conjunto estava vazio e descartava a resposta, de modo que a seleção **nunca era esvaziada**; combinado com o guard do `addSelected`, isso fazia as notificações cessarem assim que o usuário reclicava num objeto já selecionado.

Limitações documentadas no header: escolhe o hit de **menor t** (mais próximo — implementado 2026-07-20); ainda **sem backface culling** (faces de costas contam como hit); `getUVS()` da implementação Filament ainda retorna vazio (decisão pendente).

### 4.13 `IBL` — `include/core/lightning/IBL.h`

Interface mínima de iluminação por imagem: `virtual bool load(const std::string& path) = 0` (arquivo ou diretório). Implementação: [FilamentIBL](rendering/filament.md).

### 4.14 `TransformUtils<TransformType>` — `include/core/utils/TransformUtils.h`

Fábrica estática de transforms por especialização de template: o core declara `static TransformType build()` **sem corpo genérico** e cada módulo concreto fornece a especialização (`TransformUtils<FilamentAsset3dTransform>::build()` em `filament/utils/FilamentTransformUtils.cpp`). É como a `main` constrói transforms sem saber o tipo concreto por trás.

**Armadilha**: `buildWithPosition/Rotation/Scale/build(p,r,s)` existem mas **ignoram os argumentos** (retornam `build()` puro) — não implementados.

### 4.15 `GizmoSystem<SceneType, TransformType>` — `include/editor/GizmoSystem.h`

Sistema de editor do **gizmo de transformação** (mover/rotacionar/escalar), agnóstico, derivado de `SceneScopeSystem`. Desde 2026-11 (DV-30) roda na **`SceneThread`** e trabalha sobre **cópias**. As peças vivem na **cena de overlay do renderer** (cena + view separadas, compostas por cima da cena 3D — por isso o gizmo nunca é ocluído pela geometria e fica fora do picking da cena principal), que virou um recurso genérico do `FilamentSceneRenderer` (`getOverlayScene()`); o gizmo cria as peças nela por comando. A base cuida da lógica e da matemática (tudo GLM); a implementação concreta (`FilamentGizmoSystem`, [rendering/filament.md §9](rendering/filament.md)) fornece **2 virtuais**: `createPart(data, materials)` (o `create` na cena de overlay) e `viewportSize()` (a cópia do `ViewportConfig`).

- **Composição**: 9 peças (um `GizmoPart` = `Asset3dData` + materiais, por eixo × modo — enum `GizmoAction` MOVE/ROTATE/SCALE × X/Y/Z), entregues no construtor (`GizmoParts`, move-only). O **`createGizmo(overlayScene)`**, chamado pela tarefa de setup da `SceneThread`, monta uma raiz (`gizmo_root`) com os clones das 9 peças como filhas — cada peça com o nome do slot e o slot na frente do nome dos seus materiais (DV-34) — e faz **um** `create` na cena de overlay. Depois, um `find` com espera traz a cópia profunda da raiz, e as peças são achadas nela pelo nome. Funções livres no namespace: `toString(GizmoAction)`, `operator<<`, `axisOf(GizmoAction)` (eixo de mundo unitário).
- **Ciclo**: o `onFrameBegin` (na `SceneThread`) mede, escala e aplica o arrasto sobre as cópias; os commits do update (a raiz e os selecionados) vão num lote, para nenhum objeto descolar dos outros num frame (D43). O renderer instancia as peças no flush, fora do frame GPU — o que é **obrigatório**, porque o commit das MaterialInstance do Filament acontece no `beginFrame` — e desenha o overlay depois da cena.
- **Picking dos eixos**: `intersectGizmo(camPos, ray, coneHalfAngle) → optional<GizmoAction>`. Um `ObjectSelectorSystem` interno varre a **cópia da raiz** (com as peças), sem `find` nem espera; o id da folha (mesh) atingida é casado **direto** num mapa `id→GizmoAction` (`m_meshToAction`, montado sobre a cópia no `createGizmo`) — sem subir a hierarquia, então é imune à estrutura da árvore.
- **Escala em tela**: `calcGizmoScaleFactor(size)` — altura de mundo para o gizmo ocupar a fração `size` da viewport (escala linear pela distância câmera↔root; a câmera é a cópia emprestada da navegação, por `setCamera`, e o tamanho da viewport vem do `viewportSize()`).
- **Drag**: `dragDistanceOnAxis(axis, camPos, ray, objPos)` — deslocamento assinado ao longo do eixo pelo algoritmo do ponto mais próximo entre duas retas (raio × eixo infinito). Retorno **absoluto** (o chamador guarda o valor do mouse-down como grab offset).
- **Input** (2026-11, DV-40): `onPointerMove(evento)` refaz o raio do arrasto, e `onPointerButton(evento)` trata o botão esquerdo — pressionar acha a peça e começa a ação, soltar termina. Os dois são chamados pelos handlers dos binds, no flush da `SceneThread`, e o bind do gizmo vem antes do bind do selector (o gizmo trata o clique primeiro). O `digestInput(SDL_Event)` e o `#include <SDL.h>` saíram. `getCurrentGizmoAction() → optional<GizmoAction>` diz se um arrasto está em curso; o predicado do picking (`setPickingAllowed`, §4.12) o usa para não disparar o picking da cena enquanto o gizmo está ativo.
- **Alvos**: `setOperatingAssets(vector<Asset3dInstance*>)` define sobre quem o gizmo opera — as **cópias** selecionadas, indexadas por id em `m_operatingAssets` — e posiciona o gizmo no ponto médio da seleção (DV-33). Quem chama é o callback de seleção que o `EditorSceneConfigurer` registra no `ObjectSelectorSystem` (§4.12).

**Aplicação da transformação — múltiplos objetos** (2026-09-20). `applyGizmoTransforms` deixou de manipular posição/rotação/escala em separado (onde rotação e escala atingiam só `m_operatingAssets.begin()`) e passou a compor **uma matriz de delta em torno de um pivô**:

```
Mi      = T(pi) · Δ · T(-pi)
world'i = Mi · world0i
```

- `Δ` é o delta do drag: `translate(eixo · distância)`, `mat4_cast(angleAxis(ângulo, eixo))` ou `scale(fator no eixo)` — cada operação só monta `Δ`, e **um único loop** aplica em todos os alvos via `setWorldMatrix` (§3).
- `world0i` é o **snapshot** do mouse-down: `m_initialWorldMatricesOperatingAssets` (`map<int, mat4>`) guarda a world matrix inteira, o que dispensa snapshots separados de rotação e escala.
- `pi` é o pivô, e **é só ele que muda entre os dois modos** — a flag `m_indiviualTransformApply` (`get/setIndiviualTransformApply`, default `false`, ainda sem input ligado): `false` = pivô comum (o centroide da seleção, em `m_groupPivot`), `true` = cada objeto é seu próprio pivô (a translação de `world0i`). No modo comum os objetos **orbitam** o centro na rotação e se afastam/aproximam dele na escala; no individual, cada um gira/incha no lugar.
- O pivô e o snapshot ficam **congelados** até o mouse-up: recalcular o pivô a cada frame realimentaria o drag (o grupo fugiria do cursor).
- Para translação os dois modos coincidem, e não por aproximação: `T(p) · T(d) · T(-p) = T(d)`, o pivô se cancela.
- ⚠️ **A escala virou multiplicativa**: `scale' = scale0 · (1 + d/d0)`, contra a soma a um valor absoluto (`scale0 + d/d0`) de antes. É o que a composição de matrizes impõe, e muda a sensibilidade do arrasto conforme o tamanho do objeto.
- Escrever em matriz é também o que permite **escala não-uniforme sobre objetos rotacionados** sem perda: o resultado pode conter *shear* (ângulos internos deixam de ser retos), que não tem representação em T/R/S e se perderia numa decomposição.
- Sobras: `startingTurningObjectRotation` e `startingSizeObjectScale` continuam preenchidos no mouse-down (a partir do primeiro alvo) mas **não são mais lidos** por ninguém.

### 4.16 `EditorNavigationSystem<Transform>` — `include/editor/systems/EditorNavigationSystem.h`

Câmera FPS do editor, extraída da `main` em 2026-08-16. Desde 2026-11 é **template sobre o transform** (DV-41), roda na **`SceneThread`** e é a **dona da cópia da câmera** (DV-43), que empresta ao selector e ao gizmo (`getCamera()`).

- **Entrada pelos binds** (DV-40): `onLookToggle(evento)` (botão direito; o valor diz se pressionou ou soltou), `onLook(evento)` (o delta do mouse, que só vira olhar com o direito segurado; `VELOCITY_LOOK`, `MAX_PITCH`) e `onMovement(direção, evento)` (W/S/D/A/Espaço/Ctrl esquerdo; enum `NAVIGATION_MOVEMENTS`). Rodam no flush da `SceneThread` e só ajustam as flags e o yaw/pitch.
- **`onFrameBegin(dt)`** integra o movimento com o `dt` da `SceneThread` e, com o direito segurado, grava na cópia da câmera o local inteiro (`inverse(lookAt(eye, alvo, up))`) e o alvo, e comita no lote do update. O local inteiro porque o selector e o gizmo tiram o raio do `getWorldMatrix` da mesma cópia. O callback → `setCameraState` saiu (D34).
- **Posição inicial** (DV-50): ao receber a cópia (`setCamera`), grava o `offsetEye`/`offsetCenter` de sempre e comita uma vez, no lugar do `setCameraState` da `main` antiga.
- **Dívida**: a orbitação só acontece com o **botão direito** pressionado, apesar do nome `left_button_down` (mantido de propósito, §3.11 do handoff).

### 4.17 `MathUtils` — `include/core/utils/MathUtils.h`

Utilitários geométricos estáticos, header-only, sem estado — o núcleo matemático que editor e systems compartilham em vez de reimplementar.

- `calcScreenPixelRay<TransformType>(camera, pixel, viewportSize, length) → vec3` — unprojection do pixel: viewport → NDC → clip → mundo por `inverse(proj · inverse(world))`, usando **dois depths** do mesmo pixel para ser imune à convenção de z da projeção (NO/ZO); orienta o resultado para a frente da câmera e escala pelo alcance. A câmera entra pelo contrato agnóstico (`CameraAsset3dInstance`), nunca pela view do renderer.
- `centroid(const vector<vec3>&) → vec3` (2026-09-20) — média aritmética dos pontos (o "median point" do vocabulário de editores, não a mediana estatística). Conjunto **vazio devolve a origem**, sem dividir por zero. Ponto único de cálculo do pivô de um conjunto: usado pelo `ObjectSelectorSystem::getSelectionMedianPoint` (§4.12) e pelo `GizmoSystem` ao congelar `m_groupPivot` no início do drag (§4.15).

### 4.18 `EditorUIController<SceneType, TransformType, UIRendererType>` — `include/editor/systems/EditorUIController.h`

Controller da UI do editor (2026-09-23), header-only. Hoje só **popula a treeview de objetos da cena**, mas a intenção é concentrar a UI do editor em geral — por isso recebe o `UIInstance`, e não um elemento específico. É um `SceneScopeSystem` por enquanto; "controller" como conceito próprio da engine é uma possibilidade futura.

- **Parâmetros explícitos**: `SceneType` (cena concreta, recebida pelo construtor), `TransformType` (o label vem do `name` de `Asset3dInstance<TransformType>`, base comum de raízes **e** meshes — um cast para o `AssetType` deixaria as meshes sem label) e `UIRendererType`.
- **Construção**: `EditorUIController(SceneType*, UIInstance<UIRendererType>*, int sceneTreeId)`. O id da tree só é definitivo depois do `root->draw()` (todo `draw()` gera id novo), e a tree precisa estar registrada com `UIInstance::registerComponent` (§5.5). O `configureUI` do `EditorSceneConfigurer` faz as duas coisas e então registra o controller com `addSystem`, antes do `start()`.
- **`postInit()`**: busca a tree com `getElementById(sceneTreeId)` e faz `dynamic_cast` para `UITreeElement<UIRendererType, Node*>*`. Depois percorre o `getAll()` da cena recebida no construtor e, para cada raiz, cria o nó e desce recursivamente pelos `children` (`populateSceneTree`, privado). O `data` de cada nó é o próprio `Node*`; se o cast para `Asset3dInstance<TransformType>` falhar, o nó entra com label vazia. Devolve `false` se a cena for nula ou se a busca da tree falhar.
- **Regra de design**: a UI não observa a cena — ver [ARCHITECTURE.md §8](ARCHITECTURE.md). A API para as mudanças em runtime (adição, remoção e atualização explícitas) ainda não existe.
- **Threading**: o `postInit` roda na render thread. A tree não tem lock, e as mudanças em runtime virão de handlers na thread do CEF.
- **Custo**: cada `createNode` reenvia a árvore inteira ao React, então popular N nós manda N mensagens, cada uma com a árvore acumulada até ali.

## 5. UI abstrata — `include/core/ui/`

A UI do core é totalmente template sobre `UIRendererConcept`, então os widgets abstratos não conhecem CEF nem Filament.

### 5.1 `UIRenderer<R>`

Contrato do renderer de UI. `R` é o **renderer gráfico da engine host** (`RendererType = R`) — a UI final precisa desenhar "dentro" da engine, e esse parâmetro formaliza isso.

| Membro | Papel |
|---|---|
| `start()/stop()` | o launch e a descida da UI (puros; DV-45) |
| `sendInputEvent(const InputEvent&)` | entrega input agnóstico (default vazio); desde 2026-11 roda na thread da UI, chamado pelo handler do bind bruto |
| `nextElementId()` | gera ids sequenciais de elementos |
| `registerElement(id, UIElementHandler)` / `getElement(id)` | registro id→handler usado para rotear eventos vindos da UI concreta de volta aos objetos C++ |

**Saíram em 2026-11** (D44): o `update()` (upload da textura) e o `render(R*)` (desenho da UI). São do `UISurface`, um objeto do renderer: a UI só entrega os frames (ver [ui/cef.md §4](ui/cef.md)).

**Armadilha**: `registerElement` usa `map::emplace` — registrar duas vezes o mesmo id não substitui o handler.

### 5.2 `UIElement<URT>` e o sistema de eventos

Base de todo widget. Estado: `m_uiRenderer` (raw, não-dono), `m_parentId`, `m_currentId` (inicia `EMPTY_ELEMENT_ID = -1`).

- `draw(parentId, line, column, lineSpan, columnSpan) → id` — virtual; a base obtém id do renderer e **se registra** (`registerElement(id, UIElementHandler(this))`). Subclasses concretas sobrescrevem para também materializar o widget na tecnologia de UI (ex.: gerar JSON→JS no CEF) e **devem chamar a base**.
- **Eventos por nome** (stringly-typed): `registerEvent(nome, cb)` guarda `function<void(URT*, int id, string value)>` em um mapa; `invokeEvent(nome, value)` dispara. Nomes usados hoje: `"click"`, `"changeValue"`. O caminho de volta (UI concreta → `invokeEvent`) passa pelo `UIElementHandler`.
- `isFoccused()` puro (sic — typo mantido no código).
- **Objeto da `UIThread`** (2026-11, DV-46): `UIElement` deriva de `EngineThreadBounded`, com a `UIThread` como dona. A cópia é mínima (o id e o pai, mais os dados de cada widget concreto); os eventos ficam no original. O `applyChanges` é virtual por elemento: lê os dados da cópia e chama a ponte da tecnologia de UI (no CEF, `updateElement`). Numa cópia, os setters só guardam o dado.

**Ownership** (2026-11): os painéis possuem os filhos (`unique_ptr`, §5.3) e o `UIInstance` possui a raiz. Os elementos são montados na tarefa de setup da UI, que roda no `ui_ready` (D65).

### 5.3 `UIPanelElement<URT>` — layout em grid

Container com filhos posicionados em grade: cada filho entra como `PanelGridCell{element, line, column, lineSpan, columnSpan}` via `addChildComponent(...)`. Desde 2026-11 o painel **possui** os filhos: a célula guarda um `unique_ptr`, e o `addChildComponent(unique_ptr, ...)` devolve o ponteiro emprestado. O `draw()` da base: chama `drawContainer(...)` (puro — a subclasse cria o container concreto) e então desenha cada filho passando `m_currentId` como `parentId` do filho — é assim que a árvore de UI se forma. O frontend interpreta line/column/spans como CSS grid (ver [ui/cef.md §5](ui/cef.md)).

### 5.4 Widgets abstratos

| Classe | Contrato puro | Lógica na base |
|---|---|---|
| `UITextElement` | `getText()`, `setText(string)` | — |
| `UITextInputElement(label)` | `getText()`, `updateInput(text)` (protegido) | `setText()` = `updateInput` + `notifyChange`; lista `onTextChange` de callbacks |
| `UICheckBoxElement` | `isChecked()`, `setChecked(bool)` | lista `onCheckValueChange` (não usada pela base ainda) |
| `UIComboBoxInputElement` | `addOption(key,label)`, `getSelectedOption()`, `updateInput(key)` (protegido) | `setSelectedOption()` = `updateInput` + `notifyChange`; lista `onSelectValueChange` |
| `UIButtonElement` | — (não-abstrata) | `onClick()` percorre `onClickCallbacks` — mas o fluxo real usa `registerEvent("click", ...)` |
| `UITreeElement<URT, DataType>` | `redrawTree()` (protegido) — envia a árvore inteira à UI concreta | guarda os nós (`m_nodes`) e é a **fábrica** deles: o struct aninhado `UITreeComponentNode` (`children`, `label`, `id`, `data`) tem construtor privado. `createNode(label, data, parentId=-1)` → `optional<nó>` (vazio se o pai não existe); `updateNode(label, data, nodeId)` → `bool`; `removeNode(nodeId)` → `bool`; `getNode(nodeId)` → `optional<nó>`. Nós voltam **por cópia**; ids vêm de um contador crescente, sem reaproveitar; toda alteração bem-sucedida chama `redrawTree()` |
| `UITabElement` | vazio (placeholder) | — |

### 5.5 `UIInstance<URI>` — o "documento" de UI

Representa uma UI montada sobre um renderer. `start()`: cria a raiz via **factory method** `createRoot()` (puro — a implementação concreta decide o painel raiz), a possui (`unique_ptr`) e chama `root->draw()`. Desde 2026-11 (DV-45) ele **não** chama mais o `start()` da UI, que virou o launch e é da `main`; quem chama o `UIInstance::start()` é a tarefa de setup do `ui_ready`. Mantém (parcialmente implementado) um registro `id → UIElement*` (`getElementById`, `registerComponent` — este com bug latente: usa `map::insert(k, v)` em vez de `emplace`, e nada o chama hoje).

### 5.6 `UIElementHandler` — type erasure

Guarda `void* m_elementPtr` + `std::type_index`. O template `invokeEvents<T>(evento, valor)` (definido no fim de `UIElements.h`) faz `static_cast` de volta para `UIElement<T>*` e chama `invokeEvent`. Permite que o `UIRenderer` (que não conhece os tipos dos widgets) roteie eventos vindos da tecnologia de UI para os objetos certos. **Não há verificação do `type_index` no cast** — o chamador é responsável por usar o `T` correto.

### 5.7 `UIThread` — `include/core/ui/UIThread.h` (2026-11)

A thread da UI, agnóstica (DV-44): `UIThread : UnmanagedEngineThread` (§11). O laço é do backend de UI: ele agenda as bombadas na thread de UI dele (`schedulePump()`) e chama `pumpOnce()` de lá.
- Na primeira bombada: `bindCurrent` e `firstPump()` (no CEF, o browser nasce aqui).
- Em toda bombada: `flush` → `update`. O `update` é vazio: a entrada chega por invoke (o bind bruto), e os callbacks do backend rodam fora da bombada.
- Na descida (`requestStop()`, chamado pelo `stop()` do backend), a última bombada faz o flush final, quebra as promises, chama o `cleanup()` e solta o `bindCurrent`, sem reagendar.
- No `ui_ready`, o backend chama `onUIReady()`, e as tarefas de setup rodam uma vez, fora do flush (D65).

Os `UIElement`s são objetos desta thread; ela não tem systems. Implementação: `CEF_Filament_UIRendererThreaded` ([ui/cef.md §3](ui/cef.md)).

## 6. Input — `include/core/input/`

- **`INPUT_KEYS`** (`uint16_t`): letras/números usam o próprio valor ASCII (parse trivial); especiais ≥ 256; mouse ≥ 400 (`MOUSE_LEFT/RIGHT/MIDDLE`); gamepad ≥ 500. `KEY_UNKNOWN = 0`.
- **`INPUT_KEY_STATES`**: `NONE / DOWN / PRESSED / UP`. Convenção atual: ausência da tecla no mapa = "sem mudança neste frame" (o rastreio de modificadores do CEF depende disso).
- **`INPUT_ANALOGS`**: `MOUSE`, `MOUSE_WHEEL`, sticks — valores `glm::vec2`.
- **`InputEvent`**: snapshot por frame — `unordered_map<INPUT_KEYS, INPUT_KEY_STATES> keys` + `unordered_map<INPUT_ANALOGS, vec2> analogs`.
- Conversões livres em `core/src/input/InputEnums.cpp`: `inputKeyToChar` e `inputKeyToVirtualKey` (Windows VK).

**Binds** (2026-11; §3.12 do handoff, DV-38) — todos são `EngineThreadBounded` da **`ViewThread`**, que possui as ações e a pilha de contextos:
- **`InputAction`**: o tipo (`BUTTON`, `AXIS_1D`, `AXIS_2D`) e o **`ActionState`** (valor + fase: `STARTED`, `ONGOING`, `TRIGGERED`, `COMPLETED`).
- **`InputBinding`**: a entrada (uma tecla, um eixo ou o **bruto**, que recebe o `InputEvent` inteiro do frame); os modificadores exigidos (Ctrl, Shift, Alt; casam por subconjunto dos pressionados); o gatilho opcional (`PRESSED` dispara ao pressionar, `RELEASED` ao soltar; sem gatilho, dispara em todo frame com valor); os processadores (dead zone, negar, escalar); o id da ação; o **handler** e a **thread de destino**.
- **`InputContext`**: prioridade, consumo e os bindings que possui, com a tabela de busca (entrada, modificadores) → bindings, refeita no `applyChanges`. Nesta refatoração nenhum contexto consome, e os binds padrão ficam num contexto só (DV-53).
- **Eventos** (filhos de `EventType`): `InputActionEvent` (valor, fase, posição do ponteiro e teclas pressionadas) e `RawInputEvent` (a entrada do frame).

**Fluxo**: o `SDLFilamentView::PollEvents` (na `ViewThread`) traduz o SDL pelo `SdlInputTranslator` (o único lugar com tipos do SDL) → a `ViewThread` atualiza o estado bruto (teclas pressionadas e ponteiro, atuais e anteriores) → percorre a pilha → cada binding que dispara faz `invoke(handler, evento)` na thread de destino, se ela ainda aceita comandos (DV-51). Os handlers só repassam o evento ao system (DV-40). Os binds padrão (botão direito, W/S/D/A/Espaço/Ctrl, mouse, botão esquerdo para o gizmo e a seleção, bruto para a UI) são criados pelo `EditorSceneConfigurer::createDefaultBinds`, na tarefa de setup da `ViewThread` (§10). Pendente: o foco da UI e o consumo de eventos (P15). O `InputEvent` do frame continua guardando só o último estado de cada tecla: um pressionar e um soltar no mesmo frame colapsam (é a causa conhecida do drag do gizmo ficar preso).

## 7. Stubs do core (não usar sem consertar)

- `include/core/scene/SceneFactory.h` — **não está mais quebrado** (2026-09): hoje é `template<SceneConcept SceneType> class SceneFactory` com `virtual SceneType* build() = 0`, sintaxe válida. Continua **sem nenhuma implementação** e **sem `#pragma once`**. A `main` já o inclui. Papel: **construir** a cena (complementar ao `SceneConfigurer` do §10, que só ajusta uma cena pronta).
- `include/core/ui/UIEvenetsManager.h` — stub vazio (typo no nome do arquivo/classe `UIEventsManager`).
- `core/src/ui/elements/UIElements.cpp` e `UIElementHandler.cpp` — vazios/1 linha, fora do build.
- `core/src/scene/Scene.cpp` — 3 linhas, praticamente vazio (a Scene é template/header-only); está no `target_sources`.
- `filament/data/assets/IO/FilamentSceneDTOMapper.cpp` — **stub novo e quebrado** (2026-08): `.cpp` com `#pragma once` contendo um template, `typname` em vez de `typename`, corpo de classe sem `;` e uso de `FilamentInstanceFactory` sem include. Fora do build.
- `include/core/data/DTOs/DTO.h` — **órfão** (2026-08): struct `DTO` com `std::type_index m_entityTypeId` e `vector<DTO> children`. **Ninguém a inclui** e nenhum DTO real deriva dela; além disso `std::type_index` não é default-construtível (a struct não teria construtor default) e um `vector` de valores faria slicing — exatamente o que a hierarquia real evitou usando `vector<unique_ptr<...>>`. É um desenho abandonado, não a base dos DTOs.

## 8. Persistência de cena — `include/core/data/assets/IO/` e `include/core/data/DTOs/`

Camada adicionada em 2026-08 (commits `498e468`→`3f20c2f`). A separação de papéis é o ponto central: **três peças, três responsabilidades, nenhuma conhece as outras duas por inteiro**.

```
Scene ──► SceneDTOMapper ──► SceneDTO ──► SceneSerializer ──► arquivo
       (conhece Scene e DTO)         (só DTO e path; NÃO conhece Scene)
```

### 8.1 Os DTOs (`core/data/DTOs/`)

Espelham as entidades, mas **sem template e sem backend** — só dados e GLM:

| DTO | Espelha | Campos próprios |
|---|---|---|
| `SceneDTO` | a cena inteira (raiz do arquivo) | `schemaVersion` (default 1), `id`, `IblDTO{path, intensity}`, `vector<unique_ptr<MaterialDTO>> materials`, `vector<unique_ptr<Asset3dInstanceDTO>> instances` |
| `Asset3dInstanceDTO` | `Asset3dInstance` | `id`, `name`, `localTransform` (**local**, não world — a hierarquia está em `children`), `visible`, `children` |
| `MeshAsset3dInstanceDTO` | `MeshAsset3dInstance` | `positions`, `normals`, `uvs`, `indices`, `boundsMin/Max`, `materialName` |
| `CameraAsset3dInstanceDTO` | `CameraAsset3dInstance` | `eye`, `target` |
| `MaterialDTO` → `MPBRLitMaterialDTO` | `MaterialData` → `MPBRLitMaterialData` | `name`; fatores PBR + 5 `optional<TextureInfoDTO>` |

Decisões registradas nos próprios headers: os filhos entram por **ponteiro** (vetor de valores faria slicing, já que a hierarquia é polimórfica); o **`embeddedData`** de `TextureInfo` ficou **fora** do `TextureInfoDTO` (textura embutida não sobrevive ao round-trip); a **câmera entra em `SceneDTO::instances`**, não em campo próprio, apesar de hoje não ser nó da cena; **luzes ainda não entram** em lugar nenhum.

**Atalho consciente**: a geometria está embutida em cada `MeshAsset3dInstanceDTO`. Quando existir um cache/manager de `Asset3dData`, isso vira uma referência por id e a geometria sai do DTO de instância.

### 8.2 `SceneSerializer` — o facade de formato

```cpp
virtual bool save(const SceneDTO& scene, const std::string& path) = 0;
virtual std::optional<SceneDTO> load(const std::string& path) = 0;
```

**Fala apenas em DTO e path.** Nenhum tipo da lib concreta aparece na interface — nem no header da implementação. Duas implementações:

- **`DummySceneSerializer`** (`core/src/data/assets/IO/`) — verificação: `save()` despeja o DTO inteiro no stdout e devolve `true`; `load()` devolve sempre `std::nullopt`. Serve para conferir o que os mappers produzem, sem tocar disco.
- **`FlatBuffersSceneSerializer`** (`flatbuffers/`) — o schema (`flatbuffers/resources/scene.fbs`), o `scene_generated.h` e o runtime ficam **todos dentro do `.cpp`**. O formato tem `file_identifier` `"LSCN"` e um `schema_version` gravado: conteúdo que não seja nosso, ou de geração que a build não saiba ler, **falha o load** em vez de ser interpretado errado.

### 8.3 Os mappers — Scene ↔ DTO

`SceneDTOMapper<Asset, Transform, Factory, UIRenderer>` (mesmos 4 parâmetros da `Scene`) é um **registry de mappers por tipo**:

- `registerMapper(Asset3dDTOMapper*)` — rejeita (`false`) se já houver mapper com o mesmo `getEntityTypeIndex()` **ou** o mesmo `getDTOTypeIndex()`. Guarda **ponteiro cru, não-dono**;
- `toDto(scene)` — chama o virtual puro **`buildBaseSceneDto(scene)`** (a parte que depende da cena concreta: id, IBL, materiais) e depois converte as raízes vindas de `Scene::getAll()`. **Sem uso desde 2026-11**: o Salvar roda na `UIThread` e chama o `buildBaseSceneDto` + o `buildInstace3dDtos(cópias)` sobre as cópias profundas do `find` das raízes (D59);
- `instanceToDto(Node*)` — resolve o mapper por **`typeid(*node)`** → `std::type_index` e desce recursivamente pelos `children`. Nó sem mapper registrado vira `nullptr` e é **silenciosamente descartado**;
- `Asset3dDTOMapper` (não-template) é o contrato por tipo de nó: `getEntityTypeIndex()`, `getDTOTypeIndex()`, `nodeToDto(Node*)` e `fromDto(const Asset3dInstanceDTO&) → Node*`.

**Estado real da funcionalidade** (verificado em 2026-09-19):

| Item | Situação |
|---|---|
| Escrita (save) | funciona ponta a ponta com o mapper dummy da `main` |
| Leitura (load) | funciona pelo `populateFromDto` (`fromDtoToData` → `scene->create`), chamado na tarefa de setup do renderer, que carrega o `default_scene.le` na subida (2026-11). O `fromDto` continua devolvendo `nullptr` em todo mapper implementado |
| `buildBaseSceneDto` | o `DummySceneDTOMapper` da `main` **repete literais** do IBL: a `Scene` não tem id, não conhece o IBL (é do `SceneRenderer`) e não guarda os `MaterialData` após instanciar |
| `materials` do `SceneDTO` | sai **vazio** — sem fonte de dados hoje |
| `uvs` do mesh | sai **vazio** — não há `cpuUvs` na instância Filament |
| Thread | o Salvar roda na `UIThread`, sobre as cópias profundas do `find` das raízes (D59): nada lê os originais de fora do renderer |
| Mapper Filament | só existe como stub quebrado (§7) — quem existe de verdade é o `DummySceneDTOMapper` dentro da `main.cpp` |

## 9. `View` — `include/core/view/View.h`

Abstração de janela/superfície, introduzida em 2026-08-31. Contrato mínimo:

```cpp
virtual bool Init() = 0;
virtual glm::vec2 getDimensions() = 0;
// 2026-11 (DV-36): o que a ViewThread precisa para ficar no core
virtual void* getNativeWindow() = 0;    // o handle nativo, que o renderer passa ao createSwapChain
virtual void Shutdown() = 0;            // destrói a janela (SDL_Quit)
virtual void PollEvents(InputEvent& frame, bool& quit, std::optional<glm::ivec2>& resized) = 0;
```

- **Desde 2026-11 a `View` é da `ViewThread`** (D47), que a possui (`unique_ptr`): o setup dela chama o `Init()` e publica o handle nativo e o tamanho antes do ready (D70); o update chama o `PollEvents()`, e o cleanup chama o `Shutdown()`. Toda chamada à janela acontece nessa thread.
- **`Init()` não é chamado no construtor da base** — durante a construção da base o tipo dinâmico ainda é `View`, então a chamada seria desvirtualizada para a pura e nunca chegaria ao override. Quem chama é o setup da `ViewThread`, com o objeto completo.
- **`getDimensions()` é a fonte da verdade do tamanho**, não os literais passados ao construtor: com `FULLSCREEN_DESKTOP` a janela assume a resolução do desktop e ignora o pedido. Esses valores alimentam o viewport, a aspect da projeção **e** o pixel→ray do picking — se divergirem, o clique erra o alvo. A `ViewThread` os publica, e o renderer e a UI os leem depois do `view.waitReady()`.
- **`PollEvents`** traduz o SDL pelo `SdlInputTranslator` e devolve à parte o pedido de saída (`SDL_QUIT`/fechar a janela) e o resize. O `void*` do handle nativo é atrelado à plataforma e ao par SDL × Filament; a ideia é abstraí-lo depois.
- Implementação: `SDLFilamentView` (§[filament.md](rendering/filament.md)), dona do `SDL_Init(SDL_INIT_VIDEO)` e da janela.

## 10. `SceneConfigurer<SceneType>` — `include/core/scene/SceneConfigurer.h`

Contrato de **configuração** de cena, introduzido em 2026-09-19. Desde 2026-11 (DV-52) recebe as threads, não a Scene:

```cpp
template<SceneConcept SceneType>
class SceneConfigurer { public: virtual void configure(ViewThread*, SceneThread*, UIThread*) = 0; };
```

A ideia é que "cena de editor" seja uma **configuração aplicada** a uma cena, não um tipo de cena — evitando a herança cruzada (um `EditorScene` teria de derivar da cena concreta do backend, amarrando editor a Filament). Complementar ao `SceneFactory` (§7), que **constrói**; o configurer só **ajusta**. O `configure` roda no passo 3 da subida, **antes de qualquer thread subir**, e só registra: a Scene e o tamanho da janela só existem dentro das tarefas de setup. O renderer chega pelo construtor do `EditorSceneConfigurer`. O `SceneType` ficou sem uso no `configure`.

`EditorSceneConfigurer<Scene, OverlayScene, Transform, Asset, Mesh, Factory, UIRenderer>` (em `include/editor/`) é a versão de editor. O `configure()`:
1. cria os quatro systems pelos factory methods (`getGizmoSystem`, `getWireframeSystem`, `getObjectSelectorSystem`, `getNavigationSystem`);
2. pega os ponteiros antes do `std::move` e liga seleção → gizmo (o callback `setOperatingAssets`) e o predicado do picking (`setPickingAllowed`: sem ação de gizmo em curso);
3. faz o `addSystem`: o wireframe no renderer; o gizmo, a seleção e a navegação na `SceneThread`, nessa ordem;
4. diz à `ViewThread` de quem é o `ViewportConfig` (`setViewportOwner(renderer)`);
5. registra as tarefas de setup:
   - **view**: `createDefaultBinds` — os binds padrão (§6), num contexto só;
   - **render**: `loadScene3dInstances` (carrega `default_scene.le`: `populateFromDto` → `create`) + `setupRenderThread`;
   - **scene**: o `attachTo` do selector na Scene + `setupSceneThread`;
   - **ui** (no `ui_ready`): `setupUIThread` + `configureUI` (os painéis e os botões Carregar, Deletar e Salvar).

As partes com tipos do backend ficam em três virtuais puras que o `FilamentEditorSceneConfigurer` implementa: `setupRenderThread(view, wireframe)` (`IblConfig`, `DirectionalLightConfig`, `ViewportConfig` e `UISurface` com o tamanho da `ViewThread`, `HighlightSet` e o resto do wireframe), `setupSceneThread(selector, gizmo, navigation)` (os finds das cópias da câmera, do `ViewportConfig` e do `HighlightSet`, e o `createGizmo`) e `setupUIThread()` (o find da cópia do `UISurface`). Os demais factory methods (`createPanel/createText/createTextInput/createButton`, `getUIRenderer`, `getUIInstance`) também são puros.

> ⚠️ **Pendências**: o header ainda cita `FilamentAsset3dTransform` (no Carregar), furando a camada; IBL, a cena padrão, o material do wireframe e os 9 FBX do gizmo estão **hardcoded** nos configurers — inclusive paths em `C:/Users/pixqu/Downloads/`. Ver [ARCHITECTURE.md §5](ARCHITECTURE.md), itens 4 e 11.

## 11. Threading — `include/core/threading/` (2026-11)

O modelo de threads donas da refatoração (visão transversal em [ARCHITECTURE.md §4](ARCHITECTURE.md); desenho completo em [architecture/threading/HANDOFF-FINAL-v2.md](architecture/threading/HANDOFF-FINAL-v2.md); desvios em [architecture/threading/DESVIOS.md](architecture/threading/DESVIOS.md)).

**`EngineThread`** — a thread de longa duração.
- **Comandos** (produtoras, de qualquer `EngineThread`): `enqueue(CommitCommand | CreateCommand | DestroyCommand | FindCommand | EventCommand)`, `enqueueBatch(lote)` (uma trava só) e `invoke(handler, evento)` (o handler roda nesta thread, no passo 5 do flush). Uma fila por tipo e por produtor, cada produtor com o seu mutex. Depois do `stop()`, o enqueue é descartado com assert em Debug (D54); `isAcceptingCommands()` diz se ela ainda aceita.
- **Lote de saída**: `queueCommit(cópia)` junta os commits do update, e `sendQueuedCommits()` manda um `enqueueBatch` por thread dona, para nenhum objeto descolar dos outros num frame (D43, DV-32).
- **Configuração** (antes do primeiro launch, sem lock): `addSystem(unique_ptr<SceneScopeSystem>)` (a base só guarda; quem chama os hooks é a thread específica, D63) e `addSetupTask(função)` (roda no fim do setup; na UI, no `ui_ready`).
- **Registro**: cada original se registra na dona com um id do contador dela (`allocateId`, atômico; o `create` pré-aloca o da raiz); `findObject(id)` e `markedForDeletion()` são da dona.
- **`flush()`** (§4 do [ARCHITECTURE.md](ARCHITECTURE.md)), antes de cada `update()`.
- **`ThreadRegistry`**: registro global; `current()` é `thread_local`. Toda `EngineThread` nasce antes do primeiro launch (DV-02): os slots de produtor são montados no registro, e criar uma depois é assert.

**`ManagedEngineThread`** (laço próprio): `launch()` → `setup()` → tarefas de setup → ready → laço de pré-início com flush (D67) → `start()` → laço `flush(); update(dt); sleep 1 ms` → `stop()` (flush final, promises quebradas, `cleanup()`). Filhas: `ViewThread`, `SceneRenderer` e `SceneThread`. **`UnmanagedEngineThread`** (laço alheio): `pump(dt)` = `flush(); update(dt)`. Filha: `UIThread` (§5.7).

**`EngineThreadBounded`** — a base dos objetos de runtime (§3.8).
- **Original**: registrado na dona; só ela o toca (R1). Tem um flag de deleção compartilhado com as cópias (D57).
- **Cópia**: sai pelo `find` (com a afinidade de quem pediu, na subárvore inteira) ou pelo `copy()` de um commit; guarda o handle do original e volta para ele por commit (`commitAsync`, que leva uma cópia própria; `commitSync`, que espera). Numa cópia, nada toca o backend (R19). `isDeleted()` = o flag local ou o compartilhado, e nunca dispara assert (R4).
- **`copy()`** (na dona; profunda nos assets) e **`applyChanges(cópia, FlushAccess)`** (na dona, no passo 3 do flush; compara antes de aplicar, D37). O `FlushAccess` é uma passkey que só a `EngineThread` constrói (D40).
- **`destroy()`**: sempre comando; numa cópia, liga o flag local na hora (D23).
- **Verificação de acesso** (D58, DV-55): em Debug, o `LITE_CHECK_ACCESS()` nos acessores de estado chama o `checkAccess()`: a afinidade (a thread atual é a da afinidade do objeto; uma cópia ainda sem afinidade só tem a deleção verificada) e a deleção. Some com `NDEBUG`. Ainda não há isenção para os caminhos legítimos (o `applyChanges` lendo uma cópia de outra afinidade, a destruição lendo um objeto marcado) — redesenho pendente, de alta prioridade.

**`SceneThread`** (`include/core/scene/SceneThread.h`): o `update` chama só o `onFrameBegin` e o `onFrameEnd` dos systems e manda o lote de commits. Não é dona de nenhum original: guarda cópias.

**`ViewThread`** (`include/core/view/ViewThread.h`): dona da `View` e dos binds (§6, §9). O update chama o `PollEvents`, levanta o pedido de saída (`waitForQuitRequest()`, que a `main` espera), cuida do resize (pede a cópia do `ViewportConfig` ao renderer depois do start, sem esperar, e comita nela o tamanho novo) e roda os binds.
