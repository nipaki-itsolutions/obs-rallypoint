# Rallypoint – Volleyball Scoreboard for OBS — Handoff Pack

Free OBS Studio plugin for **live volleyball broadcasts**: an operator dock to keep score, on-air scoreboard overlays (end-line and side-view camera layouts), event and team logos, themes, a match queue, live rescaling and a match log.

Product name: **Rallypoint – Volleyball Scoreboard for OBS** (short name **Rallypoint**, plugin module id `obs-rallypoint`). Sister project of *Nameplate – Lower Thirds for OBS*; share build, installer and theme conventions with it where possible.

## Support Rallypoint

[![Support Rallypoint on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/nipaki)

Rallypoint is free and stays free. If it helps your streams, you can buy the developer a coffee on **[Ko-fi ❤](https://ko-fi.com/nipaki)** (also in OBS: the **ⓘ** button at the top of the Rallypoint dock → **☕ Support on Ko-fi ❤**). Thank you!

## What's in this pack

| Path | What it is |
|---|---|
| `CLAUDE.md` | Instructions for Claude Code: stack, conventions, build order, rules of the road |
| `docs/SPEC.md` | Product spec: features, volleyball rules, architecture, milestones, acceptance criteria |
| `docs/UI-HANDOFF.md` | Screen-by-screen UI handoff: layout, tokens, states, interactions, edge cases, accessibility |
| `docs/API.md` | Overlay ↔ plugin protocol (local HTTP + WebSocket), obs-websocket vendor requests, hotkeys |
| `design/tokens.json` | Design tokens: dock (OBS-native) tokens and the 6 overlay themes |
| `design/previews/*.png` | Screenshots of the reference overlay at 1920×1080 (side view, end line) |
| `design/mockups/*.dc.html` | Source of every mockup screen (reference only — template markup, not runnable as-is) |
| `schema/event.schema.json` | JSON Schema of the event file (matches, teams, logos, settings, log) |
| `examples/sample-event.json` | A valid example event file |
| `tests/rules-cases.json` | Test vectors for the scoring engine (set/match wins, deciding set, side switches, undo) |
| `data/themes/broadcast-dark/` | Working reference overlay (HTML/CSS/JS) for the default theme; runs standalone with demo data |

## Live mockup

Interactive design canvas (dock, queue, themes and OBS window are clickable in Play):
https://claude.ai/artifact/ErTE3PgeTxEa1Hx26xkrhj

| Artboard | Mockup file |
|---|---|
| Program output — end-line scorebug | `Main.dc.html` |
| Program output — side-view bar | `SideView.dc.html` |
| OBS dock (Score / Queue / Graphics / Log tabs) | `Dock.dc.html` |
| Dock inside OBS window, wide layout, live resize | `ObsWindow.dc.html` |
| Match queue dialog | `Queue.dc.html` |
| Match setup dialog | `Settings.dc.html` |
| Overlay variants (compact bar, full scoreboard, point banner, timeout/challenge tags) | `Overlays.dc.html` |
| Themes gallery | `Themes.dc.html` |

### Reading the mockup files
They use a small template format: `{{name}}` is a value from the `renderVals()` method at the bottom of each file, `<sc-if>` is a conditional, `<sc-for>` a loop. Inline `style="…"` values are the exact measurements. The script block holds the sample data and, for the dock and queue, the working interaction logic (scoring rules, undo, log) — use it as behavioural reference, not production code.

## Quick start for Claude Code

1. Read `CLAUDE.md`, then `docs/SPEC.md`.
2. Start with milestone **M1** in the spec (engine + tests), using `tests/rules-cases.json`.
3. Open `data/themes/broadcast-dark/index.html` in a browser to see the reference overlay running on demo data.

## Building

Requirements (Windows): Visual Studio 2022 with the **Windows 11 SDK (10.0.22621)** and CMake 3.28+.
Inno Setup 6 is optional (installer).

```powershell
# Core engine + tests only (no OBS/Qt needed)
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release

# The OBS plugin: downloads the pinned OBS 30.0.2 sources, obs-deps and Qt 6 into .deps/ on first configure
cmake -S . -B build_x64 -G "Visual Studio 17 2022" -A x64 -DRALLYPOINT_BUILD_PLUGIN=ON
cmake --build build_x64 --config RelWithDebInfo

# Release artifacts (portable zip, symbols, unsigned installer if Inno Setup is installed) → release/
./scripts/package.ps1
```

The plugin is built against OBS 30.0.2 headers so it loads in OBS 30.0 and every newer version.

## Status

| Milestone | State |
|---|---|
| M1 Scoring engine | Done — `src/core`, every case in `tests/rules-cases.json` passes |
| M2 Model, autosave, crash recovery | Done — `src/model`, `src/persist` |
| M3 Dock, dialogs, hotkeys | Done — `src/ui`, `src/obs` |
| M4 Overlay server + 6 themes | Done — `src/server`, `data/themes`. The scoreboard is added with the dock button **Add scoreboard to current scene** (a preconfigured Browser Source) instead of a custom source type, which OBS 33 did not render |
| M5 Remote control | Done — obs-websocket vendor, phone page (`data/phone`), QR code for the phone URL, scene-aware hiding |
| M6 Release | Log export (CSV, video chapters), installer + portable zip, user guide (`docs/USER-GUIDE.md`), theme guide (`docs/THEMES.md`). fil-PH locale later |

Licence: GPL-2.0-or-later (`LICENSE`); third-party components in `THIRD-PARTY-NOTICES.md`.
