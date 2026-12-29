# CLAUDE.md

Behavioral guidelines to reduce common LLM coding mistakes. Merge with project-specific instructions as needed.

**Tradeoff:** These guidelines bias toward caution over speed. For trivial tasks, use judgment.

## 1. Think Before Coding

**Don't assume. Don't hide confusion. Surface tradeoffs.**

Before implementing:
- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them - don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

## 2. Simplicity First

**Minimum code that solves the problem. Nothing speculative.**

- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask yourself: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

## 3. Surgical Changes

**Touch only what you must. Clean up only your own mess.**

When editing existing code:
- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it - don't delete it.

When your changes create orphans:
- Remove imports/variables/functions that YOUR changes made unused.
- Don't remove pre-existing dead code unless asked.

The test: Every changed line should trace directly to the user's request.

## 4. Goal-Driven Execution

**Define success criteria. Loop until verified.**

Transform tasks into verifiable goals:
- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan:
```
1. [Step] → verify: [check]
2. [Step] → verify: [check]
3. [Step] → verify: [check]
```

Strong success criteria let you loop independently. Weak criteria ("make it work") require constant clarification.

---

**These guidelines are working if:** fewer unnecessary changes in diffs, fewer rewrites due to overcomplication, and clarifying questions come before implementation rather than after mistakes.

---

# XorBench

XorBench is a node-based desktop toolkit for **designing and analysing ciphers**. `docs/SPEC` is the spec and the record of every step, and it belongs to the user: re-read it before editing and never drop their lines. `README.md` describes what the app does.

## Working with the user
- The user writes Vietnamese; answer in Vietnamese with diacritics. Code comments are Vietnamese, UI text is English.
- Propose steps and wait for approval. Then write them in `docs/SPEC`, do them one at a time, and make one commit per step.
- Work on the **analysis and cryptanalysis branch** now (since 28/12/2026; design steps 137 and 143 wait). A proposal must serve that goal and say what the tool does, what goes in, what comes out and when to use it.
- The user checks the interface. Do not open the app; build, run the tests and the headless simulations, then list what to look at.
- Still in development: no backward compatibility for old projects, saved groups or settings.
- A research app, not for real data: do not propose key protection such as file permissions, warnings or encrypted projects.
- Known and left alone for now: Esc does not close menus.

## Analysis tools
Every analysis tool, new or changed, must meet the user's five principles (29/12/2026). A proposal says how it meets each one.
1. **Established method:** name the paper or method it follows; the tutorial site (`tutorial/`, built with MkDocs) explains the mechanism the same way and lists the source.
2. **General:** read the structure only from the nodes the user connects. No code path for one cipher (AES, PRESENT, Heys SPN); named ciphers are test cases only. When a structure cannot be read, say which node and why.
3. **Accurate:** unit tests match published numbers on at least two different ciphers. The tool says clearly when a result is only noise or chance, and when the input does not meet the method's assumptions.
4. **Performance:** a target running time for the usual problem size, written in the step, and a benchmark that keeps it.
5. **Useful:** it answers a real question when judging a cipher, such as "how many rounds resist differential attacks", and the step says which question.

## Code
- Layers: `src/editor` -> `src/core` <- `src/nodes`. `src/core` has no ImGui, OpenSSL or JSON; `src/project` has no ImGui. Do not modify the submodules in `3rd/`.
- Data that changes often (tables, colours, lists) goes in a `.cpp`, not in a widely included header, so little is rebuilt.
- A new node type also needs a colour, at the same position in `accents` (`src/editor/theme.cpp`) as in `src/nodes/registry.cpp`.

## Checking
- While working: `bash local/check.sh quick interact99` runs the debug build, the unit tests and only the named simulations.
- Once before a commit: `bash local/verify.sh "title" "body"` runs everything (debug, release, all simulations) and commits only if it passes. It does not push.
- New simulation: `python3 -I local/sims/new.py interactNN`. See `local/README.md` for the other tools.
- Never commit anything from `build/` or `site/`.
- Tutorial: `mkdocs build` must pass (strict) after editing `tutorial/` or `mkdocs.yml`.
