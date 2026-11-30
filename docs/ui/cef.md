# LiteEngine — Módulo de UI: CEF (+ React)

> Parte da [documentação de arquitetura](../ARCHITECTURE.md). Interfaces do core: [core.md §5](../core.md).

Implementação concreta da UI usando **CEF (Chromium Embedded Framework)** em modo offscreen (windowless): o Chromium renderiza uma página React em memória e o resultado é composto por cima da cena 3D como textura Filament. Código em `CEF/**` (fontes + frontend web) e `include/CEF/**` (headers). Classes no namespace `lite`, exceto `CEF_UIApp` e `CEF_UIRenderProcessHandler` (global).

**Nota de acoplamento**: este módulo é deliberadamente "CEF **+ Filament**" (os nomes dizem isso: `CEF_Filament_...`). A parte CEF (browser, IPC, input) seria reutilizável com outro renderer. Desde 2026-11 a composição final (textura/quad/view) **saiu desta classe** para o `UISurface`, um objeto do renderer ([rendering/filament.md §2](../rendering/filament.md)): a UI só entrega os frames; o acoplamento que sobra é o tipo `UISurface::Frame` e o `RendererType = filament::Renderer`.

> **2026-11 — refatoração das threads**: as §1–§9 foram atualizadas. A classe central é a `UIThread` da CEF (tudo na `TID_UI`), e a main é a dona dela. Desenho completo em [architecture/threading/HANDOFF-FINAL-v2.md](../architecture/threading/HANDOFF-FINAL-v2.md) (§3.14).

## 1. Mapa de implementação — interface do core → classe CEF

| Interface / template do core | Implementação CEF | Papel | Arquivos |
|---|---|---|---|
| `lite::UIThread` (→ `UnmanagedEngineThread`) e `lite::UIRenderer<filament::Renderer>` | `lite::CEF_Filament_UIRendererThreaded` | a thread da UI (bombada na `TID_UI`) e o renderer de UI (satisfaz `UIRendererConcept`, `RendererType = filament::Renderer`) | `include/CEF/ui/CEF_Filament_UIRendererThreaded.h` + `CEF/ui/CEF_Filament_UIRendererThreaded.cpp` |
| `lite::UIInstance<CEF_Filament_UIRendererThreaded>` | `lite::CEF_Filament_UIInstance` | documento de UI; implementa o factory method `createRoot()` | `include/CEF/ui/CEF_Filament_UIInstance.h` (header-only) |
| `lite::UIPanelElement<URT>` | `lite::CEF_UIPanelElement` | container grid — implementa `drawContainer()` | `include/CEF/ui/elements/CEF_UIElements.h` + `CEF/ui/elements/CEF_UIElements.cpp` |
| `lite::UITextElement<URT>` | `lite::CEF_UITextElement` | texto — implementa `draw/setText/getText` | idem |
| `lite::UITextInputElement<URT>` | `lite::CEF_UITextInputElement` | input de texto — implementa `draw/getText/updateInput` | idem |
| `lite::UICheckBoxElement<URT>` | `lite::CEF_UICheckBoxElement` | checkbox — implementa `draw/isChecked/setChecked` | idem |
| `lite::UIComboBoxInputElement<URT>` | `lite::CEF_UIComboBoxInputElement` | combo — implementa `draw/addOption/getSelectedOption/updateInput` | idem |
| `lite::UIButtonElement<URT>` | `lite::CEF_UIButtonElement` | botão — implementa `draw` (com label) | idem |
| `lite::UITreeElement<URT, DataType>` | `lite::CEF_UITreeElement<DataType>` | treeview — implementa `draw` e o hook `redrawTree()` (a base do core guarda os nós e gera os ids) | `include/CEF/ui/elements/CEF_UIElements.h` (header-only: é template) |
| — (infra CEF, sem contraparte no core) | `CEF_UIApp` (`CefApp`) | bootstrap dos processos CEF | `include/CEF/CEF_UIApp.h` + `CEF/CEF_UIApp.cpp` |
| — (infra CEF) | `CEF_UIRenderProcessHandler` (`CefRenderProcessHandler`) | lado renderer-process do MessageRouter | `include/CEF/ui/CEF_UIRenderProcessHandler.h` + `CEF/ui/CEF_UIRenderProcessHandler.cpp` |
| — (frontend) | app React `cef-ui` | os widgets DOM de fato | `CEF/ui/resources/cef-ui/` |

Em todas as linhas acima, `URT = CEF_Filament_UIRendererThreaded`. Todo widget concreto **deve chamar `UIElement::draw()` da base** dentro do seu `draw()` (é a base que gera o id e registra o `UIElementHandler` no renderer — sem isso os eventos JS→C++ não roteiam). Desde 2026-11 os widgets são objetos da `UIThread` (`EngineThreadBounded`, DV-46): cada um implementa `copy()` (os seus dados) e `applyChanges` (aplica a cópia no original pela ponte, `updateElement`); numa cópia, os setters só guardam o dado.

## 2. Arquitetura de processos e threads do CEF

CEF é **multiprocesso**: o executável `app` é reexecutado como subprocessos (renderer, GPU, utility). Por isso:

- `main()` chama **`CefExecuteProcess` como primeira instrução**, passando `CEF_UIApp`. Nos subprocessos essa chamada só retorna no fim (exit code ≥ 0 → `main` retorna imediatamente); no processo principal (browser process) retorna -1 e o programa segue.
- `CEF_UIApp` (usado em ambos os lados) fornece:
  - `OnBeforeCommandLineProcessing` — flags de linha de comando do Chromium;
  - `GetRenderProcessHandler()` → `CEF_UIRenderProcessHandler` — **roda no subprocesso renderer**; cria o `CefMessageRouterRendererSide` que injeta `window.cefQuery` no JS (`OnWebKitInitialized/OnContextCreated/OnContextReleased/OnProcessMessageReceived` apenas delegam ao router).
- No browser process, `CEF_Filament_UIRendererThreaded::start()` (o launch da UI, chamado pela `main`) spawna a **thread própria** (`cefThreadFunc`): `CefInitialize` com `windowless_rendering_enabled=true`, `no_sandbox=true`, **`multi_threaded_message_loop=true`** (o CEF gerencia seu próprio message loop). Desde 2026-11 essa thread **só** faz o `CefInitialize`, posta a primeira bombada na `TID_UI` e, na descida, espera o `OnBeforeClose` antes do `CefShutdown` (que precisa rodar na mesma thread do `CefInitialize`). Ela não é uma `EngineThread`.

**Threads** (2026-11, §3.14 do handoff): **tudo o que é da UI roda na `TID_UI`** do CEF, que é a `UIThread` (não gerenciada): as bombadas (`flush` → `update`, reagendadas por `CefPostDelayedTask`), o `OnPaint`, o `OnQuery`, o `sendInputEvent` (chamado pelo handler do bind bruto) e a montagem dos widgets (tarefa de setup do `ui_ready`). Ninguém de fora toca esta classe: a `ViewThread` manda a entrada por `invoke`, e os pixels vão ao renderer por commit na cópia do `UISurface` (§4). O double buffer e o mutex saíram.

## 3. `CEF_Filament_UIRendererThreaded` — a classe central

Herança múltipla (é ao mesmo tempo a thread da UI, o cliente CEF e o renderer de UI do core):

```
lite::UIThread                                ★ a thread da UI (core, §5.7 do core.md)
CefClient ─┬─ CefRenderHandler        (OnPaint, GetViewRect)
           ├─ CefLifeSpanHandler      (OnAfterCreated, OnBeforeClose)
           ├─ CefDisplayHandler       (OnConsoleMessage → repassa console JS ao stdout)
           ├─ CefLoadHandler          (OnLoadEnd → m_pageLoaded)
           ├─ CefMessageRouterBrowserSide::Handler  (OnQuery — eventos JS→C++)
           └─ lite::UIRenderer<filament::Renderer>  ★ contrato do core
```

A `main` a cria antes do primeiro launch (DV-02), com o tamanho pedido, e é a dona; o renderer e a `FilamentScene` a recebem emprestada (DV-44). O construtor é `(width, height)`: o `filament::Engine` saiu, porque a UI nasce antes dele e não toca GPU.

### Implementação do contrato (o que o core enxerga)

| Método do core | O que faz aqui |
|---|---|
| `start()` (o launch, DV-45) | registra o evento interno `ui_ready`, guarda a URL e spawna a thread própria (§2), **sem esperar** o `ui_ready` |
| `stop()` (a descida, D54) | `requestStop()` (para de aceitar comandos e faz a próxima bombada ser a última), fim do laço da thread própria e join. Idempotente |
| `schedulePump()` (`UIThread`) | `CefPostDelayedTask(TID_UI, PumpTask, PUMP_DELAY_MS)`; o `PumpTask` chama o `pumpOnce()`. O atraso é uma constante de ajuste (`PUMP_DELAY_MS = 1`, `[AJUSTE NAO DECIDIDO PELO PEDRO]`) |
| `firstPump()` (`UIThread`) | cria o browser, já na `TID_UI` |
| `cleanup()` (`UIThread`) | na última bombada: `CloseBrowser` e solta a cópia do `UISurface` |
| `sendInputEvent(const InputEvent&)` | traduz o input agnóstico do core para eventos CEF (§6); roda na `TID_UI`, chamado pelo handler do bind bruto |
| `nextElementId` / `registerElement` / `getElement` | herdados da base — registro id→`UIElementHandler` usado pelo `OnQuery` |

Saíram do contrato em 2026-11 (D44): o `update()` (upload da textura) e o `render(R*)` (desenho da UI) — são do `UISurface`, no renderer.

### API própria (fora do contrato do core)
- `setUISurface(unique_ptr<UISurface>)` — a **cópia** do `UISurface`, onde o `OnPaint` põe os frames (§4). A tarefa de setup do `ui_ready` a entrega; antes dela, o `OnPaint` não comita (D65).
- `loadUrl/loadHtml`, `executeJavaScript(code)`, `executeJavaScriptThrottled(code, minIntervalMs=16)` (throttle para setters frequentes), `resize(w,h)` (grava o tamanho e chama o `WasResized` se o browser existir; não toca GPU — a `main` a chama antes do launch, com o tamanho real da janela), `isPageLoaded()`.
- Saíram: `createFilamentResources()`/`destroyFilamentResources()` e `getView()` (os recursos GPU são do `UISurface`).

URL inicial **hardcoded**: `file:///D:/Workspace/LiteEngine/CEF/ui/resources/cef-ui/dist/index.html` (build Vite do frontend).

## 4. Pipeline de pixels (CEF → tela)

Desde 2026-11 (D44, D45; DV-47), a composição da UI sobre a cena 3D é do **`UISurface`**, um objeto do renderer criado na tarefa de setup dele ([rendering/filament.md §2](../rendering/filament.md)):
- `filament::Scene` + `View` **separadas** da cena 3D, com câmera ortográfica (0..1), `BlendMode::TRANSLUCENT`, sem pós-processamento (TODO no código: compartilhar a view da cena e economizar um render pass);
- quad fullscreen (4 vértices POSITION+UV0) com material `ui_overlay.filamat` (path hardcoded) e textura RGBA8 do tamanho da janela.

Fluxo por frame:

```
[TID_UI]  OnPaint(buffer BGRA)
   └─ sem cópia do UISurface ainda (antes do ui_ready)? → não comita
   └─ pega um frame livre do pool (FRAME_POOL_SIZE = 2; livre = só o pool o referencia)
        └─ nenhum livre → descarta a pintura e pede Invalidate(PET_VIEW) ao CEF
   └─ convertBGRAtoRGBA → o frame                (loop desenrolado 4 px/iteração)
   └─ cópia do UISurface: setFrame(frame) → commitAsync() → setFrame(nullptr)
        (o comando leva uma cópia própria; o frame volta ao pool quando o renderer o soltar)
[render thread]  flush: o applyChanges do UISurface troca o ponteiro do frame e marca sujo
[render thread]  update: uiSurface->upload()      ← um upload por frame, se sujo
   └─ Texture::setImage com um PixelBufferDescriptor cujo callback solta o frame
[render thread]  update: uiSurface->render()      ← depois da cena e do overlay
   └─ renderer->render(view da UI) → quad translúcido por cima do frame
```

Saíram (D45): o double buffer, os índices de leitura e escrita, o `m_swapMutex`, o `m_needsTextureUpdate` e o `m_uploadBuffer`. Os frames são `shared_ptr<const Frame>`: imutáveis e compartilhados entre as threads sem cópia.

## 5. Protocolo C++ ↔ JavaScript

### C++ → JS (construir/atualizar widgets)
Cada widget concreto serializa um **descriptor JSON** (nlohmann/json) e injeta via `executeJavaScript`:

```js
window.liteUI.addElement({ id, type, parentId, line, column, lineSpan, columnSpan, ...props })
window.liteUI.updateElement(id, { ...propsParciais })
// também expostos: removeElement(id), clearElements()
```

`type` ∈ `panel | text | textInput | checkbox | combobox | button | tree`. Props por tipo: `text` (text/textInput), `label` (textInput/button), `checked` (checkbox), `options: [{key,label}]` + `selectedOption` (combobox), `nodes: [{id, label, children}]` (tree, recursivo). `parentId = -1` = raiz. `CEF_UITextElement::setText` usa a variante *throttled* (30 ms) por ser candidata a updates por-frame.

A tree manda **a árvore inteira de uma vez**: cada `createNode`/`updateNode`/`removeNode` bem-sucedido chama `redrawTree()`, que envia um único `updateElement(id, {nodes})`. O `data` de cada nó (o `DataType`) **nunca** é serializado: fica só no C++. Antes do `draw()` o elemento ainda não tem id no CEF, então o `redrawTree()` não envia nada e os nós ficam guardados. O `draw()` manda o `addElement` com `nodes: []` e em seguida chama o `redrawTree()`, que envia a árvore já montada.

### JS → C++ (eventos)
Frontend chama `window.cefQuery({request: JSON.stringify(payload)})` (função injetada pelo MessageRouter). O `OnQuery` no browser process parseia:

| Payload | Efeito |
|---|---|
| `{event: "ui_ready"}` | chama o `onUIReady()` da `UIThread`: as tarefas de setup da UI rodam uma vez, fora da bombada (D65) — a cópia do `UISurface` e a montagem dos widgets (enviado pelo React ao montar) |
| `{id, type, value?}` | `m_uiElements[id].invokeEvents<UIRenderer<filament::Renderer>>(type, value)` → dispara os callbacks registrados via `UIElement::registerEvent(type, cb)` |

Nomes de evento em uso: `"click"` (botões), `"changeValue"` (inputs/combos/checkbox — os widgets concretos já registram um handler interno de `changeValue` no construtor para sincronizar o estado C++ e disparar `notifyChange`). O fluxo completo de um clique: DOM `onClick` → `sendToNative({id, type:'click'})` → `cefQuery` → IPC → `OnQuery` (na `TID_UI`) → `UIElementHandler::invokeEvents` → `UIElement::invokeEvent("click")` → lambda registrada pelo configurer. Desde 2026-11 essa lambda roda na `UIThread`: o Carregar importa ali (o Assimp travando a UI é aceito, D55) e faz `scene->create`; o Salvar faz o `find` das raízes, espera as cópias profundas e serializa ali (D59).

## 6. Input (core → CEF)

`sendInputEvent(InputEvent)` traduz o evento agnóstico do core ([core.md §6](../core.md)). Desde 2026-11, quem o chama é o handler do **bind bruto**: a `ViewThread` faz `invoke` na `UIThread` com a entrada inteira do frame, e a tradução roda na `TID_UI`, no flush da bombada. Nenhum contexto consome, então a entrada vai para a UI **e** para a cena (P15):
- `analogs[MOUSE]` → `SendMouseMoveEvent`; `analogs[MOUSE_WHEEL]` → `SendMouseWheelEvent`;
- `MOUSE_LEFT/RIGHT/MIDDLE` com estado DOWN/UP → `SendMouseClickEvent`;
- teclas (< 400) → `SendKeyEvent` KEYDOWN/KEYUP via `inputKeyToVirtualKey`; no DOWN também envia `KEYEVENT_CHAR` via `inputKeyToChar` (minúscula sem Shift), **exceto** com Ctrl/Alt ativos (para não digitar "v" num Ctrl+V);
- **modificadores persistentes**: `processModifiers` mantém `m_currentModifiers` (SHIFT/CTRL/ALT) entre frames — tecla ausente no mapa = estado mantido (convenção `INPUT_KEY_STATES::NONE`).

## 7. Frontend — app React (`CEF/ui/resources/cef-ui/`)

React 19 + Vite + TypeScript + react-bootstrap (+ react-router). Build: `npm install && npm run build` → `dist/index.html` (o que o C++ carrega). **Sem rebuild do frontend, mudanças em `.tsx` não aparecem.**

- **`src/engine/uiStore.ts`** — a ponte: mantém `UIElementDescriptor[]` (espelho dos descriptors JSON), expõe `window.liteUI.{addElement,updateElement,removeElement,clearElements}` para o C++ e `sendToNative(data)` (promise sobre `cefQuery`) para os componentes. `addElement` faz upsert por id; mutações chamam `renderCallback` para re-render.
- **`src/engine/UIRoot.tsx`** — renderiza a árvore: filtra filhos por `parentId`; painéis viram CSS **grid** (`gridColumn/gridRow` a partir de `line/column/lineSpan/columnSpan` — mesma semântica do `UIPanelElement` do core); raiz é transparente (a cena 3D aparece atrás), painéis não-raiz viram `Card` bootstrap. Componentes por tipo: Panel/Text/TextInput (debounce 400 ms antes de `sendToNative` com `changeValue`)/Checkbox/Combobox/Button (`type:'click'`).
- Evento `ui_ready` é enviado na montagem do app — é o que dispara as tarefas de setup da UI no C++ (os widgets só podem ser adicionados depois dele).

## 8. Ordem de inicialização da UI (quem chama o quê)

```
main: CefExecuteProcess(CEF_UIApp)                      // subprocessos saem aqui
main: ui = make_unique<CEF_Filament_UIRendererThreaded>(w, h)   // antes do 1º launch (DV-02); a main é a dona
main: renderer(&viewThread, ui.get())                   // o renderer e a FilamentScene a pegam emprestada
main: uiInstance = new CEF_Filament_UIInstance(ui.get())     // só constrói
main: configurer->configure(view, scene, ui)            // registra as tarefas de setup; nada sobe aqui
        └─ ui->addSetupTask( setupUIThread() + configureUI() )   // rodam no ui_ready
main: view / render / scene: launch + waitReady         // o UISurface (original) nasce no setup do renderer
main: ui->resize(tamanho real); ui->start()             // o launch da UI: CefInitialize na thread própria,
                                                        //   1ª bombada na TID_UI → bindCurrent + browser
[TID_UI] OnQuery {event: "ui_ready"} → onUIReady() → as tarefas de setup, uma vez:
            └─ setupUIThread(): find da cópia do UISurface (espera o renderer) → setUISurface
            └─ configureUI():
                  └─ root = uiInstance->start()         // createRoot() → CEF_UIPanelElement; root->draw()
                  └─ createPanel/createText/createTextInput/createButton  (factory methods)
                  └─ addChildComponent(unique_ptr, ...) e root->draw()   // redesenha a árvore completa
main (descida): ui->stop() → a última bombada: flush final, promises quebradas, cleanup (CloseBrowser);
                a thread própria espera o OnBeforeClose e chama o CefShutdown
```

**Mudança de 2026-09-19**: a montagem da UI saiu da `main` para o `SceneConfigurer` ([core.md §10](../core.md)). Os widgets concretos não são mais instanciados com `new CEF_...` no código de aplicação: o `EditorSceneConfigurer` chama **factory methods** puros (`createPanel`, `createText`, `createTextInput`, `createButton`) que só o `FilamentEditorSceneConfigurer` implementa — é o ponto onde `CEF_UIPanelElement` e companhia aparecem. **2026-11**: o `configureUI()` compila e roda na `UIThread`, na tarefa de setup do `ui_ready`; os painéis possuem os filhos, e o `UIInstance` possui a raiz.

## 9. Dívidas específicas do módulo

- `getText()` de `CEF_UITextElement` devolve o texto guardado no C++ desde 2026-11 (DV-46; antes devolvia `""`). O que o usuário digita no DOM só volta pelo `changeValue`.
- `isFoccused()` retorna `false` em todos os widgets (não implementado); o foco da UI e o consumo da entrada estão adiados (P15).
- O pool de frames do `OnPaint` é fixo em 2: com os dois presos no renderer, a pintura é descartada e o CEF repinta (`Invalidate`) — o laço de repintura e as alternativas estão em análise.
- O `CEF_Filament_UIRendererThreaded` tem `IMPLEMENT_REFCOUNTING` (o CEF conta referências) e, ao mesmo tempo, a `main` o possui por `unique_ptr`.
- Mapa `cef_events` interno marcado com TODO ("turn in more generic") — só trata `ui_ready`.
- `OnQuery` responde sempre `Success("ok")` e tem TODO de parsing/roteamento mais rico.
- URL do HTML (`start`) e path do `ui_overlay.filamat` (no `UISurface`) hardcoded.
- UI antiga pré-React (`CEF/ui/resources/index.html|script.js|styles.css`) ainda no repositório — obsoleta.
- `CEF/ui/CEF_Filament_UIInstance.cpp` existe mas está fora do build (classe é header-only).
- `include/CEF/ui/CEF_UIEditor.h` — stub quebrado (headers inexistentes), não incluir.
