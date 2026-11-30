# Product Spec — Rallypoint – Volleyball Scoreboard for OBS

## 1. Purpose and users
A free OBS Studio plugin for **live volleyball broadcasts** (school, barangay/municipal leagues, tournaments, club streams).

| User | Situation | Needs |
|---|---|---|
| Solo operator | Runs OBS and keeps score at the same time | Fast scoring (big +1, hotkeys), instant undo, nothing that needs looking away for long |
| Operator + courtside scorer | Scorer sits at the court, operator runs OBS | Phone scoring over local Wi-Fi |
| Organiser | Prepares the day's matches beforehand | Match queue with teams, logos and colours ready |

Key constraint: it's **live**. A crash, frozen dock or wrong score is visible to every viewer.

## 2. Feature list (by milestone)

### M1 — Scoring engine (no UI)
- Rules presets: **Indoor 6v6**, **Beach 2v2**, **Custom** (see §3).
- Actions: point(team), removePoint(team), setServe(team), timeout(team), endSet(), resetMatch(), swapSides(), loadMatch(id), undo().
- Automatic set/match win detection; set point / match point detection.
- Court-change handling: after each set (indoor), at 8 in the deciding set, beach every 7 / every 5 in set 3; optional automatic flip of the overlay sides.
- First-serve rules per set, and a toss prompt before the deciding set.
- Beach technical time-out at combined 21 in sets 1–2.
- Snapshot-based undo (≥ 100 steps). Undo never removes log entries; it marks them `undone`.
- Action log with stream time (from OBS streaming/recording time when available, else wall clock).
- 100% unit-tested against `tests/rules-cases.json`.

### M2 — Model, persistence, crash recovery
- Event file (`event.json`, schema in `schema/event.schema.json`) holding: event info, event logos (4), rules, theme, layout, match queue, per-match teams (name, subtitle, short name, 2 colours, 2 logos), score state and log.
- Autosave after every Action (atomic write). "Resume match?" prompt after a crash or restart.
- Logos copied into `<event folder>/assets/`; paths stored relative.

### M3 — Dock and dialogs (Qt)
- **Score dock** registered with `obs_frontend_add_dock_by_id`, 4 tabs: Score, Queue, Graphics, Log (`docs/UI-HANDOFF.md` §2).
- Responsive: **tall layout** (default, ≥ 360 px tall) and **wide layout** when the dock is shorter than 360 px (bottom-docked).
- **Match setup dialog** (event, rules, teams, event branding, theme, animation, size).
- **Match queue dialog** (list + editor, add/duplicate/delete/reorder; Cancel / Apply / OK).
- Hotkeys via `obs_hotkey_register_frontend` (list in `docs/API.md` §4).
- Lock toggle to prevent accidental clicks; confirmation on Reset match.

### M4 — Overlays and themes
- Local server serves theme folders and pushes state over WebSocket (`docs/API.md`).
- Overlay graphics: scoreboard (end-line stacked scorebug **and** side-view horizontal bar), set scores, full scoreboard (between sets / final), auto set/match point banner, timeout tag with countdown, video challenge tag + result, event logos, full-screen logo card, "Up next" card.
- 6 themes: Broadcast Dark (default), Broadcast Light, Team Colours, Minimal Bar, Arena Gold, Classic LED (tokens in `design/tokens.json`). Theme switch is instant, mid-match.
- **Camera view** setting: End line (stacked scorebug, top-left) / Side view (horizontal bar, bottom centre). Side view maps left/right to the court and flips on Swap sides.
- **Event logos**: up to 4, each assigned Left or Right; layouts: left + right corners (default), beside scoreboard, row in one corner, rotate in one slot, row under scoreboard.
- **Team logos**: 2 per team. **Team colours**: main + second.
- **Rescale**: 50–150% (step 5) from dock slider, S/M/L/XL presets (80/100/120/140), −/+ (10%), setup dialog and hotkeys. Re-render at scale; anchor = bottom centre (side view) / top left (end line).
- Safe area: all graphics stay inside a 5% inset by default.
- Animations ≤ 300 ms; corrections (−1, undo) update without the flip animation.

### M5 — Remote control
- obs-websocket vendor requests (Stream Deck / Bitfocus Companion / macro pads).
- Optional phone scoring page over LAN with PIN and QR code; off by default.
- Scene-aware visibility: hide scoreboard automatically on chosen scenes (e.g. "Intermission", "Replay").

### M6 — Polish and release
- Log export: CSV, and "Copy video chapters" (YouTube timestamp list).
- Installer (unsigned is acceptable) and portable zip; share installer approach with Nameplate.
- Locale files: en-US; fil-PH later.
- Docs: user guide, theme authoring guide.

## 3. Volleyball rules presets
Checked on 2026-11-28 against the **FIVB Official Volleyball Rules 2025-2028** (rules 6, 7.1, 12.1, 15, 18) and FIVB's beach volleyball basic rules (2025-2028 edition). All values are editable in Custom, because local leagues often change them.

| Setting | Indoor 6v6 (FIVB) | Beach 2v2 (FIVB) |
|---|---|---|
| Match | Best of 5 (first to 3 sets) | Best of 3 (first to 2 sets) |
| Points per set | 25, win by 2, no cap | 21, win by 2, no cap |
| Deciding set | 5th set to 15, win by 2 | 3rd set to 15, win by 2 |
| Scoring | Rally point: every rally scores; the team that wins the rally serves next | Same |
| Time-outs | 2 per team per set, 30 s each | 1 per team per set, 30 s |
| Technical time-out | None in the rules (competitions may add one: Custom option) | Automatic 30 s TTO in sets 1 and 2 when combined points reach 21; none in set 3 |
| Change of courts | After every set except before the deciding set; in the deciding set when the leading team reaches 8 points | Every 7 combined points in sets 1–2, every 5 in set 3 |
| First serve | Toss decides set 1 and the deciding set; in other sets the team that did **not** serve first in the previous set serves first | Same pattern: toss for set 1 and set 3 |

Custom adds: best of 1/3/5, points per set, deciding set points, win-by-2 toggle, **point cap** (optional, not an FIVB rule; first to the cap wins), time-outs per set, time-out length, optional technical time-out (at a point total), side-switch interval.

Engine rules:
- A set ends when a team reaches the target and leads by ≥ 2 (or reaches the cap, if set).
- The team that wins a rally gets the serve.
- **First serve of a new set:** sets 2..n-1 → the team that did not serve first in the previous set. **Deciding set → `tossNeeded = true`**: the dock asks the operator who serves (and which side) before the first point; points are rejected until the serve is set.
- **Court changes:** at the end of every set except the one before the deciding set, and at the deciding-set / beach intervals, raise `switchDue`. With the setting **Follow court changes automatically** (default on) the engine also flips `leftTeam`, so the side-view overlay keeps matching the real court; the operator can swap back. Before the deciding set the toss decides the sides, so the dock asks.
- Time-outs reset each set; a time-out beyond the limit is rejected (UI shows why). Time-out tag counts down 30 s (configurable).
- Beach technical time-out: when combined points reach 21 in sets 1–2, emit `technicalTimeout` (overlay shows the tag with a 30 s countdown). It does not use a team time-out.
- removePoint below 0 is rejected. After a match is won, points are rejected until undo or reset.
- endSet() (manual) is allowed only when points differ; it records the current score as the set result.
- Set point = the leading team needs one more point to win the set; match point = winning that set would also win the match.
- Server name/number (added 2026-11-30, optional): with a team roster, each team has a current server (first player by default). There is no automatic rotation — points never change it; the operator picks the server in the dock (or `setServer`). Not tracked in v1: substitution limits (max 6 per set indoor), full court rotations/positions, sanctions.

## 4. Architecture

```
 ┌──────────── OBS process ─────────────────────────────────────────────┐
 │  Qt UI thread                    Worker threads                      │
 │  ┌────────────┐  Actions   ┌──────────────┐  state  ┌────────────┐   │
 │  │ ScoreDock  │──────────▶ │ MatchEngine  │───────▶ │ Server     │──▶ Browser Source (theme HTML)
 │  │ Dialogs    │◀────────── │ (core, pure) │         │ HTTP + WS  │──▶ Phone page (LAN, optional)
 │  │ Hotkeys    │  state     └──────┬───────┘         └────────────┘   │
 │  └────────────┘                   │ snapshot + log                    │
 │  obs-websocket vendor ──Actions──▶│                                   │
 │                              ┌────▼─────┐                             │
 │                              │ Persist  │ event.json (atomic) + assets│
 │                              └──────────┘                             │
 └──────────────────────────────────────────────────────────────────────┘
```

- One engine instance per active match; the queue holds the rest as data.
- State changes are broadcast as a full `state` message (small; < 4 KB) — no diffing needed.
- The plugin adds a convenience "Rallypoint Scoreboard" source type (a preconfigured Browser Source pointing at the local server) so users don't type URLs.

## 5. Non-functional requirements
- Dock action → overlay updated in **< 100 ms** on the same PC.
- Overlay idle CPU ≈ 0 (no timers except timeout countdown and logo rotation); Minimal Bar theme has no animation.
- Browser source at 30 fps is sufficient; recommend "Shutdown source when not visible" **off** so state isn't lost on scene changes.
- Event file survives power loss mid-write (atomic replace).
- Works offline. No internet required at any point.

## 6. Acceptance criteria (release)
1. Score a full 5-set indoor match and a 3-set beach match; all `tests/rules-cases.json` pass.
2. Undo works at every point, including across a set end and after "Load next match".
3. Force-kill OBS mid-set → restart → "Resume match" restores score, serve, timeouts, sets, log.
4. Swap sides flips overlay left/right (side view) and the dock's team order together.
5. Theme change and rescale apply live without reloading the browser source.
6. Dock is usable at 300 px wide; wide layout appears under 360 px tall.
7. Overlay stays inside the 5% safe area at 100% scale with 4 event logos and long subtitles (truncated with "…").
8. Phone scoring disabled by default; when enabled, it requires the PIN.

## 7. Out of scope (v1)
Player stats, rotations/lineups, substitution tracking, cloud sync, multi-court in one OBS instance (v2 candidate).
