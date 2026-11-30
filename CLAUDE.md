# CLAUDE.md — Rallypoint (Volleyball Scoreboard for OBS)

You are building a free, open OBS Studio plugin used **on live broadcasts**. Reliability beats features: the plugin must never crash, freeze or slow OBS, and the score must never be lost.

## Read first
1. `docs/SPEC.md` — what to build and in what order (milestones M1–M6).
2. `docs/UI-HANDOFF.md` — exact UI specs for each screen.
3. `docs/API.md` — overlay protocol, vendor requests, hotkeys.
4. `design/tokens.json` — use these tokens; don't invent colours or sizes.
5. `design/mockups/*.dc.html` — visual + behavioural reference (see README for the template syntax).

## Stack
- C++17, CMake, **Qt 6** (Widgets) — start from the official `obs-plugintemplate`.
- Target **OBS Studio 30.0+** on Windows 10/11 x64 first; keep code portable to macOS/Linux.
- Overlays: HTML/CSS/JS themes rendered by OBS's Browser Source (obs-browser). No frameworks in themes — plain JS, one folder per theme.
- Local server for overlays and phone scoring: an embedded HTTP + WebSocket server (recommendation and alternatives in `docs/API.md` §1). Bind to `127.0.0.1` by default.
- Tests: the scoring engine is pure C++ with **no Qt or OBS dependency**, unit-tested with doctest (header-only) via CTest.

## Code layout (target)
```
src/
  core/        MatchEngine, Rules presets, Action log, undo stack  (pure C++, no Qt/OBS)
  model/       Event, Match, Team, Logo, Settings + JSON (de)serialization
  persist/     Autosave, crash recovery, event file I/O, logo copying
  server/      HTTP + WebSocket server, static theme serving, phone page
  obs/         Plugin entry, dock registration, hotkeys, obs-websocket vendor, scene hooks
  ui/          Qt widgets: ScoreDock (tabs), MatchQueueDialog, MatchSetupDialog
data/
  themes/<id>/ index.html, theme.json, style.css, overlay.js
  phone/       Phone scoring page
  locale/      en-US.ini (OBS locale format); add fil-PH later
tests/         doctest cases, including every case in tests/rules-cases.json
```

## Rules of the road
- **Engine first, UI second.** All score changes go through `MatchEngine::apply(Action)`. UI, hotkeys, websocket and phone page only send Actions.
- **Every Action is logged and undoable.** Undo restores the previous snapshot and marks the log entry `undone: true` — never delete log entries.
- **Autosave after every Action** (atomic write: temp file + rename) to the event file. On startup, if an unfinished match exists, offer "Resume match".
- **Never block the OBS UI thread.** File I/O and the server run on worker threads; marshal to Qt via queued signals.
- **No network beyond localhost unless the user turns on phone scoring** (then LAN only, with a PIN).
- **Overlay re-renders at the requested scale** (CSS variable), never relies on stretching the source.
- Strings go through OBS locale (`obs_module_text`). No hard-coded UI text.
- Copy every chosen logo into the event's `assets/` folder; store relative paths only.
- Keep the plugin free: no telemetry, no licence checks, no paid code-signing assumptions (installer must work unsigned).

## Definition of done (each milestone)
- Builds with CMake on Windows (MSVC) without warnings at `/W4` for our code.
- All tests pass, including `tests/rules-cases.json`.
- A 5-set match can be scored start to finish from the dock, hotkeys and the WebSocket API, with undo at any point.
- Killing OBS mid-match and restarting restores the exact score, serve, timeouts and log.

## Ask the user before
- Changing the event-file format after M2.
- Adding any third-party dependency not listed in `docs/API.md`.
- Anything that opens a port to the LAN or the internet by default.
