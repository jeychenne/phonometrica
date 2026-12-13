# Local patches to vendored third-party code

This file documents modifications made to vendored dependencies in
`phon/third_party/`. When upgrading any of these dependencies, check whether
the patches are still needed; if so, reapply them.

## whisper.cpp / ggml

### `ggml/src/ggml-cpu/ggml-cpu.cpp` — MSVC `RegQueryValueExA` vs UNICODE

> **Status: no longer applied (since the v1.9.6 upgrade).** Upstream now passes plain
> narrow literals (`"ProcessorNameString"`) to `RegQueryValueExA`, which compiles with
> or without `UNICODE`. Kept here for reference in case it regresses.

**Symptom (MSVC, `-DUNICODE -D_UNICODE`):**

```
ggml-cpu.cpp(286): error C2664: 'LSTATUS RegQueryValueExA(...)':
  impossible de convertir l'argument 2 de 'const wchar_t [20]' en 'LPCSTR'
ggml-cpu.cpp(293): error C2664: same
```

**Cause:** ggml calls `RegQueryValueExA` (ANSI variant) but passes `TEXT(...)`
string literals. With `UNICODE` defined — as required by our Qt build —
`TEXT("...")` expands to `L"..."`, so a wide string is passed to a narrow-string
function. Build is fine without `UNICODE`; breaks with it.

**Fix:** On lines 286 and 293, change `RegQueryValueExA` → `RegQueryValueEx`.
Dropping the `A` lets the macro resolve to `RegQueryValueExW` (matching the
wide `TEXT(...)` argument) under `UNICODE`, and to `RegQueryValueExA` otherwise.

One-liner to reapply from repo root:

```bash
sed -i 's/RegQueryValueExA/RegQueryValueEx/g' \
  phon/third_party/whisper/ggml/src/ggml-cpu/ggml-cpu.cpp
```

**Upstream:** <https://github.com/ggml-org/llama.cpp/issues/11802>. Check whether
the upstream whisper.cpp commit being vendored includes the fix before
reapplying.

---

## Template for new entries

```
### `<path>` — <one-line summary>

**Symptom:** <compiler/linker/runtime error>
**Cause:** <why it happens>
**Fix:** <what changed, with a reapply command if possible>
**Upstream:** <link to issue/PR, or "none filed">
```

## cmark-gfm

### `extensions/tasklist.c` — task items in block quotes, and `[x]` later on the line

`open_tasklist_item` is rewritten (the rest of the file is unchanged). Upstream had two bugs:

1. **A task item is checked if `[x]` appears anywhere on its line.** `- [ ] compare with [x]` was read as checked: the
   state was set with `strstr(input, "[x]") || strstr(input, "[X]")`, which searches the whole rest of the line. In a
   research note, an unticked item that mentions `[x]` (a transcription, or code) came back ticked after a reload.
2. **No task items in block quotes.** The box was found by matching the whole line from its start against
   `spacechar* marker spacechar+ "[ ]"`, so `> - [ ] x` (or `1. - [ ] x`) was an ordinary item whose text starts with
   `[ ]`.

**Fix:** match the box at the parser's current position (right after the list marker), only when the item has no
content yet and the box is not indented code; read the state from the matched box. `[X]` is accepted, as the comment
upstream intended (its regular expression only accepted `[x]`). Present in 0.29.0.gfm.14 (the vendored version);
check whether upstream has fixed it before dropping the patch on an upgrade. Covered by `tools/test_markdown.cpp`
("a task item mentioning [x] stays unchecked", "task items in a block quote", and the random documents).
