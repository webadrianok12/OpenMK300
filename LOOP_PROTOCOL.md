# LOOP_PROTOCOL.md — Execução Autônoma por Demanda

Para cada demanda pendente em `DEMANDS.md`, execute o ciclo abaixo de forma determinística:

## Ciclo da Demanda
1. **Ler contexto:** leia `AGENTS.md`, `PROGRESS.md`, a primeira demanda `[ ]` elegível em `DEMANDS.md`, sua spec em `specs/` e a skill aplicável em `skills/`.
2. **Registrar plano:** anote em `PROGRESS.md` o ID da demanda, a hipótese técnica e os arquivos que pretende criar/alterar.
3. **Implementar:** escreva código mínimo, limpo e idiomaticamente `#![no_std]` (quando em `core-dsp`).
4. **Verificar (Gate determinístico):** rode `./scripts/verify.sh <ID_DEMANDA>` (ex.: `./scripts/verify.sh DSP-05`).
5. **Avaliar resultado:**
   - **PASS (`exit 0`):** atualize `DEMANDS.md` para `[x]`, registre as métricas literais obtidas em `PROGRESS.md` e faça commit atômico (`feat(dsp): <ID> <resumo>`).
   - **FAIL (`exit != 0`):** leia o erro/JSON de métricas, diagnostique a causa raiz, corrija e volte ao passo 3.

## Disjuntores (Circuit Breakers)
- **Máximo de 6 iterações** por demanda. Se não passar na 6ª tentativa, marque `[!]` (`BLOCKED`) em `DEMANDS.md`, documente todas as hipóteses testadas em `PROGRESS.md` e **pare**.
- **Detecção de estagnação:** se o mesmo erro ou a mesma métrica falhar **2 vezes seguidas** sem melhora mensurável, pare e apresente 2 alternativas técnicas objetivas ao humano.
- **Portão Humano (`[HITL]`):** ao concluir uma demanda marcada com `[HITL]`, **pare imediatamente o loop** após o commit e aguarde validação humana (escuta em fone/caixa ou inspeção física da PCB) antes de iniciar a próxima demanda.
