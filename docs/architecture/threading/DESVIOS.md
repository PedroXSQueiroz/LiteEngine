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
