# Extra 3 — Chat command Tab autocomplete

## Purpose

Tab-complete `/` commands in **native** chat, filtered by local admin privilege
(`help.config` tiers + client builtins / macros).

## Controls

| Input | Behavior |
| --- | --- |
| `Tab` (no modifiers) while chat focused and text starts with `/` | Complete command token (pre-space) |
| 1 match | Expand to `/cmd ` |
| N matches | Longest common prefix, then cycle Tab |
| Args after first space | No-op (Extra3 ignores args) |

## Extras master switch (Extra 7)

| Key | Default | UI |
| --- | --- | --- |
| `opensbChatCommandAutocomplete` | `true` | Options → **Extras** checkbox |

Runtime OFF = zero autocomplete: gated in `Chat::tryAutocompleteCommand` (Extra7 #178).
RootLoader default + Extras Reset allowlist also live in #178. Privilege filter unchanged when ON.

## Implementation

- `source/frontend/StarChatCommandAutocomplete.{hpp,cpp}` — allowlist / complete + config helper
- `source/frontend/StarChat.{hpp,cpp}` — Tab intercept (+ Extra7 config gate)
- `source/frontend/StarClientCommandProcessor.{hpp,cpp}` — allowlist API
- `source/frontend/StarMainInterface.cpp` — wire completer
- `source/test/chat_command_autocomplete_test.cpp` — NoAssets (incl. Extras key contract)

## Out of scope

- Scripted chat (StarCustomChat etc.)
- Arg / subcommand completion
- ExtrasMenu checkbox UI (Extra7)
