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
