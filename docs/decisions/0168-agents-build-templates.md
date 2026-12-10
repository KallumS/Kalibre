# 0168. AI agents rebuild a template

## Context

The orchestral DAW's MCP reconstructs existing templates with an assistant. Kalibre's
agents (0099) made tracks one at a time.

## Decision

- **build_template**: a list of tracks (name, kind, folder, instrument,
  delay, range as notes, colour, sends to returns by name) made in one undo
  step; folders made once by name; instruments found first (an unknown one
  changes nothing); each instrument gets its library's settings (0164).
- **tidy_by_name** (0163), **apply_library_settings** (0164) and
  **save_template** (0041).
- An agent can read a template from a screenshot, a track list or the
  musician's words and build it.

## Consequences

Tested (`TestAgents.cpp`). docs/AGENTS.md lists them.
