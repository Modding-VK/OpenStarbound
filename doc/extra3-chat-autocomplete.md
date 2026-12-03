# Extra 3 — Chat command Tab autocomplete

## Purpose

Tab-complete `/` commands in **native** chat, filtered by local admin privilege
(`help.config` tiers + client builtins / macros).

## Controls

| Input | Behavior |
| --- | --- |
| `Tab` (no modifiers) while chat focused and text starts with `/` | Complete command token (pre-space) |
| 1 match | Expand to `/cmd ` · preview hidden |
| N matches | Longest common prefix, then cycle Tab · **short preview list** (≤8 rows, highlight = pick) |
| Space / Esc / blur / leave `/` token | Preview hidden |
| Args after first space | No-op (Extra3 ignores args) · preview hidden |

## Extras master switch (Extra 7)

| Key | Default | UI |
| --- | --- | --- |
| `opensbChatCommandAutocomplete` | `true` | Options → **Extras** checkbox |

Runtime OFF = zero autocomplete **and** zero preview: gated in `Chat::tryAutocompleteCommand` (Extra7 #178).
RootLoader default + Extras Reset allowlist also live in #178. Privilege filter unchanged when ON.

## Match preview (E3-R1)

Native chat only: when Tab yields **N>1** matches, a label above the input lists up to
`ChatCommandAutocomplete::MaxPreviewRows` (8) candidates with the current cycle pick highlighted.
Single-match completion hides the list. No new Extras checkbox (master switch covers preview).

## Implementation

- `source/frontend/StarChatCommandAutocomplete.{hpp,cpp}` — allowlist / complete / `previewSlice` + config helper
- `source/frontend/StarChat.{hpp,cpp}` — Tab intercept (+ Extra7 config gate) + `acCommandPreview` label
- `source/frontend/StarClientCommandProcessor.{hpp,cpp}` — allowlist API (+ match outs)
- `source/frontend/StarMainInterface.cpp` — wire completer
- `source/test/chat_command_autocomplete_test.cpp` — NoAssets (incl. Extras key + preview slice)

## Out of scope

- Scripted chat (StarCustomChat etc.)
- Arg / subcommand completion
- ExtrasMenu checkbox UI (Extra7)
- Bare `/`+Tab guard (E3-R4) · Shift+Tab (E3-R2) · casing (E3-R3)
