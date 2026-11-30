# Adendo de memória — rodadas R22 a R30 (para anexar ao `MEMORIA-rodadas-pos-handoff.md`)

> O ambiente da nuvem foi reiniciado. A R22 e a P16 tinham sido gravadas **depois** do último zip enviado e se perderam. Estão recriadas aqui, junto com a R23 e a P17.

---

## R22 — Passo 0 do HANDOFF-IMPLEMENTACAO (2026-10-12)

| C | Pedro | Status |
|---|---|---|
| C1 | Perguntou se o `setup` virtual bastava e depois se o objetivo era só tirar o `start` das threads da main. | Esclarecido: o objetivo **não** é tirar o `start` da main (ele fica lá). O problema é **quem cria os objetos iniciais** (cena do arquivo, configs, elementos de UI), que têm afinidade de thread, quando o configurer roda na main (sem `caller`). Opções: (a) tarefas de setup; (b) `setup` virtual em subclasses por aplicação; (c) a main como produtora (caller nulo). **Resposta em R23: (a).** |
| C4 | ok | **D51** |
| C5 | Primeiro: ids contíguos + cast bastam. Depois, ao saber que o gizmo cria o mesmo tipo (`FilamentMeshAsset3dInstance`, de modo que o Salvar gravaria as peças do gizmo e o picking poderia acertá-las): "mudei de ideia, pode pôr a referência da Scene". | **D52** |
| C6 | ok | **D53** |
| C7 | Concorda com tudo, mas a proposta amarra o ciclo de vida a condições da Filament e do SDL. | **D54** + **P16** |
| C10 | ok | **D55** (D21 fechada) |
| C2, C3, C8, C9, C11, C12 | Perguntou se não são impeditivos. | **C2 é** (a cópia escreveria na Filament fora da render thread); os demais não. |

## P16 — Ciclo de vida amarrado à Filament e ao SDL. ANALISAR DEPOIS (pedido do Pedro, 2026-10-12)
- A ordem de subida e descida (View → Renderer → Scene/UI; descida inversa) existe por detalhes de tecnologias específicas: a swapchain da Filament é criada a partir da janela do SDL, e o `CefShutdown` precisa rodar na thread do `CefInitialize`.
- Isso deixa o ciclo de vida genérico da `EngineThread` dependente da Filament, do SDL e do CEF; trocar um backend quebraria a ordem.
- **A analisar:** um mecanismo genérico, por exemplo cada thread **declara dependências** ("o renderer depende da view") e uma camada de subida resolve a ordem (ordenação topológica), em vez de a ordem ficar codificada na main.

---

## R23 — C1 e C2 (2026-11-15)

| Item | Pedro | Resultado |
|---|---|---|
| C1 | **(a)** tarefas de setup. | **D49:** `addSetupTask` por thread, registrado pelo SceneConfigurer antes do início e executado no fim do setup da thread dona (na UI, na primeira bombada, com o CEF pronto). A main continua criando e subindo as threads. |
| C2 | **Solução provisória (que provavelmente vai durar):** a classe Filament de `Asset3dInstance` sabe se a instância é uma cópia (pela existência da referência ao original). Se for, as mudanças de transform vão para uma propriedade própria, **`TransientTransform`** (mat4), e o commit aplica o transitório na Filament. A solução final (P17) fica para depois. | **D50.** O agente verificou no código e apontou 5 ajustes (DESENHO-ATUAL §9.3), **a confirmar**: (1) os systems acessam `getTransform()->...` direto (`GizmoSystem.h:301-322,454,657`; `ObjectSelectorSystem.h:170`), então o **transform da cópia** precisa estar em modo transitório; (2) a leitura também é transitória (retrato tirado no `copy()`, na dona); (3) guardar `local` + `parentWorld` (o gizmo usa `setWorldMatrix` e `getPosition(true)`); (4) **flag de sujo**: o commit só aplica o transform se a cópia o alterou (evita sobrescrever com um retrato velho); (5) o transform não é o único estado ligado à Filament: `FilamentMeshAsset3dInstance::setVisible` chama `RenderableManager::setLayerMask` (`.cpp:65-75`), e a câmera chama `lookAt`/`setProjection`. Regra R19: numa cópia, nenhum método toca a Filament. |
| Pendências | "Se não há furos, não há mais pendências, certo?" | Sem pendências bloqueantes **desde que os ajustes do C2 sejam aceitos**. C3, C8, C9, C11 e C12 são defaults recomendados, a confirmar na fase. |
| Desenho | Pediu o desenho atual detalhado, sem implementar. | `DESENHO-ATUAL.md` (este pacote). |

## P17 — TransformManager próprio em SoA. FAZER DEPOIS (pedido do Pedro, 2026-11-15)
- **Contexto:** a D50 (transitório nas cópias) é provisória, mas provavelmente vai durar bastante.
- **Solução final pensada pelo Pedro:** um **TransformManager próprio**, com um "pool" grande de transforms numa estrutura **SoA** (structure of arrays), que é a **fonte da verdade** para todos os outros sistemas (render, cena, física).
- **Relações:** a opção (A) (lógica × proxy de render), o A11 (posse na `SceneThread`) e a física (Jolt) como mais um consumidor. O render (Filament) passaria a ser alimentado a partir desse pool, em vez de ser a fonte. Também ajuda no P1 (atualizações perdidas), porque mudanças por campo ficam naturais.

---

## R24 — Ajustes do C2 (2026-11-15)

| Ajuste | Pedro | Status |
|---|---|---|
| 1 (transform vaza) | O `getTransform()` devolve o `TransientTransform` em vez do transform de sempre, com o `TransientTransform` criado na thread que recebe a cópia. Isso basta? | **Em discussão.** O agente respondeu: quase. (a) o retrato só pode ser tirado **na dona** (ler a Filament de fora é corrida), e o `copy()` já roda na dona, dentro do flush; então o transitório nasce no `copy()` e depois vive na thread que recebeu; (b) o `TransientTransform` precisa ser **subclasse** do tipo de transform do template (`FilamentAsset3dTransform`, cujos métodos já são virtuais via `Asset3dTransform`), o que exige um construtor que não exija o `TransformManager&`; (c) com a cópia guardando o transitório no próprio `m_transform`, o `getTransform()` devolve o transitório **sem nenhuma condicional**; (d) o `setParent` também precisa ser sobrescrito. |
| 2 (leitura transitória) | Concorda. | **Decidido.** |
| 3 (mundo do pai) | Sugere calcular o mundo encadeando as matrizes locais dos pais até a raiz, para não ter mais uma propriedade para sincronizar. | **Em discussão.** O agente respondeu: o mundo do pai não é sincronizado, é um retrato tirado **uma vez** no `copy()`, como o local. O encadeamento só funciona se os **pais também forem cópias** na mesma thread (as cópias profundas do "Salvar"). Uma cópia rasa (picking devolve um mesh filho) não tem pais, e a R9 proíbe a cópia apontar para originais. Proposta híbrida: encadear quando houver pais-cópia; usar o retrato quando não houver. |
| 4 (flag de sujo) | Não faz sentido; o problema já foi discutido em outro contexto e ficou para depois (máscara mais inteligente, gerada na compilação), convivendo com ele por enquanto. | **Retirado.** O Pedro está certo: é o **P1** (atualizações perdidas; opções `Tracked<T>`, log de operações, merge de 3 vias, registro de propriedades, X-macros, codegen, Boost.Describe/refl-cpp; reflexão C++26 no futuro), com a decisão de conviver por enquanto ("a última escrita vence", D14). A R18 foi corrigida: a comparação do `applyChanges` (D37) evita trabalho repetido, mas **não** evita perdas. |
| 5 (outros estados ligados à Filament) | Aplicar a mesma mecânica de transitório a todos (visível, câmera...). | **Decidido** (R19 reforçada). |

## R25 — (2026-11-15)
- **2.1: decidido.** O `TransientTransform` nasce no `copy()` (na dona, com o retrato) e depois vive na thread que recebeu; é subclasse de `FilamentAsset3dTransform` (construtor sem `TransformManager&`; `setParent` sobrescrito); a cópia o guarda no próprio `m_transform`, e o `getTransform()` o devolve sem condicional.
- **2.4 e 2.5:** confirmados.
- **2.3:** o Pedro perguntou se o `copy()` não faz cópia profunda. Resposta do agente: a profundidade é **caso a caso** (D15, decisão do Pedro no 3.10: cada classe decide no próprio `copy()`); para o `Asset3dInstance`, só havia a sugestão do C11 (raízes profundas para o "Salvar"). Mesmo profunda, uma cópia leva os **descendentes**, nunca os **ancestrais**; um mesh filho devolvido pelo picking continua sem pais na thread que recebe, então o encadeamento sozinho não basta. Proposta: **cópia profunda para `Asset3dInstance`** + **retrato do mundo do pai só no nó do topo** da subárvore copiada; abaixo dele, o mundo é calculado por encadeamento. **Em discussão.**

## R26 — 2.3 decidido (2026-11-15)
- **Cópia profunda para `Asset3dInstance`** (descendentes, nunca ancestrais) + **retrato do mundo do pai só no topo** da subárvore copiada; abaixo, o mundo é calculado por encadeamento das matrizes locais das cópias. Discussão: copiar ancestrais não é proibido tecnicamente, mas cria (b) árvores incompletas (só o caminho, sem irmãos) ou (c) a cópia da árvore inteira a cada find; além de dono invertido, commit de ancestrais por engano e duplicação. O Pedro concorda que copiar ancestrais não parece boa ideia, "mas talvez exista uma forma eficiente" → P18 e P19.

## P18 — Retrato do mundo do pai é um transform a mais para manter em dia. ANALISAR DEPOIS (pedido do Pedro, 2026-11-15)
- **Aviso:** ter um transform a mais para sincronizar (o `parentWorld` no topo da cópia) **não é bom**. Hoje ele é tirado uma vez no `copy()` e fica velho se o pai original se mover depois.
- **Alternativa a elaborar:** achar uma forma **eficiente** de **recalcular o transform global a partir do local e dos ancestrais**, em vez de guardar um retrato. O Pedro acha que pode existir uma forma eficiente de ter acesso aos ancestrais; ver P19 (reaproveitar cópias já existentes) e P17 (TransformManager SoA como fonte da verdade, que tornaria esse cálculo trivial).

## P19 — Pool de objetos e de cópias por EngineThread; reaproveitar a cópia do pai. DESENVOLVER DEPOIS (pedido do Pedro, 2026-11-15)
- **Pergunta do Pedro:** "Cada EngineThread tem um pool de objetos e de cópias?"
- **Resposta (estado do desenho):**
  - **Originais: sim, um registro.** Cada `EngineThread` tem o registro dos **originais** que são dela: o mapa `id → objeto` (`m_objects`), **sem posse** (as raízes pertencem à Scene, os filhos ao pai), preenchido pelo construtor de `EngineThreadBounded` e esvaziado pelo destrutor. Não é um "pool" no sentido de memória pré-alocada e reciclada; é um índice.
  - **Cópias: não.** As cópias **não são registradas em lugar nenhum**: o construtor de cópia (`CopyTag`) não registra (para não entrar no registro da dona, T5), e quem pediu é o dono delas (a `CopyList` com `unique_ptr`; a posse final das cópias está em aberto, A2). O `m_copies` do flush é temporário (só existe no passo do find). Hoje a thread de destino **não sabe** quais cópias tem.
- **Rascunho da ideia do Pedro:** ao buscar o pai (ancestral) de uma cópia, verificar primeiro se esse objeto **já tem uma cópia na thread de destino** e, se tiver, **reaproveitá-la**.
- **O que a ideia exigiria (notas para quando for desenvolvida):**
  - um **registro de cópias por thread de destino**, indexado pelo handle `(thread dona, id)`; é o padrão **Identity Map** já citado na discussão da v1;
  - definir posse e tempo de vida das cópias registradas (quem libera; referências fracas?);
  - definir o que acontece com um **retrato velho** reaproveitado (atualizar? aceitar?);
  - definir **onde** a verificação acontece: o `copy()` roda na thread **dona**, que não pode ler o registro da thread de destino, então ou o `FindCommand` leva os handles que o destino já tem, ou o destino liga à cópia existente ao **receber** o resultado.

---

## R27 — Revisão das decisões que o agente tomou sem consentimento (2026-11-15)

**Regra do Pedro (permanente):** o agente **nunca** decide por ele sem liberação explícita. Uma pergunta não respondida volta para ele só se for **impeditiva**; caso contrário, fica registrada como **indefinida**. Isso vale também para o agente local que implementa (precisa constar no handoff).

| Item | Resposta do Pedro |
|---|---|
| D62 | **(b)** `EngineThreadBounded` como base de `Asset3dInstance`. |
| D61 | **(a)** o renderer **herda** de `ManagedEngineThread`. |
| D64 | **O app não precisa funcionar entre as fases.** Se quebrar, o Pedro decide depois o que fazer. Sem andaimes de transição. |
| D63 | Pendente: o Pedro vai pensar. |
| D60 | Pendente. Rascunho do Pedro: (1) um `find` que devolve **todos os objetos dentro da view da câmera**: um objeto entra se **qualquer canto** do bounding box estiver dentro do volume de visão (ele chama de "cone", sabendo que é a projeção de um retângulo); (2) cópia desses objetos; (3) na thread onde o system de seleção roda (a princípio a `SceneThread`), teste com raycast para obter o objeto selecionado. Ele acha que essa lógica de "cone" já existe em algum lugar. |
| D59 | **(a)** Salvar = `find` das raízes + cópias profundas + DTO e serialização na thread de UI. |
| D56 | **Não criar `MeshCpuData`.** A cópia copia os mesmos arrays do original (`cpuPositions`, `cpuNormals`, `cpuIndices`, bounds). Pôr um **TODO** acima dessa cópia dizendo que **não é ótimo**, **por quê** (cada cópia duplica a geometria inteira) e que será trocado pelo **Asset3dDataManager**, com o endereço da memória P22 no comentário. |
| D57 | **O flag de deleção compartilhado tem que existir.** A lógica do botão Deletar fica para depois (P20): "prefiro ter o resto pronto e rodando antes". |
| D58 | O Pedro perguntou o que falta para a decisão poder ser tomada. |
| Fase 0 | Correção do O1, trava no `Scene::getAll()` e `destroyAsset` idempotente: **decisões normais**. O Pedro viu o código gerado pelo agente local e concorda. |

## P22 — Asset3dDataManager. FAZER DEPOIS (pedido do Pedro, 2026-11-15)
- **Contexto (D56):** hoje a cópia de um mesh copia os arrays de geometria do original (`cpuPositions`, `cpuNormals`, `cpuIndices`, bounds). Não é ótimo: cada cópia duplica a geometria inteira (picking e Salvar copiam MBs), mas resolve e facilita a solução definitiva.
- **Solução definitiva pensada pelo Pedro:** um **Asset3dDataManager**, um **pool gigante de dados de asset em estrutura SoA**, parecido com o futuro TransformManager (P17), que é a fonte da verdade dos dados de geometria.
- **A pensar:** como ele lida com o **I/O** (leitura e gravação de dados: importação, Salvar, carregar a cena), entre outros aspectos.
- **No código:** o TODO acima da cópia dos arrays aponta para esta memória (arquivo `asset3d-data-manager.md` no diretório de memória do projeto; id P22).

## R28 — (2026-11-16)
- **Regra adicional do Pedro:** não trazer perguntas que não sejam realmente necessárias. Se uma questão não for necessária, agir como se ela não existisse, **sem decidir nada**.
- **D58:** (1) o Pedro perguntou se macro exige mudar o CMake. **Não:** macro é pré-processador comum, num header; e o "só em Debug" usa o `NDEBUG`, que o CMake já define na configuração Release. (2) **Verificar deleção também** (inclusive em cópias; o risco de falso positivo com o flag compartilhado já foi informado). (3) **Só em Debug.**
- **D57:** confirmado: `shared_ptr<atomic<bool>>`.
- **D60:** esquecer o teste dos cantos; **manter a lógica que já funciona** (`ObjectSelectorSystem::intersect`: fase larga por esfera dentro do cone em volta do raio + fase fina por raycast nos triângulos). O custo de copiar a geometria é temporário (P22).
- **D64:** **só compilar** entre as fases (o Pedro avalia se nada absurdo foi escrito e se a sintaxe está correta); funcionamento em runtime só no fim.
- **D63:** entendimento do Pedro: o `update` virtual da `EngineThread` executa a lógica específica de cada thread; a `EngineThread` base **não** tem hooks; os hooks do `SceneScopeSystem` são chamados pela thread específica da Scene. Agente: resolve; falta só uma confirmação (ver chat).
- **D60 (onde roda o picking):** o Pedro perguntou se o system de picking já pertence a uma thread, por ser adicionado à Scene. Agente: sim (ver chat).

## R29 — (2026-11-16)
- **D58.1:** verificação via **macro**.
- **D63: decidido.** A `SceneThread` **não renderiza**. Ela contém a lógica dos acontecimentos **globais** da cena (não atribuídos a nenhum `Asset3dInstance`). A renderização fica na `SceneRendererThread` (também uma `EngineThread`). A `SceneThread` chama **só** `onFrameBegin` e `onFrameEnd` dos systems dela. A `EngineThread` base não tem hooks; cada thread específica chama os seus (o renderer continua com os 6 hooks do `SceneScopeSystem` para os systems que ficam lá: wireframe e render do overlay do gizmo).
- **D60: (b).** O system de seleção vai para a **`SceneThread`**, junto com o gizmo. O picking é partido em dois, reaproveitando a lógica atual (`ObjectSelectorSystem::intersect`):
  - **fase larga** = predicado de um `find` executado no renderer, sobre os originais (esfera envolvente da raiz e dos descendentes dentro do cone em volta do raio do clique, meio-ângulo = FOV/2, mais o alcance). O raio, a origem e o cone são calculados na `SceneThread` (cópia da câmera + tamanho do `ViewportConfig`, D70) e capturados por valor no predicado;
  - **fase fina** = raycast nos triângulos das **cópias** (profundas, com geometria copiada, D56) na `SceneThread`, devolvendo o mais próximo; antes, como hoje, testar as peças do gizmo (cópias) com o mesmo raio.
  A seleção guarda **cópias**; o gizmo recebe a seleção na mesma thread (como o callback de hoje); o wireframe recebe por commit no `HighlightSet` (D46).
- **Impeditivos restantes:** nenhum.

## R30 — Handoff v2 (2026-11-16)
- O Pedro pediu um novo handoff, "tão detalhado quanto antes ou até mais", com todas as decisões das rodadas R27–R29 e as regras dele.
- Gerado o `HANDOFF-FINAL-v2.md`, que **substitui** o `HANDOFF-FINAL.md` (v1). A v1 deve ser descartada: tinha D56–D64 como "defaults que o Pedro deixou seguir" (decisões que o agente tomou sem consentimento), `MeshCpuData`, `EngineSystem`, andaime de transição, nomes de ações e de systems inventados, intervalos inventados (bombada "~2–5 ms", `SDL_WaitEventTimeout`), a R12 como regra (nunca aprovada; o tema 3.9 segue em aberto) e um protocolo que deixava o agente local escolher sozinho por prioridades.
- O que a v2 **não fixa** (liberdade mecânica, sem pergunta): o nome da classe nova da parte de render do gizmo, os nomes das ações e dos eventos de input, o nome do sinal de saída da `ViewThread` para a main e o atraso do reagendamento da bombada da UI. Este último é uma constante marcada `[AJUSTE NAO DECIDIDO PELO PEDRO]`, listada no relatório da fase.
- Consequências registradas na v2 (derivadas de decisões, não decisões novas):
  - as tarefas de setup da `ViewThread` criam os binds (D47 + D49);
  - a `ViewThread` não espera o renderer no setup (evita o deadlock da subida) e obtém a cópia do `ViewportConfig` depois do start, sem esperar;
  - o picking espera o `future` no `onFrameBegin` do selector, fora do flush, para não depender do 3.9;
  - a linha `getSystemOfType` do callback do Deletar sai porque os systems saem da Scene (D39); o TODO fica.
