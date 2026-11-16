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
- **Situação:** sem resposta; não impeditivo na Fase 1. O flush ainda **não** filtra pela Scene. Volta a ser pergunta quando a Scene passar a usar o find (Fase 3).

### DV-05 — INDEFINIDO: afinidade dos descendentes na cópia profunda (L3)
- **Handoff (§3.4, passo 6; §3.6):** o flush ajusta "afinidade = caller" na cópia; a cópia do `Asset3dInstance` é profunda (D50).
- **Lacuna:** ajustar só o nó do topo ou a subárvore copiada inteira. Opções levantadas: (a) percorrer a subárvore copiada pelos `children` de `Node`, como na marcação da D53; (b) só o topo (na Fase 8, o assert de afinidade dispararia quando a `SceneThread` usasse um filho copiado).
- **Situação:** sem resposta; não impeditivo na Fase 1. O flush ajusta **só o nó do topo**.

### DV-06 — INDEFINIDO: registro da raiz com o id pré-alocado (L4)
- **Handoff (D51; notas da Parte 4):** o `create` pré-aloca o id; ao instanciar, a raiz recebe esse id e o registro usa esse id.
- **Lacuna:** o construtor `EngineThreadBounded(EngineThread* owner)` sempre registra com um id novo do contador. Opções levantadas: (a) segundo construtor `(EngineThread* owner, int id)`; (b) método protegido no estilo do `setId` de hoje, que move a entrada do registro (o id novo fica perdido).
- **Situação:** sem resposta; não impeditivo na Fase 1 (nada instancia ainda). Volta a ser pergunta quando a raiz passar a ser registrada (Fases 2/3).

### DV-07 — INDEFINIDO: em que thread os systems são destruídos (L5)
- **Handoff (D39, D54):** os systems ficam na `EngineThread`; a sequência do `stop()` não fala deles.
- **Código:** hoje eles morrem no `cleanup()` do renderer (`m_scene.reset()`), na render thread, antes do `Engine`.
- **Lacuna:** opções levantadas: (a) a base os destrói na própria thread, logo antes do `cleanup()`; (b) a base dá ao `cleanup()` da filha um jeito protegido de destruí-los; (c) deixar que morram no destrutor.
- **Situação:** sem resposta; não impeditivo na Fase 1. Sem tratamento: eles morrem com a `EngineThread`, na thread que a destrói (a main), o que é errado para os systems com recurso de GPU.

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
