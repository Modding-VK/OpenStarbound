# Extra 3 — Chat command Tab autocomplete

## Purpose

Tab-complete `/` commands in **native** chat, filtered by local admin privilege
(`help.config` tiers + client builtins / macros).

## Controls

| Input | Behavior |
| --- | --- |
| `Tab` (no modifiers) while chat focused and text starts with `/` | Complete command token (pre-space) |
| `Shift+Tab` | Reverse cycle among matches (E3-R2) |
| 1 match | Expand to `/cmd ` · preview hidden · typed casing preserved (E3-R3) |
| N matches | Longest common prefix, then cycle Tab · **short preview list** (≤8 rows, highlight = pick) |
| Edit command token mid-cycle | Cycle index resets (E3-R9) |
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

## Privilege extras (E3-R5 / E3-R6)

| Source | Non-admin Tab AC | Admin Tab AC |
| --- | --- | --- |
| `help.config` tiers | basic + openSb | + admin + debug + openSbDebug |
| `publicBuiltins` | identity + Extra public (`whoami`/`played`/`deaths`/`sectors`/`gamepad`/`gamepadsmart`/`ui`) | same seed |
| Client builtins (power-user) | **omitted** (E3-R6) | all `m_builtinCommands` |
| Interface macros | **omitted** (E3-R5 Sketch A) | all `m_macroCommands` keys |

`debug` lives in `openSbDebugCommands` only — not forced onto non-admin via extras.

## Bare `/` (E3-R4)

`/` alone + Tab → **no-op** (no cycle, no preview). Require ≥1 character after `/`.

## Deliberate residual CLOSE (ORDER E3-R*)

| ID | Verdict |
| --- | --- |
| **E3-R7** | Server cmds outside `help.config` stay out of native AC (help = source of truth) |
| **E3-R8** | Arg/subcommand completion remains v0 no-op (space ends token) |
| **E3-R10** | Scripted chat (`m_scripted`) stays OUT — gate in `Chat::tryAutocompleteCommand` |

ExtrasMenu checkbox UI remains Extra7. DenseUint32 **OFF**.
