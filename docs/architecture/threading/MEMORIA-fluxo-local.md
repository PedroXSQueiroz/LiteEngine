# Memória — ajustes de fluxo locais da refatoração das threads

> **Por que existe:** o handoff (v1 e v2) foi escrito na nuvem, num contexto sem as diretrizes locais do Pedro (CLAUDE.md global e memórias do projeto). Onde as ordens do handoff colidem com essas diretrizes, valem os ajustes abaixo, decididos pelo Pedro na sessão local de 2026-11-15. **Eles devem ser levados para a nova sessão.**

---

## 1. Ordem do fluxo de cada fase (correção do Pedro)

Nas palavras do Pedro: *"Primeiro você vai editar, depois você vai buildar, depois eu vou avaliar e só então haverá o commit."*

- **Fluxo:** editar → compilar → **o Pedro avalia** → só então o commit.
- **Nunca commitar antes da avaliação do Pedro.**
- **Colide com:** v2 §0.5 (compilar → commit → relatório → o Pedro revisa) e v1 §0.1.4 (compilar → commit → validação). O commit sai dessa sequência e passa para depois da avaliação.
- **Histórico:** na sessão local, a Fase 0 foi commitada logo depois do build, antes da avaliação. O Pedro desfez o commit e corrigiu o fluxo.

## 2. Build feito pelo agente (exceção à diretriz global)

- **Diretriz global:** o agente não compila; quem compila é o Pedro.
- **Handoff:** o agente compila ao fim de cada fase.
- **Ajuste:** exceção **só para esta refatoração**: o agente compila (`cmake --build build --config Debug --target app`; o `build/` usa o gerador Visual Studio 17 2022 e o cmake de `D:\Make\bin\cmake.exe`).
- **Se o agente não conseguir compilar:** avisa, o Pedro compila, e o commit continua só depois da avaliação dele.
- **Fora desta refatoração**, a regra global volta a valer.

## 3. Commits

- **Diretriz do ambiente:** o agente só commita quando o Pedro pede.
- **Ajuste:** nesta refatoração o Pedro autorizou o agente a commitar, um commit por fase, com a mensagem do handoff (`refactor(threads): fase N — <resumo>`), **sempre depois da avaliação dele** (item 1).

## 4. Branch de trabalho

- **Handoff:** a v1 mandava criar `refactor/engine-threads` a partir de `abstract_scene`; a v2 diz "a branch criada na Fase 0".
- **Ajuste:** trabalhar direto na branch `concurrence`, sem criar outra (decisão do Pedro). O `abstract_scene` está antes dos commits de serialização que o handoff pressupõe. Na Fase 0, nenhuma branch foi criada.

## 5. Lacunas e imprevistos

- **v1 §0.3:** o agente decidia sozinho por uma lista de prioridades, registrava no `DESVIOS.md` e seguia.
- **Diretriz global:** perguntar toda lacuna antes de implementar.
- **Ajuste (decidido com a v1 em vista):** "perguntar e registrar": toda lacuna ou divergência vira pergunta **antes** de implementar, e a resposta vai para o `docs/architecture/threading/DESVIOS.md`. Decisões de desenho do handoff não são reabertas.
- **Ressalva:** a v2 removeu o §0.3 da v1 e trouxe regras próprias (§0.1 e §0.4: não perguntar o que não for impeditivo; INDEFINIDO sem implementar; IMPEDIMENTO com as opções, sem escolher). A sessão local **não confirmou** com o Pedro como o "perguntar e registrar" convive com o §0.1/§0.4 da v2.

---

**Como aplicar:** ler este arquivo junto com o handoff em uso. Onde o handoff colidir com os itens 1 a 4, valem estes itens; o item 5 tem a ressalva acima.
