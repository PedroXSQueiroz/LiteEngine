# Desvios do HANDOFF-FINAL-v2 — refatoração das threads

> Registro exigido pela §0.4 do `HANDOFF-FINAL-v2.md`.
> **Processo (decisão do Pedro, 2026-11-15):** a `MEMORIA-fluxo-local.md` prevalece sobre o handoff sempre que os dois conflitarem. Toda lacuna ou divergência entre o handoff e o código, **inclusive as mecânicas**, vira **pergunta antes de implementar** o item; a resposta fica registrada aqui. Decisões de desenho do handoff não são reabertas.

Formato de cada entrada: o que o handoff dizia → o que o código tinha → a pergunta e a resposta do Pedro → o que foi feito.

---

## Fase 0

### DV-01 — Fase 0 refeita
- **Handoff (§1.4, D72; Parte 5):** a Fase 0 já foi implementada e aprovada; "não refaça". O trabalho recomeça na Fase 1.
- **Código:** a Fase 0 não estava na `concurrence` (HEAD `f2176d2`; o commit dela tinha sido desfeito): `Scene::getAll` sem trava, callbacks de Carregar e Deletar com `[&]`, `FilamentInstanceFactory::destroyAsset` não idempotente.
- **Resposta do Pedro (2026-11-15):** "Você vai fazer a fase 0 de novo."
- **Feito:** as três correções refeitas à mão, iguais ao código aprovado na D72, inclusive os comentários `[O1/R14]` e `[Fase 0]` e o retorno `true` do `destroyAsset` quando o objeto já está marcado.

---

## Fase 1

> As lacunas L1–L7 foram perguntadas ao Pedro antes da implementação (2026-11-15). Ele seguiu sem respondê-las; pela regra 4 da §0.1, só as impeditivas voltaram (L1 e L7.3, respondidas); as demais estão registradas abaixo como **INDEFINIDO**, sem implementação, com `// INDEFINIDO: ... (ver DESVIOS.md)` no código.

### DV-02 — Criação dos slots por produtor e o `ThreadRegistry` (L1)
- **Handoff (D2, D9/D28; Parte 4):** um mapa por tipo de comando, com chave = índice do produtor, e um mutex por produtor, segurado só no push e na troca; o flush percorre os produtores na ordem do registro.
- **Lacuna:** não diz como a fila e o mutex de cada produtor passam a existir na thread dona, nem como o `ThreadRegistry::add` convive com o flush. Criar o slot no primeiro push mexeria na estrutura enquanto a dona itera (corrida).
- **Resposta do Pedro (2026-11-15):** "Antes de qualquer launch".
- **Feito:** o `ThreadRegistry::add` (chamado pelo construtor da `EngineThread`, na main) cria o slot da thread nova em cada thread já registrada, o de cada uma na nova e o da própria nova (a dona também enfileira para si mesma, D23). As chaves dos mapas nunca mudam depois disso: produtores e flush só usam `at` e iteração. O `ManagedEngineThread::launch` fecha o registro; criar uma `EngineThread` depois do primeiro launch é assert.

### DV-03 — Primeiro id do contador da thread (L7.3)
- **Handoff (D51):** os ids vêm do contador atômico da thread dona; as Scenes perdem o `m_lastId`. O valor inicial não é dito.
- **Código:** hoje `m_lastId = 0` e o `create` devolve `++m_lastId` (primeiro id = 1).
- **Resposta do Pedro (2026-11-15):** "Começa em 0" (o −1 continua sendo "sem id").
- **Feito:** `allocateId()` devolve 0, 1, 2...

### DV-04 — INDEFINIDO: como o flush lê a Scene dona do objeto (L2)
- **Handoff (D52; §3.4, passo 6):** o flush aplica o filtro da Scene (`FindCommand::sceneFilter`, `const void*`) antes do `match`.
- **Lacuna:** a `EngineThreadBounded` da Parte 4 não expõe a Scene, e a D52 põe a referência no `Asset3dInstance` (template, Fase 2). Opções levantadas: (a) método virtual na `EngineThreadBounded` que devolve a Scene como `const void*` (padrão `nullptr`), sobrescrito pelo `Asset3dInstance`; (b) membro `const void*` na própria `EngineThreadBounded`, com setter protegido (tira a referência do `Asset3dInstance`).
- **Situação:** respondida na Fase 3 (ver DV-23): virtual na `EngineThreadBounded`.

### DV-05 — INDEFINIDO: afinidade dos descendentes na cópia profunda (L3)
- **Handoff (§3.4, passo 6; §3.6):** o flush ajusta "afinidade = caller" na cópia; a cópia do `Asset3dInstance` é profunda (D50).
- **Lacuna:** ajustar só o nó do topo ou a subárvore copiada inteira. Opções levantadas: (a) percorrer a subárvore copiada pelos `children` de `Node`, como na marcação da D53; (b) só o topo (na Fase 8, o assert de afinidade dispararia quando a `SceneThread` usasse um filho copiado).
- **Situação:** sem resposta; não impeditivo na Fase 1. O flush ajusta **só o nó do topo**.
- **Respondida na Fase 8 (DV-55):** "Subárvore, sem afinidade livre" — o flush põe a afinidade de quem pediu em toda a subárvore copiada.

### DV-06 — INDEFINIDO: registro da raiz com o id pré-alocado (L4)
- **Handoff (D51; notas da Parte 4):** o `create` pré-aloca o id; ao instanciar, a raiz recebe esse id e o registro usa esse id.
- **Lacuna:** o construtor `EngineThreadBounded(EngineThread* owner)` sempre registra com um id novo do contador. Opções levantadas: (a) segundo construtor `(EngineThread* owner, int id)`; (b) método protegido no estilo do `setId` de hoje, que move a entrada do registro (o id novo fica perdido).
- **Situação:** respondida na Fase 3 (ver DV-22): construtor com id.

### DV-07 — INDEFINIDO: em que thread os systems são destruídos (L5)
- **Handoff (D39, D54):** os systems ficam na `EngineThread`; a sequência do `stop()` não fala deles.
- **Código:** hoje eles morrem no `cleanup()` do renderer (`m_scene.reset()`), na render thread, antes do `Engine`.
- **Lacuna:** opções levantadas: (a) a base os destrói na própria thread, logo antes do `cleanup()`; (b) a base dá ao `cleanup()` da filha um jeito protegido de destruí-los; (c) deixar que morram no destrutor.
- **Situação:** respondida na Fase 3 (ver DV-21): método protegido para a filha.

### DV-08 — INDEFINIDO: falha do `setup()` (L6)
- **Handoff (Parte 4):** "setup (false → direto para o cleanup, como hoje)".
- **Lacuna:** assim, a thread continua aceitando comandos até o `stop()` e nunca mais faz flush; um `find` com espera vindo de outra thread trava para sempre. Opção levantada: na falha, também `stopAcceptingCommands()` + `breakPendingPromises()` antes do `cleanup()`.
- **Situação:** sem resposta; não impeditivo. Implementado ao pé da letra, como hoje: libera o `waitReady` e vai para o `cleanup`.

### DV-09 — INDEFINIDO: `enqueue` fora de uma `EngineThread` (L7.1)
- **Handoff (D30):** só `EngineThread`s produzem comandos; o caller é `ThreadRegistry::current()`.
- **Lacuna:** o que fazer quando `current()` é nulo (como na main de hoje). Opção levantada: assert + descarte, como depois do `stop`.
- **Situação:** sem resposta; não impeditivo. Sem tratamento: com caller nulo, o `enqueue`/`enqueueBatch` acessa o ponteiro nulo.

### DV-10 — INDEFINIDO: `commitSync`/`commitAsync` num original (L7.2)
- **Handoff (§3.7):** os commits partem de cópias (`copia->commitSync()`).
- **Lacuna:** o que fazer se forem chamados num original. Opção levantada: assert.
- **Situação:** sem resposta; não impeditivo. Sem tratamento: o comando sai com o handle do próprio objeto.

### DV-11 — INDEFINIDO: destrutor da `ManagedEngineThread` (L7.4)
- **Código:** o `~SceneRenderer` de hoje chama `stop()` como "cinto de segurança".
- **Lacuna:** o esqueleto da `ManagedEngineThread` não fala do destrutor. Opção levantada: chamar `stop()` no destrutor, como hoje.
- **Situação:** sem resposta; não impeditivo. Sem destrutor próprio: destruir a thread sem `stop()` encerra o processo (`std::thread` ainda joinable).

---

## Fase 2

> As lacunas foram perguntadas ao Pedro antes da implementação (2026-11-15), em três rodadas, e ele respondeu todas.
>
> **Nota, sem pergunta porque decorre do handoff:** o ponteiro de thread dona das Scenes "é preenchido pelo renderer, na Fase 3" (Parte 5, Fase 2, item 1), e o renderer só vira `EngineThread` na Fase 3. Por isso, na Fase 2, quem constrói objeto de runtime fora da factory passa `nullptr` como thread dona: o `FilamentSceneRenderer` (Scene principal e câmera) e o `FilamentGizmoSystem` (cena de overlay e raiz do gizmo). O construtor da `EngineThreadBounded` registra o objeto na dona, então o app quebra na primeira criação de objeto até a Fase 3, o que a D64 admite ("o app pode ficar quebrado no meio do caminho").

### DV-12 — Os dois ids do `Asset3dInstance` até a Fase 3
- **Handoff (D51, D62; Fase 3, item 2):** o `Asset3dInstance` herda a `EngineThreadBounded`, cujo id vem do contador da thread dona; o `m_lastId` só sai das Scenes na Fase 3.
- **Código:** o `Asset3dInstance` já tinha `m_id`/`getId`/`setId`, a numeração da Scene usada por `get`, `getNode`, `instantiate` e pelo mapper do DTO.
- **Resposta do Pedro (2026-11-15):** "Manter os dois até a Fase 3".
- **Feito:** o `getId`/`setId` do `Asset3dInstance` (id da Scene) continua e esconde o `getId` da base; a cópia leva esse id. A unificação e a DV-06 ficam para a Fase 3.

### DV-13 — Como a factory recebe a thread dona
- **Handoff (Fase 2, item 1):** "A factory e a Scene passam esse ponteiro aos nós que criam."
- **Lacuna:** o handoff não diz como a factory recebe o ponteiro.
- **Resposta do Pedro (2026-11-15):** "Parâmetro do instantiateAsset".
- **Feito:** novo parâmetro `EngineThread* ownerThread` (o último) em `Asset3dInstanceFactory::instantiateAsset` (core) e na `FilamentInstanceFactory`. A Scene passa o próprio `m_ownerThread`, e o `processNode` o repassa a todos os nós.

### DV-14 — Referência da Scene dona: `const void*`, preenchida pela Scene
- **Handoff (D52; Fase 2, item 2):** cada `Asset3dInstance` guarda a referência da Scene dona, "preenchida na instanciação (raiz e filhos)".
- **Lacuna:** o `Asset3dInstance<Transform>` não consegue nomear o tipo `Scene<...>` (o template seria circular), e o `FindCommand::sceneFilter` também é `const void*`. Também não estava dito quem preenche: a Scene, percorrendo a árvore, ou a factory, por parâmetro.
- **Resposta do Pedro (2026-11-15):** "Essa questão da referência ficar como const void* é muito estranha. Pode seguir assim mas deixe um memory avisando que isso precisa de atenção e com bastante relevância." Para o preenchimento: "A Scene percorre a árvore", com "A factory por parâmetro" registrada na memória como alternativa.
- **Feito:**
  - `getOwnerScene()`/`setOwnerScene(const void*)` no `Asset3dInstance`.
  - No `Scene::instantiate`, o `assignOwnerScene` grava `this` na raiz e em todos os filhos, como o `assignChildIds`.
  - A referência fica nula fora de uma Scene (câmera, raiz do gizmo) e nas cópias, porque a §3.6 não a lista entre o que a cópia leva.
  - Memória de alta relevância: `scene-owner-reference-const-void.md`.
  - A DV-04 (como o flush lê a referência) continua INDEFINIDA até a Fase 3.

### DV-15 — Estrutura da cópia profunda
- **Handoff (§3.6, R26; Fase 2, item 4):** cópia profunda; `parentWorld` só no nó do topo; os filhos copiados ligados pelo `setParent` dos transitórios.
- **Lacuna:** o handoff não diz onde fica a recursão nem como o topo se distingue dos descendentes.
- **Resposta do Pedro (2026-11-15):** "copy() em cada classe concreta".
- **Feito:**
  - Sem método novo. Cada classe concreta (`FilamentAsset3dInstance`, `FilamentMeshAsset3dInstance` e `FilamentCameraAsset3dInstance`) copia a si mesma, sempre com o próprio `parentWorld`, que é o mundo do `Node::parent` do original.
  - Os filhos entram por `child->copy()` + `setParent` + `addChild`.
  - Abaixo do topo, o `parentWorld` é capturado mas ignorado, porque o encadeamento tem precedência.
  - O laço dos filhos se repete nas três classes.

### DV-16 — `TransientTransform`: todos os getters e setters
- **Handoff (Parte 4; Fase 2, item 3):** o `TransientTransform` sobrescreve todos os getters e setters, sobre `m_local`, sem o `TransformManager`.
- **Código:** só os 4 métodos de matriz tocam o `TransformManager`. Posição, rotação e escala da `FilamentAsset3dTransform` só chamam esses 4, que são virtuais, pelo `modifyComponent` privado.
- **Resposta do Pedro (2026-11-15):** "Todos, modifyComponent protegido".
- **Feito:**
  - Os 10 métodos foram sobrescritos, além do `setParent`.
  - O `modifyComponent` passou a protegido, e os setters de posição, rotação e escala o reaproveitam.
  - Os getters correspondentes reaproveitam os da base, que só leem a matriz pelos virtuais (o mesmo critério de reaproveitar).
  - Os 4 de matriz operam sobre `m_local` e o mundo do pai.

### DV-17 — Estado da câmera no original
- **Handoff (D34, D50; Fase 2, item 5):** estado transitório na cópia (eye, target, fov, aspect, near, far); o `applyChanges` chama `lookAt`/`setProjection`.
- **Código:** o original não guardava target, fov, aspect, near nem far, porque o `lookAt` e o `setProjection` iam direto para a `filament::Camera` (o eye é a posição do transform). O `copy()` não tinha de onde copiá-los.
- **Resposta do Pedro (2026-11-15):** "Campos também no original".
- **Feito:**
  - O original guarda `m_target`, `m_fovDegrees`, `m_aspect`, `m_near` e `m_far`, gravados pelo próprio `lookAt`/`setProjection`. O valor inicial é zero até a primeira chamada, e o eye continua sendo a posição do transform.
  - Na cópia, `lookAt`/`setProjection` só gravam os campos, e `getViewMatrix`/`getProjectionMatrix`/`getFieldOfViewInRadians` calculam a partir deles com glm (`lookAt`/`perspective`).
  - O `applyChanges` aplica nome, local e visível. Refaz o `lookAt(target)` se o local (eye) ou o alvo mudou, e o `setProjection` se a projeção mudou.

### DV-18 — `m_parent` do `TransientTransform` não-const
- **Handoff (Parte 4, esqueleto):** `const Asset3dTransform* m_parent`, com o mundo calculado por `m_parent->getWorldMatrix()`.
- **Código:** os getters de `Asset3dTransform` não são const, então a chamada pelo ponteiro const não compila.
- **Resposta do Pedro (2026-11-15):** "m_parent não-const".
- **Feito:** o membro passou a `Asset3dTransform* m_parent`. O `const_cast` acontece uma vez só, no `setParent`, que mantém a assinatura const da interface.

### DV-19 — Geometria do mesh: o wireframe pelos getters e os `cpu*` removidos
- **Handoff (D56):** "No `copy()` de `FilamentMeshAsset3dInstance`, copiar `cpuPositions`, `cpuNormals`, `cpuIndices`, `boundsMin`, `boundsMax` e `m_boundsSet`, do jeito que estão."
- **Pedido do Pedro, fora do handoff (2026-11-16, durante a avaliação da Fase 2):**
  1. "troque o uso do cpu<etc> pelos getters de MeshAsset3dInstance", no `FilamentWireframeSystem`, com TODO e memória sobre o custo da cópia;
  2. depois, "remova os cpu<etc>. Essa mudança vai ser incluída nessa fase".
- **Perguntas e respostas:**
  - O texto pedido para o TODO e a memória do wireframe foi "revisar para talvez passar por valor, já que a instância ali muito provavelmente vai ser uma cópia". Perguntei se a revisão era "por valor" ou "por referência" (os getters já devolvem por valor) e se a instância ali é cópia ou original (a §3.13 diz original). Resposta: sem preferência nos dois. O texto ficou como ele escreveu, e os dois pontos ficaram em aberto na memória `wireframe-getters-copy-cost.md`.
  - Sem os `cpu*`, onde a geometria fica e como a factory a preenche: "Privada + setGeometry".
  - Em que commit o ajuste entra: "Junto da Fase 2".
- **Feito:**
  - O `FilamentWireframeSystem` lê por `getVertex()`/`getIndex()`, com índices locais em `int64_t` e o TODO do custo da cópia.
  - `cpuPositions`, `cpuNormals` e `cpuIndices` saíram. A geometria passou para `m_positions`, `m_normals` e `m_indices`, privados e com os mesmos tipos, e só sai pelos getters. A factory preenche por `setGeometry(positions, normals, indices)`.
  - A cópia da D56 copia os membros privados, com o mesmo TODO.
  - `boundsMin`/`boundsMax` continuam públicos, porque ficaram fora do pedido.

---

## Fase 3

> As perguntas foram feitas antes da implementação (2026-11-16), e o Pedro respondeu todas.
> **Regra nova (2026-11-16):** "isso já foi explicitamente decidido antes, você está fazendo perguntas sobre decisões já tomadas? Se sim, só faça perguntas sobre decisões já tomadas caso elas criem impeditivos, não caso existam alternativas, as alternativas já foram pensadas no processo que levaram a esse documento." Daqui em diante, só se pergunta o que impede a implementação.

### DV-20 — Renderer: nomes, lançamento e sequência dos hooks
- **Handoff (D61; Fase 3, item 1; §3.3, §3.8):** o renderer "vira a SceneRendererThread", herda de `ManagedEngineThread`, e a main chama `render.launch()`. A sequência dos hooks pode ficar no `update` do renderer.
- **Respostas do Pedro (2026-11-16):**
  - Nomes: "Manter os nomes".
  - Lançamento: "A main chama launch()".
  - Hooks: "No update do renderer", com a regra acima.
- **Feito:**
  - O `SceneRenderer` (core, ainda template) herda de `ManagedEngineThread` e passa à base o nome `"render"`. Saíram o laço próprio, o `waitStart`, o `postCommand`/`processCommands`, a câmera pendente (D34) e os virtuais `setIBL`/`addDirectionalLight`/`resize` (D38).
  - O `FilamentSceneRenderer` mantém o nome e não se lança mais; a `main.cpp` ganhou `sceneRenderer.launch()` antes do `waitReady()`.
  - O `update(dt)` do renderer faz a sequência dos 6 hooks com os `systems()` da thread, na ordem de antes, intercalada com as fases da Scene. O `renderScene` passou a público.
  - Como consequência, o `Scene::update` saiu: o `instantiate` foi para o flush, e os hooks foram para o renderer.

### DV-21 — Systems destruídos na thread (DV-07)
- **Resposta do Pedro (2026-11-16):** "Método protegido p/ a filha".
- **Feito:** `EngineThread::destroySystems()` (protegido). O `cleanup()` do renderer o chama primeiro, na render thread e antes do Engine.

### DV-22 — Raiz registrada com o id pré-alocado (DV-06) e ids unificados (DV-12)
- **Resposta do Pedro (2026-11-16):** "Construtor com id".
- **Feito:**
  - Novo construtor `EngineThreadBounded(owner, id)`, que usa um `registerObject(obj, id)` novo. O id pré-alocado desce por um parâmetro novo, `rootId`, do `instantiateAsset` até o construtor da raiz (`Asset3dInstance` e `FilamentAsset3dInstance` com id).
  - O `m_id`/`getId`/`setId` do `Asset3dInstance` saiu: o `getId` agora vem da base.
  - O `m_lastId` e o `assignChildIds` saíram (D51): todo nó recebe um id do contador ao se registrar. O parâmetro `deepIds` do `create` continua na assinatura, sem efeito, para não mexer nos chamadores.

### DV-23 — Filtro da Scene no flush (DV-04)
- **Resposta do Pedro (2026-11-16):** "Virtual na EngineThreadBounded", depois de pedir um lembrete do que é o `sceneFilter`.
- **Feito:** a `EngineThreadBounded` ganhou `virtual const void* getOwnerScene() const` (que devolve `nullptr`), e o `Asset3dInstance` o sobrescreve. O passo 6 do flush descarta, antes do predicado, os objetos cuja Scene dona não é o `sceneFilter`. O `Scene::find` virou `FindCommand`, com `sceneFilter = this`, e devolve um `std::future<CopyList>`.

### DV-24 — Caminho da deleção até a GPU e o erase
- **Lacuna:** o `destroyFilament3dAsset` é privado na factory, a factory e o mapa são membros protegidos da Scene, e o handoff só diz que o `destroyAsset` "deixa de marcar".
- **Resposta do Pedro (2026-11-16):** "Scene + destroyAsset, mas marque um memory, pois estou tendo a impressão que a fronteira entre os módulos está sendo ultrapassada." Antes disso, ele estranhou o enquadramento da pergunta (o momento já é fixado pelo ciclo da `EngineThread`), e ela foi refeita.
- **Feito:**
  - `Scene::finalizeDeletion(id)` (público) chama o `destroyAsset` e faz o `erase` reativado (O2).
  - O `destroyAsset` (interface do core e Filament) libera a GPU na hora, via `destroyFilament3dAsset`. Saíram o `m_deleted3dInstances` e o `flushDeletedFilament3dAssets`.
  - O `finalizeDeletion` do renderer resolve cada id, lê a Scene dona (`getOwnerScene`) e a converte de volta para o tipo `Scene<...>` base das duas cenas.
  - Saiu o `m_isDeleted`/`markAsDeleted` da `FilamentAsset3dInstance` (o flag é o do core), e saiu o flush de deleção do `finishRender` da `FilamentScene` e da `FilamentOverlayScene`.
  - Memória: `deletion-module-boundary-concern.md`.

### DV-25 — Chamadores das APIs que saíram
- **Resposta do Pedro (2026-11-16):** "Comentar com TODO [Fase 7]".
- **Feito:**
  - Na `main.cpp`: o `setCameraState` e o `postCommand` do wireframe estão comentados. Os quatro `getSystemOfType` também estão comentados, e as variáveis ficaram com `nullptr`, que é o mínimo para compilar.
  - Nos configurers: os `scene->addSystem`, o `setIBL`, o `addDirectionalLight`, o `setCameraState` e o `getSystemOfType` do callback seleção → gizmo estão comentados, e no gizmo também a montagem das peças e o `attachTo`.
  - A linha do `getSystemOfType` do Deletar saiu, como manda a D71.
- **Aplicado pelo mesmo critério, a avisar:**
  - O `intersect(origin, ray, cone)` do selector, que quebrou com o `find` novo, ficou comentado com `TODO [Fase 5]` e devolve -1. Restaurado na DV-33 (2026-11-27).
  - A lógica do gizmo perdeu a chamada do `mapMeshesToAction`, também com `TODO [Fase 5]`.

### DV-26 — Posse das configs, do HighlightSet e do UISurface
- **Resposta do Pedro (2026-11-16):** "Membros do renderer".
- **Feito:**
  - O `FilamentSceneRenderer` guarda os originais em `unique_ptr` e oferece `createIblConfig`, `createDirectionalLightConfig`, `createViewportConfig`, `createHighlightSet` e `createUISurface` para a tarefa de setup. Na Fase 3, ninguém os chama.
  - O `cleanup` os destrói antes do Engine. O `m_ibl` e o `m_lightEntity` do renderer foram para as configs.

### DV-27 — Encaixe das peças do gizmo (D66)
- **Lacuna:** o `create` é comando, então as peças só são instanciadas no flush seguinte à tarefa de setup. O encaixe precisa vir antes de a SceneThread receber a cópia da raiz.
- **Resposta do Pedro (2026-11-16):** "invoke na própria thread".
- **Feito:** o `createGizmo` do `FilamentGizmoRenderSystem` faz os `create` das peças e depois um `invoke` para a própria render thread, com o evento vazio `GizmoPartsCreatedEvent`. No flush seguinte, os creates vêm no passo 3, o encaixe no passo 5 e os finds no passo 6.
- **Substituída pela DV-30 (2026-11-17):** a classe de render do gizmo foi apagada; as peças nascem por comando a partir da SceneThread, e o encaixe vai pelo parent do `applyChanges` (DV-31).

### DV-28 — UIRenderer sem update/render
- **Código:** o `UIRenderer<R>` do core declarava `update()` e `render(R*)` como virtuais puros, que são justamente o upload e o desenho que foram para o `UISurface`.
- **Resposta do Pedro (2026-11-16):** "Tirar da interface do core".
- **Feito:**
  - O `update`/`render` saíram da interface e do `CEF_Filament_UIRendererThreaded`, junto com a textura, o quad, o material, a view, o `createFilamentResources`/`destroyFilamentResources` e o `getView`.
  - O `OnPaint`, o double buffer e o `m_uploadBuffer` ficam até a Fase 6.
  - O `FilamentScene::renderUI` saiu, porque desenhava pela classe do CEF.

### DV-29 — Diretriz "Não renomeie" (§0.2) descartada
- **Handoff (§0.2):** "Não renomeie classes, métodos ou conceitos existentes ou definidos aqui". Os systems mantêm o nome, inclusive o `GizmoSystem`/`FilamentGizmoSystem`.
- **Pedro (2026-11-16), avaliando o `FilamentGizmoSystem`, que ficou vazio depois da divisão do gizmo:** "Descarte essa diretriz."
- **Situação:** renomear deixou de ser proibido, mas continua sendo decisão dele. A divisão do gizmo (§3.10) está em revisão: ele vê o gizmo como lógica da cena, um system da SceneThread que manda comandos para o renderer. Resolvida na DV-30.

### Notas da Fase 3 (consequências do texto, sem pergunta)
- **Configs:** `IblConfig`, `DirectionalLightConfig` e `ViewportConfig` ficaram no backend (`include/filament/scene/config/`), com os nomes do handoff, porque o `applyChanges` chama a Filament.
  - A criação já aplica os valores iniciais, como o `setIBL`, o `addDirectionalLight` e o `resize` faziam.
  - A luz atualiza a entidade pelos setters do `LightManager` quando um valor muda.
- **`HighlightSet`:** está no core (`include/core/scene/HighlightSet.h`) e guarda os ids num `std::set<int>`.
  - O wireframe recebe o original por `setHighlightSet`. No `onFrameBegin`, compara os ids com os últimos aplicados e, se mudaram, resolve cada id com `findObject`, ignora os já marcados e reconstrói uma vez só.
  - No `onFrameEnd`, a limpeza usa o `markedForDeletion()`, lido pela thread dona dos meshes rastreados.
- **`UISurface`:** fica em `include/filament/ui/UISurface.h`. O código da Filament que saiu da classe do CEF foi movido sem alteração.
  - O frame é um `UISurface::Frame` (pixels RGBA + largura + altura), e o upload segura o `shared_ptr` até o callback do descriptor.
  - No `update` do renderer, o upload ocupa o lugar do "update da UI", e o desenho ocupa o lugar do `renderUI`.
- **Gizmo dividido (§3.10), substituído pela DV-30:** o `FilamentGizmoRenderSystem`, que é novo, recebeu a cena de overlay, a view, a criação da raiz e das peças (com as `GizmoParts`), o encaixe e o render pass.
  - A lógica (`GizmoSystem`/`FilamentGizmoSystem`) perdeu esses métodos, as peças e o `engine`; o construtor dela ficou `(viewHeight, viewWidth)`.
  - O "ciclo fora do frame" do overlay deixou de existir: o flush do renderer absorveu a instanciação e a deleção.
- **Scene:**
  - O `create` virou `CreateCommand`. Os dados e os materiais clonados vão em `shared_ptr`, porque o `std::function` exige lambda copiável (D16).
  - O `get` não bloqueia (D35).
  - O `destroy(id)` virou `DestroyCommand` e devolve `true` (enfileirado). A sobrecarga com `unique_ptr` usa o id do objeto.
  - Saíram o `m_systems`, o `addSystem`, o `removeSystem` e o `getSystemOfType`. O `getNode` e o `getAll` não mudaram.

### Revisão do gizmo (2026-11-17)

> O Pedro avaliou a divisão do gizmo e decidiu: "O gizmo é uma forma de manipular objetos da cena, ele não é de render, ele é uma lógica da cena [...] Ele deveria mais ser um sistema no SceneThread que faz comandos para o SceneRenderThread." Depois: "ok, implemente assim". As escolhas abaixo foram respondidas antes da implementação.

### DV-30 — Gizmo como system da SceneThread; overlay genérico no renderer
- **Handoff:** §3.10, D66 e Fase 3, item 7 (classe nova de render do gizmo no renderer; raiz e peças criadas no setup do renderer); Fase 5, itens 1, 4 e 5.
- **Respostas do Pedro (2026-11-17):**
  - Escopo: "Antecipar a SceneThread" (o item 1 da Fase 5, com a parte do gizmo da Fase 5).
  - Overlay: "Overlay genérico do renderer".
  - Input: "Manter o digestInput".
- **Feito:**
  - **`SceneThread : ManagedEngineThread`** (`include/core/scene/SceneThread.h`, `core/src/scene/SceneThread.cpp`), com o nome `"scene"`:
    - o `update` chama o `onFrameBegin` e depois o `onFrameEnd` dos systems e manda o lote dos commits (DV-32);
    - sem originais, o `finalizeDeletion` não faz nada;
    - o `cleanup` destrói os systems.
  - **Overlay no renderer:** o `FilamentGizmoRenderSystem` foi apagado, e a cena, a view e o render pass do overlay foram para o `FilamentSceneRenderer`:
    - criados no `setup`;
    - desenhados no `update`, depois dos `postRenderScene` e antes da UI;
    - destruídos no `cleanup`, antes da câmera e do Engine.
    - O `getOverlayScene()` entrega a cena ao gizmo.
  - **`createGizmo(overlayScene)`, a tarefa de setup da SceneThread:** substitui a D66. O gizmo (`GizmoSystem`/`FilamentGizmoSystem`) recebeu de volta as `GizmoParts` no construtor, e o `createGizmo`:
    1. faz o `create` da raiz (um `Asset3dData` vazio, `"gizmo_root"`) e das 9 peças;
    2. faz o `find` das cópias e espera;
    3. encaixa pelas cópias: cada peça vira filha da cópia da raiz (`addChild` + `setParent` do transitório);
    4. comita as peças em lote.
    - Os passos 1, 3 e 4 foram substituídos pela DV-34: um `create` só, sem encaixe.
  - **Classe concreta:**
    - `createRoot`/`createPart` fazem os `create` na cena de overlay, com o transform da Filament (o `createRoot` saiu na DV-34);
    - `viewportSize()` lê a cópia do `ViewportConfig`, recebida por `setViewportConfig`;
    - o construtor `(viewHeight, viewWidth)` saiu.
  - **A lógica trabalha sobre as cópias:**
    - a raiz (o `m_root` virou `unique_ptr<Asset3dInstance>`);
    - a câmera (o `setCamera` recebe a cópia);
    - os selecionados (`setOperatingAssets`).
    - A escala da raiz e o arrasto dos selecionados escrevem nos transitórios e vão no lote do update. A raiz só é comitada quando a escala muda, porque o commit leva uma cópia profunda dela.
  - **Picking:** o `intersectGizmo` usa a sobrecarga do selector sobre as cópias, com a cópia da raiz (§3.9). O `coneHalfAngle` ficou sem uso.
  - **Bounding box da raiz:** a raiz que vem da factory não é mesh, então o cálculo do `getCompleteBoundingBox` foi copiado para um helper privado do gizmo.
  - **Input:** o `digestInput(SDL_Event)` ficou. A chamada da `main.cpp` foi comentada com `TODO [Fase 4]`.
  - **Configurer:** voltou a montar as `GizmoParts` e as entrega ao gizmo. O `setCamera` com o original foi comentado, com `TODO [Fase 7]`: a câmera e o `ViewportConfig` são cópias, e a tarefa de setup chama o `createGizmo`.
- **Fica para as fases do plano:**
  - os finds da câmera e do `ViewportConfig`, que são compartilhados entre os systems (Fase 5, item 5);
  - o registro (`addSystem`/`addSetupTask`) e o lançamento da SceneThread (Fase 7).

### DV-31 — Parent no applyChanges, com o id do pai como dado e transferência de posse
- **Respostas do Pedro (2026-11-17):**
  - Encaixe: "Faça o parent ser modificado no ApplyChange. Se o parent for uma cópia, procura o correspondente real na thred original".
  - Como a cópia leva o pai: "Id do pai como dado, e um Memory para olhar isso com mais atenção, como isso afeta o resto do desenho."
  - Posse: "Transferir a posse".
- **Feito:**
  - **`Asset3dInstance::getParentId()`:**
    - no original, devolve o pai real;
    - na cópia, devolve o pai copiado ao qual ela está ligada ou, no topo, o id que veio do original.
    - O id do topo fica num campo novo, `m_parentId`, preenchido no construtor de cópia. A cópia da cópia o carrega.
  - **`Asset3dInstance::applyParentChange(changed)`** (protegido): é chamado primeiro no `applyChanges` da `FilamentAsset3dInstance`, da `FilamentMeshAsset3dInstance` e da `FilamentCameraAsset3dInstance`. Se o id mudou:
    1. acha o pai real com `findObject` na thread dona;
    2. solta o nó de quem o possui;
    3. entrega o nó ao `children` do novo pai;
    4. parenteia o backend pelo `setParent` do transform.
  - **Soltar uma raiz:**
    - `EngineThread::releaseSceneRoot(scene, id)` é um virtual público que devolve `nullptr` na base.
    - O `FilamentSceneRenderer` o sobrescreve: converte a referência da D52 (`const void*`) para o tipo da Scene, como o `finalizeDeletion`, e chama o `Scene::releaseRoot(id)`.
    - O `Scene::releaseRoot(id)` é novo e público: tira a raiz do mapa sem destruí-la.
    - **Os três saíram na DV-35**, e trocar o pai de uma raiz virou INDEFINIDO.
  - Memória: `parent-id-as-data-in-copies.md`.
- **INDEFINIDOS** (não implementados; nesses casos o `applyChanges` ignora a troca de pai):
  - desligar o pai, com a cópia sem pai e o original com pai: não está definido para onde vai a posse;
  - pai em outra thread, já marcado para deleção, o próprio nó ou um descendente dele;
  - nó sem dono conhecido (fora de uma Scene e sem pai);
  - trocar o pai de uma raiz, desde a DV-35;
  - troca de pai entre Scenes diferentes: a Scene dona (D52) do nó movido não é atualizada, e a entidade continua na `filament::Scene` de origem. Hoje esse caso não é bloqueado.

### DV-32 — Lote de commits na EngineThread base
- **Lacuna:** o update da SceneThread "faz o enqueueBatch dos commits do update (D43)", mas o plano não dizia como os systems entregam as cópias.
- **Resposta do Pedro (2026-11-17):** "Na EngineThread base".
- **Feito:**
  - `queueCommit(copia)` monta um `CommitCommand` com cópia própria (como o `commitAsync`) e o guarda num lote por thread dona.
  - `sendQueuedCommits()` faz um `enqueueBatch` por thread dona.
  - Os dois só rodam na própria thread (com assert), sem trava.
  - A SceneThread manda o lote no fim do `update`, e o `createGizmo` manda o dele no fim da tarefa de setup.

### Notas da revisão do gizmo
- A `SceneThread` não chama `stop()` no destrutor, conforme o INDEFINIDO da DV-11.
- `FilamentOverlayScene`: só os comentários mudaram, porque quem a desenha agora é o renderer.
- A referência da D52 (`const void*`) ganhou mais um uso, o `releaseSceneRoot` do renderer. A memória `scene-owner-reference-const-void.md` registra isso. Esse uso saiu na DV-35.

### DV-33 — A lógica de seleção de volta ao ObjectSelectorSystem (2026-11-27)
- **Contexto:** o Pedro estranhou o `intersect` do selector comentado (DV-25). Ele esperava que a lógica continuasse no selector e fosse mandada como lambda, num comando, para a thread certa. À pergunta "Devolvo agora a lógica de seleção ao ObjectSelectorSystem?", respondeu "Sim, agora". É o item 3 da Fase 5 (§3.9), sem a chegada do clique.
- **Respostas do Pedro (2026-11-27):**
  - Clique: "Não faça o click chegar ao selector por enquanto, faça só quando for fazer os binds lá na frente, isso não precisa funcionar agora".
  - Gizmo com ação em curso: "Predicado injetado".
  - Ponto médio: "O próprio gizmo".
- **Feito:**
  - **Fases larga e fina:** o `intersect(origin, ray, cone)` voltou a funcionar.
    - O predicado de antes viaja no `FindCommand`, com capturas por valor, e roda na dona da Scene, sobre os originais.
    - O selector espera o future e faz a fase fina sobre as cópias.
    - O trabalho fica num helper privado (`intersectCopies`), que também entrega as cópias. O `intersect` público as descarta.
    - O predicado ganhou `if (node->parent) return false;`: o `find` da Fase 3 percorre todos os nós da Scene, e o de antes só via as raízes.
  - **Seleção sobre cópias:** o `pick(origin, ray, cone, aditivo)` (privado) faz os passos 2 a 8 da §3.9:
    1. acha a cópia atingida;
    2. limpa a seleção, se o clique não é aditivo;
    3. guarda a raiz copiada que possui o nó (`m_selectionCopies`);
    4. atualiza o `HighlightSet`.
    - O `addSelected` passou a deduplicar pelo id, e o `clearSelected` solta as raízes copiadas.
  - **`HighlightSet`:** `setHighlightSet(copia)`. Os ids selecionados vão para a cópia, que é comitada no lote do update.
  - **Deleção:** o `onFrameBegin` do selector solta as cópias com `isDeleted()` e as raízes copiadas que ficaram sem nó selecionado. Depois avisa o callback e atualiza o `HighlightSet`.
  - **Predicado:** o `setPickingAllowed(std::function<bool()>)` guarda o "posso fazer o picking?", que o configurer monta na Fase 7.
  - **Gizmo:** o `setOperatingAssets` põe a cópia da raiz no centroide dos objetos recebidos e a comita no lote. Com a seleção vazia, a raiz fica onde está, como na main de antes.
- **Fica para a Fase 4** (com os binds):
  - o registro do clique;
  - o cálculo do raio a partir do pixel (cópia da câmera + tamanho da cópia do `ViewportConfig`);
  - a consulta do predicado e a chamada do `pick` no `onFrameBegin`;
  - a pergunta sobre o que fazer quando o predicado não foi definido.
- **Não verificado pelo compilador:** o `pick` e o `findById` não têm chamador, então o template não os instancia e o build não checa o corpo deles por inteiro. O mesmo vale para o `createGizmo` da DV-30, que só a tarefa de setup da Fase 7 vai chamar.

### DV-34 — O gizmo nasce num create só (2026-11-28)
- **Contexto:** o Pedro perguntou por que o `releaseSceneRoot` existia. Só o encaixe das peças do gizmo (DV-30) chegava nele: cada peça nascia como raiz da Scene e trocava de pai pelo `applyChanges` (DV-31). Ele perguntou se as peças podiam já nascer filhas da raiz e, entre as duas formas apresentadas, escolheu "Um create só". A outra era um `create` com o id do pai, que mudaria o `CreateCommand`.
- **Respostas do Pedro (2026-11-28):**
  - Materiais: "Nome único por peça". Nos 9 FBX, as 3 peças de cada eixo usam o mesmo nome de material (`Axis_X_Red`, `Axis_Y_Green`, `Axis_Z_Blue`), e a factory acha o material pelo nome num mapa único da árvore toda.
  - Como achar cada peça na cópia: "Por nome".
  - Virtuais: "Reusar o createPart".
- **Feito** (`GizmoSystem.h`, `FilamentGizmoSystem` .h/.cpp):
  - O `createGizmo` monta um `Asset3dData` `"gizmo_root"` com clones das 9 peças como filhas e chama o `createPart` uma vez, com a árvore inteira. Os clones deixam o `m_parts` intacto.
  - Cada clone recebe o nome do slot (`toString(GizmoAction)`, por exemplo `MOVE_X`). Os materiais da peça e o `materialName` dos meshes dela ganham o slot na frente (`MOVE_X/Axis_X_Red`), então cada peça continua com a própria `MaterialInstance`.
  - O `find` pede só a raiz, que chega como cópia profunda, com as peças (§3.10). Cada peça é achada pelo nome, descendo a árvore: a factory processa o dado da raiz duas vezes, e as peças ficam sob um nó intermediário `"gizmo_root"`. O `m_partIds` é preenchido pelas cópias.
  - Saíram o encaixe pelas cópias e os commits dele, o `createRoot` (base e Filament) e o `#include <set>`.
- **Consequência:** nada chama mais o `applyParentChange` (DV-31) nem o `releaseSceneRoot`. A troca de pai pelo `applyChanges` continua no código, para qualquer nó que troque de pai. Na DV-35, o Pedro mandou remover o `releaseSceneRoot`.
- **Riscos, não verificados (só aparecem em runtime, Fase 9):**
  - hoje o local da raiz importada de cada FBX é aplicado duas vezes, porque a factory processa o dado da raiz duas vezes. Dentro da árvore do gizmo, ele passa a ser aplicado uma vez. Se algum desses locais não for a identidade, a peça muda de lugar, de rotação ou de tamanho;
  - um mesh cujo `materialName` não casa com nenhum material caía no primeiro material da própria peça; agora cai no primeiro material do gizmo.
- **Não verificado pelo compilador:** o `createGizmo` continua sem chamador (Fase 7), então o build não checa o corpo dele por inteiro.

### DV-35 — O releaseSceneRoot saiu, e trocar o pai de uma raiz é INDEFINIDO (2026-11-28)
- **Contexto:** o Pedro questionou o `releaseSceneRoot` na `EngineThread`: a Scene não deveria aparecer lá, e a base não fazia nada. Desde a DV-34, nada o chamava. As opções apresentadas foram uma base não-template da Scene, um callback de soltar por raiz, uma interface implementada só pelo renderer e a remoção.
- **Resposta do Pedro (2026-11-28):** "Remover".
- **Feito:**
  - saíram o `EngineThread::releaseSceneRoot` (.h/.cpp), o override do `FilamentSceneRenderer` (.h/.cpp) e o `Scene::releaseRoot`;
  - o `releaseFromOwner` só solta o nó do `children` do pai. Sem pai, devolve `false`, e o `applyParentChange` ignora a troca;
  - saiu o `#include <cassert>` do `Asset3dInstance.h`, que só servia ao assert do release.
- **INDEFINIDO:** trocar o pai de uma raiz, que é da Scene. O comentário fica no `releaseFromOwner`, junto do nó sem dono conhecido (DV-31), que cai no mesmo ponto.
- **Consequência:** a posse transferida pelo `applyChanges` (DV-31) só vale para nós que já têm pai. A `EngineThread` não menciona mais a Scene. O `const void*` da D52 continua no filtro do `find` e no `finalizeDeletion` (D69).

---

## Fase 4

> As perguntas foram feitas antes da implementação (2026-11-29), e o Pedro respondeu todas.

### DV-36 — A ViewThread no core, falando com a janela pela View
- **Lacuna:** a ViewThread chama o SDL (`Init`, `SDL_PollEvent`, `SDL_Quit`), e o `include/core` não pode incluir SDL nem Filament.
- **Resposta do Pedro (2026-11-29):** "No core, pela View".
- **Feito:**
  - **`ViewThread : ManagedEngineThread`** (`include/core/view/ViewThread.h`, `core/src/view/ViewThread.cpp`), com o nome `"view"` e a View no construtor:
    - o `setup` chama o `Init` da View e publica o handle nativo e o tamanho antes do ready (`getNativeWindow`, `getWidth`, `getHeight`, D70);
    - o `update` chama o `PollEvents` da View, sinaliza a saída, cuida do resize e roda os binds;
    - o `cleanup` destrói os binds e chama o `Shutdown` da View;
    - o `finalizeDeletion` tira dos contêineres as ações, os contextos e os bindings marcados.
  - **Sinal de saída** (nome mecânico, §2.8): `waitForQuitRequest()`, liberado no primeiro `SDL_QUIT` ou fechamento da janela.
  - **`setViewportOwner(EngineThread*)`:** a thread a quem o update pede a cópia do ViewportConfig.
  - **`View` (core)** ganhou `getNativeWindow()`, `Shutdown()` e `PollEvents(InputEvent&, bool& quit, std::optional<glm::ivec2>& resized)`. O `SDLFilamentView` os implementa: o laço de `SDL_PollEvent` trata o `SDL_QUIT`, o fechamento e o `SDL_WINDOWEVENT_SIZE_CHANGED` e passa o resto ao `SdlInputTranslator`.
  - **`SdlInputTranslator`** (`include/filament/view/SDL`, `filament/view/SDL`): o switch do laço da main e uma cópia do `sdlKeyToInputKey`. A cópia da main sai na Fase 7, com o laço antigo.
- **Correção pedida** (resposta "Corrigir"): o `SDLFilamentView::Init()` devolve `false` quando o `SDL_Init` falha (era `-1`, que virava `true`). O warning C4305 some.
- **Ajuste para o Shutdown:** o `m_window` do `SDLFilamentView` passou a começar em `nullptr`, porque o `cleanup` roda mesmo com o `Init` falho.
- **Notas:**
  - A roda do mouse continua sem tradução, como no laço da main.
  - O resize que chega antes da cópia do ViewportConfig fica guardado e vai quando ela chegar. O find é um só: se voltar vazio ou quebrado, não há resize.

### DV-37 — ViewportConfig: base no core, derivada na Filament
- **Lacuna:** a ViewThread no core precisa achar e comitar o ViewportConfig, que era só da Filament.
- **Resposta do Pedro (2026-11-29):** "Base no core".
- **Feito:**
  - **`ViewportConfig` (core,** `include/core/scene/config/ViewportConfig.h` + `core/src/scene/config/ViewportConfig.cpp`**):** o tamanho, a cópia (só dados) e o `applyChanges`, que grava o tamanho.
  - **A classe da Filament virou `FilamentViewportConfig`** (`include/filament/scene/config/FilamentViewportConfig.h` + `.cpp`; os arquivos antigos saíram). Ela deriva do core, guarda a View e a câmera e sobrescreve o `applyChanges`: compara, grava pela base e reproduz o resize. A cópia é a do core.
  - O renderer cria a `FilamentViewportConfig`, e o `createViewportConfig` devolve o tipo do core. O `FilamentGizmoSystem::setViewportConfig` recebe o tipo do core.

### DV-38 — Binds
- **Lacuna:** a §3.12 não dizia quem possui quem, como o bind chega à ação, o que o evento leva, como os modificadores casam nem como o evento bruto chega à UI.
- **Respostas do Pedro (2026-11-29):**
  - Arranjo: "Contexto possui bindings".
  - Hold, Tap, Chord e compostos: "Nem sequer adicionado comentário 'indefinido'". Não entraram, nem como comentário no código.
- **Feito** (`include/core/input`, `core/src/input`):
  - enums em `InputEnums.h`: `INPUT_ACTION_TYPES` (BUTTON, AXIS_1D, AXIS_2D), `INPUT_TRIGGERS` (PRESSED, RELEASED), `INPUT_ACTION_PHASES` (NONE, STARTED, ONGOING, TRIGGERED, COMPLETED) e os bits `INPUT_MODIFIERS` (CTRL, SHIFT, ALT);
  - `ActionState` (valor + fase), possuído pela `InputAction` (tipo + estado);
  - `InputBinding`: tecla, eixo ou bruto; modificadores; gatilho opcional; dead zone, negar e escalar; o id da ação; o handler e a thread de destino;
  - `InputContext`: prioridade, consumo, os bindings que possui e a tabela (entrada, modificadores) → bindings, refeita no `applyChanges` do contexto e no do binding;
  - todos são `EngineThreadBounded` da ViewThread, que possui as ações e a pilha de contextos (`addAction` e `pushContext`, só na própria thread);
  - eventos (nomes mecânicos, §2.8): `InputActionEvent` (valor, fase, posição do ponteiro e teclas pressionadas) e `RawInputEvent` (a entrada do frame, para a UI).
- **O laço** (`ViewThread::processInput`):
  1. a tradução vem da View;
  2. o estado bruto guarda as teclas pressionadas e a posição do ponteiro, atuais e anteriores;
  3. a pilha é percorrida da maior prioridade para a menor. Em cada contexto, o bind bruto recebe a entrada do frame (quando houve entrada), e as teclas pressionadas ou soltas no frame e o eixo `MOUSE` (delta) procuram os bindings cujos modificadores estão pressionados;
  4. cada binding processa o valor (dead zone, negar e escalar, nesta ordem), avalia o gatilho e grava valor e fase na ação. Se disparou, a ViewThread faz o `invoke` do handler na thread de destino.
- **Fases:**
  - PRESSED dispara ao pressionar (TRIGGERED), fica ONGOING e termina COMPLETED;
  - RELEASED fica STARTED e ONGOING e dispara ao soltar (TRIGGERED);
  - sem gatilho, dispara em todo frame com valor (TRIGGERED) e termina COMPLETED.
- **Consumo:** um contexto que consome tira dos de baixo a tecla ou o ponteiro que casou nele; o bind bruto não é consumido. Nenhum contexto consome nesta refatoração.
- Botão e eixo 1D gravam só o x do valor.

### DV-39 — O clique chega ao selector
- **Contexto:** a DV-33 deixou o clique para os binds.
- **Respostas do Pedro (2026-11-29):**
  - Sem predicado definido: "Roda".
  - Tamanho do viewport: "Manter o virtual mas grave um memory dizendo que isso pode ser melhorado" (memória `viewport-size-virtual-can-improve.md`).
- **Feito:**
  - `ObjectSelectorSystem::requestPick(pixel, aditivo)`: o handler do bind só registra o pedido (§3.9, passo 2). Um clique novo no mesmo frame substitui o anterior.
  - O `onFrameBegin` faz o picking: a origem é a posição da cópia da câmera; o raio sai do `calcScreenPixelRay`, com o tamanho do `viewportSize()` e o alcance 10000; o cone é o FOV × 0,5; depois vem o `pick`. Sem predicado, o picking roda.
  - `viewportSize()` virtual na base, com padrão 0,0, porque o gizmo instancia a base. O `FilamentObjectSelectorSystem` o sobrescreve com a cópia do ViewportConfig (`setViewportConfig`, tipo do core).
- **Fica para as fases do plano:** o bind do clique e o handler que chama o `requestPick` (configurer, Fase 7); os finds das cópias da câmera e do ViewportConfig (Fase 5, item 5).
- **Compilador:** o `pick` e o `findById` da DV-33 passaram a ser checados pelo build. O `onFrameBegin` os chama, e ele é virtual, instanciado com o `FilamentObjectSelectorSystem` que o configurer cria. O `createGizmo` (DV-30) continua sem chamador.

---

## Fase 5

> As perguntas foram feitas antes da implementação (2026-11-29), e o Pedro respondeu todas. Os itens 1 (SceneThread, DV-30) e 3 (seleção, DV-33 e DV-39) já estavam feitos.

### DV-40 — A entrada da navegação e do gizmo pelos eventos dos binds
- **Lacuna:** como os handlers dos binds (lambdas do configurer, Fase 7) chegam aos systems, com a lógica neles (regra 7).
- **Resposta do Pedro (2026-11-29):** "Faça Evento direto, mas deixe a outra ideia salva em um memory" (memória `system-input-intent-methods-idea.md`).
- **Feito:** os systems recebem o `InputActionEvent`, e o handler só repassa.
  - `EditorNavigationSystem`:
    - `onLookToggle(evento)`: o botão direito; o valor diz se pressionou (1) ou soltou (0);
    - `onLook(evento)`: o delta do mouse, que só vira olhar com o botão direito segurado (`VELOCITY_LOOK`, `MAX_PITCH`, como hoje);
    - `onMovement(NAVIGATION_MOVEMENTS, evento)`: W/S/D/A/Espaço/Ctrl esquerdo. O enum é novo: FRONT, BACK, RIGHT, LEFT, UP, DOWN.
  - `GizmoSystem`:
    - `onPointerMove(evento)`: o raio do arrasto, pelo `event.pointer`;
    - `onPointerButton(evento)`: o botão esquerdo. Pressionar acha a peça e começa a ação, soltar termina. Antes, ele atualiza o raio, como o `digestInput` fazia em todo evento.
  - Saíram o `digestInputEvent(SDL_Event)`, o `digestInput(SDL_Event, pixel)` e os `#include` do SDL dos dois headers.
  - A main teve as duas chamadas comentadas, com `TODO [Fase 7]`.
- **Notas:**
  - Antes, pressionar qualquer botão do mouse mexia na flag do olhar (`left_button_down = (botão == direito)`), então um clique esquerdo com o direito segurado desligava o olhar. Com os binds, só o bind do botão direito mexe nela.
  - "Gizmo antes da seleção" (§3.9): os dois handlers rodam no flush, na ordem dos invokes. O bind do gizmo tem de vir antes do bind do selector (configurer, Fase 7).
  - O gizmo ganhou um teste de câmera nula nos dois métodos. O `digestInput` usava a câmera sem testar.
  - Os handlers não têm chamador até a Fase 7. O que depende do tipo do template (no gizmo, quase tudo) só é checado pelo compilador quando o configurer os ligar.

### DV-41 — Navegação: template, cópia da câmera e o dt da thread
- **Respostas do Pedro (2026-11-29):**
  - Como a navegação chega à cópia da câmera: "Virar template".
  - Coerência da cópia: "A navegação grava o local". O `lookAt` da cópia só guarda o alvo (R19), e o `calcScreenPixelRay` usa o `getWorldMatrix`, que ficaria com a rotação da hora do find.
- **Feito:**
  - `EditorNavigationSystem<TransformType>`, com `setCamera(cópia)`. O construtor com o `onUpdateNavigationCallback` saiu.
  - No `onFrameBegin`, com o botão direito segurado, a navegação grava na cópia o local inteiro (`inverse(lookAt(eye, alvo, up))`), guarda o alvo (`lookAt`) e comita no lote. O `currentCamLocation` passou a ser o eye.
  - O dt é o parâmetro do `onFrameBegin` (o dt da SceneThread), no lugar do timer `static` do SDL.
  - O `EditorSceneConfigurer` e o `FilamentEditorSceneConfigurer` devolvem o template. O configurer Filament cria a navegação sem callback.

### DV-42 — As cópias compartilhadas na SceneThread e a tarefa de setup
- **A posse foi substituída pela DV-43:** o `adoptCopy` saiu, e as cópias passaram para os systems. A tarefa de setup continua.
- **Resposta do Pedro (2026-11-29):** "A SceneThread". Ele pediu para confirmar que não há concorrência. Confirmado: os systems estão registrados na SceneThread, e tudo o que toca as cópias (handlers no flush, hooks no update, tarefa de setup) roda nela, um passo de cada vez.
- **Feito:**
  - `SceneThread::adoptCopy(cópia)`: a thread possui as cópias e devolve o ponteiro emprestado. Elas são soltas no `cleanup`, depois dos systems.
  - `FilamentEditorSceneConfigurer::setupSceneThreadCopies(sceneThread, selector, gizmo, navigation)`: a tarefa de setup da SceneThread, que a Fase 7 registra. Ela faz, em ordem:
    1. o find com espera, no renderer, das cópias da câmera, do ViewportConfig e do HighlightSet;
    2. a adoção das cópias pela SceneThread;
    3. a entrega dos ponteiros (selector: câmera, ViewportConfig e HighlightSet; gizmo: câmera e ViewportConfig; navegação: câmera);
    4. o `createGizmo`, na cena de overlay.
  - Há uma cópia de cada, compartilhada. A navegação escreve na câmera, e o selector e o gizmo leem dela.
  - O `setCamera` do selector com a câmera original, no `getObjectSelectorSystem`, foi comentado: a câmera agora é a cópia.
- **Notas:**
  - O `createGizmo` passou a ser checado pelo build, porque o `setupSceneThreadCopies` não é template e o chama.
  - O `getOverlayScene()` é lido da SceneThread depois do ready do renderer, e o `create`/`find` da cena de overlay podem ser chamados de outra thread (D68).

### DV-43 — A posse das cópias vai para os systems
- **Contexto:** depois de ver as outras opções da DV-42, o Pedro respondeu (2026-11-29): "Mudei de ideia, agora quero que a posse vá para os systems". É a opção "Os systems": quem escreve possui.
- **Feito:**
  - O `adoptCopy` e as cópias guardadas na `SceneThread` saíram. A `SceneThread` voltou a ser a do commit da Fase 3.
  - A navegação possui a cópia da câmera, porque é quem escreve nela: `setCamera(unique_ptr)` e `getCamera()`. O selector e o gizmo a recebem emprestada (`setCamera(ponteiro)`).
  - O selector possui a cópia do `HighlightSet`: `setHighlightSet(unique_ptr)`.
  - O `ViewportConfig` é só lido, então o selector e o gizmo têm uma cópia cada um, com dois finds: `setViewportConfig(unique_ptr)` no `FilamentObjectSelectorSystem` e no `FilamentGizmoSystem`.
  - `setupSceneThreadCopies(selector, gizmo, navigation)`: o parâmetro da `SceneThread` saiu. A posse muda de tipo por um helper privado, `takeCopyAs<T>`.
- **Consequências** (as da opção):
  - Sem navegação, ninguém possui a câmera, e o selector e o gizmo ficam sem ela.
  - A ordem de destruição dos systems importa: o selector e o gizmo não podem usar a câmera emprestada no destrutor. Hoje o `destroySystems` faz `clear()` na ordem de registro (gizmo, selector, navegação), então a navegação morre por último.
  - As duas cópias do `ViewportConfig` não acompanham um resize, como acontecia com a cópia única.

---

## Fase 6

> As perguntas foram feitas antes da implementação (2026-11-29), e o Pedro respondeu todas.

### DV-44 — A UIThread agnóstica no core, implementada pela CEF; a main é a dona
- **Lacuna:** o renderer criava o `CEF_Filament_UIRendererThreaded` no setup dele, e a `FilamentScene` o possuía. Só que uma EngineThread precisa nascer antes do primeiro launch (DV-02), então a UI tem de ser criada pela main.
- **Resposta do Pedro (2026-11-29):** "CEF vira UIThread; main dorna. Mas o CEF_FIlament_UIRendererThreaded não ganha a base UnmanagedEngineTherad. Você criar uma base agnóstica UIThread, essa sim receberá UmanagedEngineThread e o CEF_FIlament_UIRendererThreaded heradrá/implementará essa UIThread".
- **Feito:**
  - **`UIThread : UnmanagedEngineThread`** (core, `include/core/ui/UIThread.h` + `core/src/ui/UIThread.cpp`):
    - `pumpOnce()`: na primeira bombada, `bindCurrent` e `firstPump()`; em todas, `flush` → `update`; depois o backend reagenda pelo `schedulePump()`. Com a descida pedida, a última bombada faz o flush final, quebra as promises, chama o `cleanup()` e solta o `bindCurrent`, sem reagendar;
    - `requestStop()`: para de aceitar comandos e marca a última bombada;
    - `onUIReady()`: roda as tarefas de setup uma vez só (D65);
    - `update` e `finalizeDeletion` vazios: a entrada chega por invoke, e os elementos não são destruídos por comando nesta refatoração.
  - O `CEF_Filament_UIRendererThreaded` herda da `UIThread` e implementa o `schedulePump` (`CefPostDelayedTask`), o `firstPump` e o `cleanup`.
  - A main cria a UI antes do renderer (DV-02) e é a dona. O `FilamentSceneRenderer` a recebe no construtor e a entrega à `FilamentScene`, que a guarda emprestada: o parâmetro da `Scene` e da `FilamentScene` deixou de ser `unique_ptr`.
  - O construtor da UI perdeu o `filament::Engine`: a main a cria antes de o Engine existir, e ele já não era usado (os recursos Filament são do `UISurface`, D44).

### DV-45 — O start da UI vira o launch
- **Resposta do Pedro (2026-11-29):** "start vira o launch".
- **Feito:**
  - `start()`: guarda a URL e sobe a `m_cefThread`, sem esperar o ui_ready. Saíram o `m_cefReady`, o `m_uiAppReady` e a espera.
  - A `m_cefThread` só faz o `CefInitialize`, posta a primeira bombada na `TID_UI` e, na descida, espera o `OnBeforeClose` antes do `CefShutdown` (§3.14).
  - O browser nasce no `firstPump`, na `TID_UI`, e fecha no `cleanup`, na última bombada.
  - `stop()`: `requestStop()`, fim do laço da `m_cefThread` e join.
  - O ui_ready do `OnQuery` chama o `onUIReady()`, fora da bombada.
  - O `UIInstance::start()` deixou de chamar o `start()` da UI e só monta a raiz, que é o que a tarefa de setup do ui_ready vai fazer (Fase 7).
- **Constante de ajuste:** `PUMP_DELAY_MS = 1`, marcada `[AJUSTE NAO DECIDIDO PELO PEDRO]` (§2.8). O valor repete a espera de 1 ms das threads gerenciadas.

### DV-46 — UIElement como EngineThreadBounded, com os painéis donos dos filhos
- **Resposta do Pedro (2026-11-29):** "Cópia mínima, mas o applyChanges pode ter várias implementações diferentes. No caso do CEF_FIlament, provavelmente o applyChanges é que vai fazer a chamda para o CEF com o comando ou o valor atualizado que veio da cópia. Então, ele se mantem virtual, se existe alguma lógica que é comum a todos os applyChanges de todos os UIElements, pode por no appluChanges do pai, em cada um dos filhos implemente a leitura dos dados vinda da cópia (...) e chame a ponte para o CEF para que a atualização seja refletida no browser."
- **Feito:**
  - `UIElement : EngineThreadBounded`, com a thread dona no construtor. Nas classes da CEF, a dona é o próprio renderer, que é a `UIThread`, então os construtores delas não mudaram.
  - A cópia da base leva o id e o pai; os eventos ficam no original. O `applyChanges` da base é vazio, porque não há lógica em comum.
  - Cada elemento da CEF leva na cópia os seus dados (texto, marcado, opções e seleção, rótulo) e, no `applyChanges`, os aplica no original pela ponte JS (`updateElement`). Numa cópia, os setters só guardam o dado (R19).
  - Os painéis possuem os filhos: o `PanelGridCell` guarda um `unique_ptr`, e o `addChildComponent(unique_ptr)` devolve o ponteiro. A raiz fica com o `UIInstance`.
- **Notas:**
  - O `CEF_UITextElement` passou a guardar o texto, e o `getText()` devolve esse texto (antes devolvia vazio).
  - No combo box e no campo de texto, aplicar a seleção ou o texto avisa os interessados, como um set feito na própria UI.
  - O `applyChanges` do botão manda o rótulo novo no `updateElement`. Não verifiquei se o frontend React atualiza o rótulo.

### DV-47 — O OnPaint com o pool de frames
- **Resposta do Pedro (2026-11-29):** "Opção 3, mas grave um memory explicando a situação e as soluções possíveis pois vou analisar melhor depois". A opção 3 é "2, descarta e repinta"; a memória é `ui-frame-pool-analysis.md`.
- **Feito:**
  - Pool fixo de 2 frames (`FRAME_POOL_SIZE`). O `OnPaint` pega o frame que só o pool referencia, converte BGRA→RGBA nele, o põe na cópia do `UISurface` e faz `commitAsync`.
  - Sem frame livre, a pintura é descartada, e o CEF recebe `Invalidate(PET_VIEW)`.
  - A cópia solta o frame logo depois do commit, porque o comando leva uma cópia própria (D13). Assim, o frame volta livre ao pool quando o renderer o soltar.
  - `setUISurface(unique_ptr)`: a cópia é da UI e chega pela tarefa de setup do ui_ready; o find é da Fase 7. Antes dela, o `OnPaint` não comita (D65).
  - Saíram o `m_pixelBuffers`, os índices, o `m_swapMutex`, o `m_needsTextureUpdate` e o `m_uploadBuffer` (D45). O `resize` não mexe mais em buffers.

### Notas da Fase 6
- **Salvar (D59):** o clique faz o `find` das raízes (`!isDeleted()` e sem pai), espera as cópias profundas, monta o DTO com o `buildBaseSceneDto` e o `buildInstace3dDtos` e serializa, tudo na `UIThread`. O `toDto(scene)` do mapper, que lê os originais pelo `getAll`, ficou sem uso.
- **Carregar:** o código não mudou. Rodando no `OnQuery`, na `TID_UI`, o caller do `create` passa a ser a `UIThread`.
- **Deletar:** continua o TODO vazio (D71).
- **Input da UI:** o `sendInputEvent` continua com a lógica e roda na `TID_UI`, chamado pelo handler do bind bruto; a ligação é da Fase 7.
- **Main:** cria a UI antes do renderer, e o laço antigo continua até a Fase 7. Como o `UIInstance::start()` não sobe mais o CEF, a UI não sobe até a Fase 7 (D64).

---

## Fase 7

> As perguntas foram feitas antes da implementação (2026-11-29), em duas rodadas, e o Pedro respondeu todas.

### DV-48 — O renderer lê a janela da ViewThread
- **Lacuna:** pela DV-02, toda EngineThread nasce antes do primeiro launch, mas o handle nativo e o tamanho real da janela só existem depois do `view.waitReady()` (D70). O renderer os usa no setup (swapchain, viewport, projeção), e a UI usa o tamanho. Antes, o renderer recebia a `View*` e fazia `dynamic_cast` para o `SDLFilamentView`.
- **Resposta do Pedro (2026-11-29):** "Renderer lê da ViewThread".
- **Feito:**
  - O `SceneRenderer` recebe a `ViewThread*` no construtor, emprestada (a dona é a main). A `View*`, o `m_width` e o `m_height` saíram.
  - O `FilamentSceneRenderer::setup` lê da ViewThread o `getNativeWindow`, o `getWidth` e o `getHeight`. Sem handle, o setup falha, no lugar do antigo "View is not compatible".
  - A main cria a UI com o tamanho pedido e, depois do `view.waitReady()`, chama `ui->resize(largura, altura)` antes do `ui->start()`.

### DV-49 — Systems criados no configure, completados nas tarefas de setup
- **Lacuna:** na §3.3, o `addSystem` acontece antes de qualquer thread subir. Só que o `FilamentWireframeSystem` precisa do Engine e da `filament::Scene` (construtor), do tamanho (`initialize`), da Scene lite (`attachTo`) e do `HighlightSet` original, e tudo isso só nasce no setup do renderer. O selector também precisa da Scene (`attachTo`).
- **Resposta do Pedro (2026-11-29):** "Criar antes, completar depois".
- **Feito:**
  - O wireframe ganhou `setEngine` e `setFilamentScene`. O configurer o cria com `(nullptr, nullptr)`, o material e a cor. O `setupRenderThread` (tarefa de setup do renderer) entrega o Engine, a `filament::Scene`, o tamanho, a Scene e o `HighlightSet`.
  - O `attachTo` do selector foi para a tarefa de setup da SceneThread.

### DV-50 — A posição inicial da câmera pela navegação
- **Lacuna:** o `setCameraState(offsetEye, offsetEye + offsetCenter)` da main antiga saiu (D34), e a navegação só escreve na cópia com o botão direito segurado. Sem mais nada, a câmera começaria onde a Filament a cria.
- **Resposta do Pedro (2026-11-29):** "A navegação, ao receber".
- **Feito:** o `setCamera` da navegação grava na cópia o local (posição + rotação do lookAt) e o alvo, com o `offsetEye`/`offsetCenter` de sempre, e comita uma vez no lote (`queueCommit`). Roda na tarefa de setup da SceneThread, e o lote sai no primeiro update dela.

### DV-51 — Descida: a ViewThread checa quem recebe
- **Lacuna:** na descida (ui → scene → render → view), a ViewThread continua viva e mandando invoke para a UI e a SceneThread, que já pararam. O enqueue é descartado com assert em Debug (D54), contra o critério da Fase 9 ("nenhum assert dispara").
- **Respostas do Pedro (2026-11-29):**
  - "Checar quem recebe, mas grave um memory explicando o contexto e as possíveis soluções para eu pensar melhor depois".
  - Sobre o commit do resize, que vai por outro caminho: "Parece ser um problema menor, já que só acontece quando a janela muda de tamanho. Grave memory para ser resolvido depois".
- **Feito:**
  - `EngineThread::isAcceptingCommands()`, público.
  - A ViewThread só faz o invoke (bind bruto e bindings) se o destino ainda aceita comandos.
- **Fica como está** (memória `descent-commands-to-stopped-threads.md`):
  - A consulta e o enqueue não são atômicos. Se o destino parar entre os dois, o assert ainda dispara; a janela é pequena.
  - O commit do resize vai ao renderer pelo lote (`sendQueuedCommits`), sem a checagem. Se a janela mudar de tamanho entre o `render.stop()` e o `view.stop()`, o assert dispara.

### DV-52 — O configurer recebe as threads pelo configure()
- **Lacuna:** na §3.3, o configurer roda antes de qualquer thread subir, mas o `configure(SceneType* scene)` do `SceneConfigurer` recebia a Scene, que só nasce no setup do renderer. Ele também precisa da ViewThread, da SceneThread e da UI.
- **Resposta do Pedro (2026-11-29):** "Pelo configure()".
- **Feito:**
  - `SceneConfigurer::configure(ViewThread*, SceneThread*, UIThread*)`, sem retorno. As três classes são do core e entram por declaração adiantada no header. O renderer continua no construtor do `EditorSceneConfigurer`.
  - O `FilamentEditorSceneConfigurer` perdeu o width/height do construtor: o tamanho vem da ViewThread, dentro das tarefas.
  - O `getGizmoSystem` e o `getWireframeSystem` perderam a Scene.
  - O `configure` do `EditorSceneConfigurer`:
    1. cria os 4 systems;
    2. liga o callback seleção → gizmo e o predicado do picking (`setPickingAllowed`, DV-33);
    3. faz o `addSystem` (render: wireframe; scene: gizmo, seleção e navegação);
    4. chama o `setViewportOwner(renderer)` da ViewThread;
    5. registra as 4 tarefas de setup:
       - view: `createDefaultBinds` (DV-53);
       - render: `loadScene3dInstances` (a mesma lógica de antes) + `setupRenderThread`;
       - scene: `attachTo` do selector + `setupSceneThread`;
       - ui (no ui_ready): `setupUIThread` + `configureUI`.
  - As partes com tipos da Filament ficaram em três virtuais puras do `EditorSceneConfigurer`, que o `FilamentEditorSceneConfigurer` implementa (o modelo constava da pergunta):
    - `setupRenderThread(viewThread, wireframe)`: o `IblConfig` e o `DirectionalLightConfig` com os valores do `setIBL` e do `addDirectionalLight` de antes, o `ViewportConfig` e o `UISurface` com o tamanho da ViewThread, o `HighlightSet` e o resto do wireframe (DV-49);
    - `setupSceneThread(selector, gizmo, navigation)`: chama o `setupSceneThreadCopies` (Fase 5);
    - `setupUIThread()`: o find com espera da cópia do `UISurface` e o `setUISurface`.
  - O `getUIRenderer` do configurer Filament passou a devolver a UI pelo `UIInstance`. Pela Scene não dá, porque a tarefa de setup da ViewThread (os binds) a pede antes de o renderer subir.

### DV-53 — Os binds padrão num contexto só
- **Resposta do Pedro (2026-11-29):** "Um só, e devem ser de forma 'unificada'. Escreva um memory explicando muito detalhadamente o que está acontecendo para eu pensar melhor depois" (memória `input-binds-single-context.md`).
- **Leitura adotada de "unificada":** todos os binds no mesmo contexto, sem separar por destino (UI × cena). Avisado no relatório da fase.
- **Feito** (`EditorSceneConfigurer::createDefaultBinds`, na tarefa de setup da ViewThread): um `InputContext` de prioridade 0, sem consumo, com:
  - botão direito, PRESSED + RELEASED → `navigation->onLookToggle`;
  - W/S/D/A/Espaço/Ctrl esquerdo, PRESSED + RELEASED → `navigation->onMovement` (FRONT, BACK, RIGHT, LEFT, UP, DOWN);
  - eixo MOUSE (o delta, sem gatilho) → `navigation->onLook` e `gizmo->onPointerMove`;
  - botão esquerdo, PRESSED + RELEASED → `gizmo->onPointerButton`; depois, PRESSED → `selector->requestPick(posição, Shift esquerdo pressionado)`. O bind do gizmo vem antes (DV-40);
  - bruto → `ui->sendInputEvent(entrada do frame)`, na UIThread.
  - Uma `InputAction` por entrada: botão direito, cada tecla de movimento, eixo do mouse e botão esquerdo.
- **Notas:**
  - Pressionar e soltar viram dois binds com o mesmo handler. O valor do evento diz qual (1 e 0), como o handler espera (DV-40).
  - O `onPointerMove` do gizmo recebe todo movimento do mouse, como o `digestInput` recebia todo evento. O arrasto só acontece com uma ação em curso.

### DV-54 — O que saiu do SceneRenderer antigo (item 3)
- **Resposta do Pedro (2026-11-29):** marcou as três opções: "getCurrentCamera", "Parâmetro CameraType" e "ui->stop() no cleanup".
- **Feito:**
  - Saíram do `SceneRenderer`: a `View*`, o `m_width`/`m_height`, as linhas comentadas do `m_nativeWindowHandle`, os `#include` sem uso, o `getCurrentCamera` e o parâmetro `CameraType` do template (agora `SceneRenderer<SceneType>`).
  - O parâmetro `CameraType` do `EditorSceneConfigurer`, que ficou sem uso, também saiu. O `FilamentEditorSceneConfigurer` e a main mudaram junto.
  - Saíram do `FilamentSceneRenderer`: o override do `getCurrentCamera`, os `#include` do `SDLFilamentView` e do `View.h`, a linha comentada e o `uiRenderer->stop()` do `cleanup` (a descida é da main).

### Notas da Fase 7
- **Main (§3.3):**
  1. `CefExecuteProcess` primeiro;
  2. constrói a `ViewThread` (com o `SDLFilamentView`), a UI, o renderer e a SceneThread;
  3. cria o importer, o serializer, o mapper, o `UIInstance` e o configurer, e chama o `configure`;
  4. launch/waitReady de view, render e scene;
  5. `ui->resize` + `ui->start()`;
  6. `start()` de view, render e scene;
  7. `waitForQuitRequest()`;
  8. a descida: `ui->stop()`, `sceneThread.stop()`, `sceneRenderer.stop()`, `viewThread.stop()`.
- A ordem de construção é view, UI, render, scene (a §3.3 lista view, render, scene, UI). O renderer recebe a UI no construtor (DV-44), então ela nasce antes dele. Essa ordem define a dos produtores no flush.
- Saíram da main o laço antigo, o picking inline, o `postCommand` comentado do wireframe, o `sdlKeyToInputKey`, o `SDL_Quit` (é do `Shutdown` da View, no `cleanup` da ViewThread) e o `SCENE_PATH` sem uso. O importer passou a ser criado depois do `CefExecuteProcess`.
- Ficaram na main o `SetEnvironmentVariableA("OPENGL_DRIVER", ...)` e os `#include` do SDL.
- **TODOs [Fase 7] resolvidos:** os comentários do configurer (seleção → gizmo, `addSystem`, iluminação, `setCamera`/`attachTo` do gizmo, `setCamera` do selector) e os da main.
- **Falha na subida:** continua INDEFINIDA (DV-08). Se o setup da ViewThread falhar, o renderer falha sem handle, e o find da tarefa de setup da SceneThread fica esperando para sempre.
- **O `SceneType` do `SceneConfigurer`** ficou sem uso no `configure`; o template não mudou.

---

## Fase 8

> As perguntas foram feitas antes da implementação (2026-11-29), em três rodadas, e o Pedro respondeu todas.

### DV-55 — Verificação de acesso (D58): afinidade na subárvore, sem isenção
- **Lacunas:**
  - três tipos de cópia ficavam sem afinidade: os filhos de uma cópia profunda (DV-05), a cópia em montagem dentro do `copy()` (que chama `getTransform()` nos filhos novos) e as cópias próprias dos commits;
  - a forma da isenção do `applyChanges` e da destruição (D40), que o handoff deixa livre;
  - quais acessores recebem a macro (o handoff lista classes, não métodos).
- **Respostas do Pedro (2026-11-29):**
  - Afinidade: "Subárvore, sem afinidade livre".
  - Isenção: "Sobrecargas com flushAccess mas tem que haver uma forma dessas sobrecargas não serem usadas por alguém que vá usar a engine. Alguém que importa a engine e está construindo somente a lógica do jogo não pode ter acesso a esse método se não estaremos dando uma chance dele burlar o design da engine. Deixe isso tudo em um memory".
  - Acessores: "Estou começando a achar que essa solução é ruim, pois daí toda vez que formos adicionar um getter e setter novo vamos ter que lembrar de passar um flag que informa se o check de afinidade deve ocorrer ou não. Até onde eu sei, asserts não impedem o programa de executar. No momento, vamos deixar esses asserts ocorrendo e deixar um memory para resolver isso com alta prioridades depois." Ele também propôs um `noChecking` na `EngineThread`, consultado no `.`/`->`, com um `checkingThreadAffinity(bool)` nos objetos, e perguntou se ignorar a validação não indicaria concorrência ou perda de desempenho.
  - Respondido: não há concorrência nem custo nos acessos isentos (passagens de posse do flush), e um assert em Debug **para** o programa no MSVC. Com isso, a resposta final para o item: "Acessores de estado, sem isenção".
- **Feito:**
  - `EngineThreadBounded::checkAccess()` (protegido): assert de afinidade (a thread atual é a de afinidade; uma cópia sem afinidade passa) e assert de deleção (`!isDeleted()`).
  - A macro `LITE_CHECK_ACCESS()` no `EngineThreadBounded.h`: `this->checkAccess()` em Debug, vazia com `NDEBUG`. Sem mudança no CMake.
  - O flush (passo 6) põe a afinidade de quem pediu na subárvore copiada inteira, pelos `children` de `Node` (DV-05). O comentário INDEFINIDO saiu.
  - A macro nos getters e setters de estado: `Asset3dInstance` (transform, local, mundo, pai, visível), `MeshAsset3dInstance::getCompleteBoundingBox`, `FilamentAsset3dInstance::setVisible`, `FilamentMeshAsset3dInstance` (geometria, bounds, `setGeometry`, `setVisible`), `FilamentCameraAsset3dInstance` (matrizes, FOV, `lookAt`, `setProjection`), `ViewportConfig`, `IblConfig`, `DirectionalLightConfig`, `HighlightSet`, `UISurface::setFrame`, os widgets da UI (texto, marcado, opções, seleção, foco; `setText`/`setSelectedOption` do core) e os binds (`InputAction`, `ActionState`, `InputBinding`, `InputContext`).
  - Ficaram de fora: a identidade da base (`getId`, `getOwnerThread`, `isCopy`, `getOwnerScene`), o `isDeleted` (R4), os handles do backend (`getEntity`, `getFilamentEntity`, `getFilamentCamera`, `getEngine`, `getScene`, `getView`) e as ações que não são getter nem setter (`draw`, `upload`, `render`, `evaluate`, `registerEvent`).
  - **Sem isenção:** nenhum acessor tem versão com `FlushAccess`, e o `checkAccess(const FlushAccess&)` do esqueleto do handoff não foi criado (nada o chamaria).
- **O que ainda dispara assert num caminho legítimo** (memória `access-check-exemption-redesign.md`, alta prioridade): o `applyChanges` lendo uma cópia emprestada (`commitSync`, sem chamador hoje) e a deleção (carência e destruição; hoje não roda, porque o Deletar é TODO). As cópias aninhadas dos binds (o `ActionState` de uma `InputAction` copiada, os bindings de um `InputContext` copiado) não são `Node` e ficam sem afinidade, então passam sem verificação.

### DV-56 — Só Debug; pedidos de Release do handoff são ignorados
- **Lacuna:** o aceite da Fase 8 é "compila em Debug e em Release". A Release de referência, rodada antes de qualquer mudança da fase, compila todos os fontes, mas o link falha: 252 LNK2038 (`RuntimeLibrary` `MT_StaticRelease` × `MTd_StaticDebug`; `_ITERATOR_DEBUG_LEVEL` 0 × 2), todos do `libcef_dll_wrapper.lib`. É anterior à refatoração.
- **Resposta do Pedro (2026-11-29):** "Só Debug, e daqui para frente se o handoff pedir mais alguma vez em release só ignore. Registre isso como um novo desvio".
- **Feito:** o aceite da Fase 8 é só o Debug. A regra vale para o resto do handoff (memória `threading-pedro-rules.md`, regra 8).

### DV-57 — CLAUDE.md do projeto: também as outras seções
- **Lacuna:** a Fase 8 manda atualizar os cuidados 1–3, mas "Peças centrais" e "Estado atual" também descreviam o desenho antigo.
- **Resposta do Pedro (2026-11-29):** "Também as outras seções".
- **Feito:** o mapa rápido (a `main` como lançadora, `docs/architecture/threading/`, a referência da ARCHITECTURE para §7), as peças centrais (`EngineThread`, `Scene`, `SceneRenderer`, a UI, os systems nas threads), os cuidados 1–3 (o `get` não bloqueia e só vale na dona; os systems nas threads, sem lock; não há `postCommand`; a verificação de acesso em Debug) e o estado atual (branch `concurrence`, Fases 0–8, Fase 9 pendente). A referência "detalhes em ARCHITECTURE.md §12" passou a §5.

### DV-58 — ARCHITECTURE.md: a "§12" é a §5, e os outros trechos também
- **Lacuna:** a Fase 8 cita a §4 e a §12 da `docs/ARCHITECTURE.md`, mas o arquivo vai de 1 a 7; as armadilhas que o CLAUDE.md chamava de §12 são a §5. Outros trechos (a linha do Input e o parágrafo da main na §1, a árvore da §2, o roadmap da §6) também descreviam o desenho antigo.
- **Resposta do Pedro (2026-11-29):** "§4, §5 e os outros trechos".
- **Feito:** a §4 reescrita (o modelo de threads donas: tabela das threads, diagrama, comandos, flush, esperas, pontes e a ordem de subida e descida); os itens 1–4 e 9–15 da §5 atualizados, mais os itens 16 (só a dona toca o original; a verificação sem isenção), 17 (a descida, DV-51) e 18 (a Release não linka); a §1, a §2 e a §6 nos trechos do desenho antigo; uma nota no cabeçalho.

### DV-59 — Cópia dos três arquivos do handoff
- **Lacuna:** o item 3 manda copiar o handoff para `docs/architecture/threading/`, mas não cita os dois arquivos que o acompanham.
- **Resposta do Pedro (2026-11-29):** "Copiar os três".
- **Feito:** `HANDOFF-FINAL-v2.md`, `MEMORIA-fluxo-local.md` e `MEMORIA-adendo-R22-R29.md` copiados de `liteengine-handoff/liteengine-handoff-v2/`, idênticos (hash conferido).

### Notas da Fase 8
- **Documentação:** além do CLAUDE.md (DV-57) e da ARCHITECTURE.md (DV-58), atualizadas as partes que a refatoração mudou em `docs/core.md` (as §3, §4.4–4.16, §5, §6, §8.3, §9 e §10, mais a §11 nova, de threading), `docs/rendering/filament.md` (o mapa, o renderer e os objetos dele, a `FilamentScene`, as instâncias e o `TransientTransform`, a deleção, o IBL, o wireframe, o gizmo, o `SDLFilamentView` e as dívidas) e `docs/ui/cef.md` (o mapa, as threads, a classe central, o pipeline de pixels, o protocolo, o input, a ordem de inicialização e as dívidas).
- **Memórias (Parte 7):** atualizadas `threading-engine-thread-architecture` (a referência ao handoff copiado e os desvios posteriores), `threading-implementation-progress`, `threading-pedro-rules` (regra 8) e `build-not-reproducible` (a Release); nova `access-check-exemption-redesign`.
- **Compilação:** só Debug (DV-56), `EXIT=0`.
