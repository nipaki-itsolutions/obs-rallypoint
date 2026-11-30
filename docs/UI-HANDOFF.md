# UI Handoff — Rallypoint

Tokens: `design/tokens.json` (`dock.*` for Qt UI, `overlay.*` for graphics). Mockup source per screen is named in each heading. Measurements are at 100% UI scale; Qt widgets should use layouts (not fixed geometry) and respect OBS's theme where possible — tokens describe the default dark look.

---

## 1. Global rules
- **Dock/dialog text** uses the OBS application font; **numbers and team names** use Barlow Condensed with tabular numerals so digits don't shift.
- **Targets:** +1 buttons 64 px tall (primary, used during rallies); other controls 28–32 px (desktop mouse use, matches OBS).
- **Colour is never the only signal:** serving has an icon, toggles say "Shown/Hidden", log rows have text, not just dots.
- **Placeholders** in mockups (`[Event name]`, `[Team subtitle]`, `[Round]`, `[Time]`) are user data.
- **Truncation:** single-line text ends with "…" (`Qt::ElideRight`); full text in tooltip.

---

## 2. Score dock — `Dock.dc.html`, `ObsWindow.dc.html`

### Overview
Primary operator surface. Registered as an OBS dock titled "Rallypoint". OBS draws the title bar (float/close); the plugin must **not** draw its own header.

### Layout
| Layout | When | Structure |
|---|---|---|
| Tall (default) | dock height ≥ 360 px | Tabs (32 px) → scrollable content (padding `space-3`, gap `space-3`) → footer hint (10 px text) |
| Wide | dock height < 360 px | 3 columns: Team A card · centre controls (190 px) · Team B card. Tabs collapse into an overflow menu (⋯) at top-right |

Width: default 360 px, minimum 300 px. Each points number always has room for two digits at 50 px. Team cards are a 2-column grid (`1fr 1fr`, gap 6 px) and shrink equally.

### Tabs
`Score | Queue | Graphics | Log` — tab buttons 32 px, active tab = white text + 2 px `accent` underline; inactive = `text-muted`. Remember the last tab per session.

### Score tab
| Element | Spec | Behaviour |
|---|---|---|
| ON AIR toggle | 36 px, `on-air` bg when on, `border` grey when off | Shows/hides all graphics on program (fade ≤ 300 ms) |
| Set label | 13 px bold "Set 4 · Sets 2–1"; sub-line 11 px muted "Final · to 25, win by 2" | — |
| Undo | 36×36 icon button, `aria`/accessible name "Undo last action" | Undo one Action. Disabled when stack empty |
| Status banner | 26 px, `accent` bg, 11 px 800 uppercase | "SET POINT · ALPHA" / "MATCH POINT · …" / "MATCH WON · …" / "DECIDING SET · TOSS: CHOOSE WHO SERVES" (points disabled until Serve is pressed) / "TEAMS CHANGE COURTS" (after a set, at 8 in the deciding set, beach intervals) / "TECHNICAL TIME-OUT" (beach). Hidden otherwise |
| Team card | `surface` bg, 1 px `border-subtle`, radius 6; top strip 5 px = main colour (2 parts) + second colour (1 part) | Order follows court sides; flips on Swap sides |
| Team name / subtitle | 18 px condensed / 10 px muted, elided | — |
| Sets won | "Sets **2**" right-aligned | — |
| Points | 50 px condensed 800, 48 px row; serve icon (16 px, `accent`) left of the number when serving | — |
| +1 | 64 px, full width, team main colour bg, white text 26 px 800 | point(team). Auto-detects set/match end |
| −1 / Serve | 32 px, 2-col | −1: removePoint (disabled at 0). Serve: setServe; pressed state = `accent` bg |
| Timeout | 32 px, label + dots (8 px; filled = remaining) | timeout(team). Disabled at limit with tooltip "No timeouts left this set" |
| Swap sides / End set / Reset match | 32 px, 3-col | Reset asks for confirmation. End set disabled on a tie. Swap glows (`accent` border) when a side switch is due |
| Set history line | 11 px muted, "S1 25–21 · S2 22–25 · S3 25–19" | "No completed sets yet" when empty |

### Queue tab
NOW row (red NOW tag), NEXT row (yellow NEXT tag), later rows (grey LATER). **Load next match** (36 px, `accent`) → loadMatch(next); undoable. **+ Add match** appends an empty match. **Edit queue…** opens the Match queue dialog. Empty state: "No match prepared yet."

### Graphics tab
1. **Theme** dropdown (6 themes).
2. **Scoreboard size**: slider 50–150 step 5, value label "100%", presets S/M/L/XL (selected = `accent`). Note: "Redraws at the new size, so text stays sharp."
3. Toggle rows (32 px): Scoreboard, Set scores, Full scoreboard, Auto point banner, Timeout tag, Event logos, Rotate logos, Full-screen logo card. On = green dot, `toggle-on-*` colours, right label "Shown"; off = grey, "Hidden".

### Log tab
| Element | Spec |
|---|---|
| Header | "Match log" bold + "N entries" muted + "Stream time · newest first" |
| Row | grid `56px 1fr auto`, 5×8 px padding: time (Consolas 11 px, h:mm:ss) · dot + text (elided) · score after (11 px tabular) |
| Kinds | point (green), set/match (yellow, row bg `#2a2d22`), timeout (blue), correction (orange), undo (grey) |
| Undone | text `line-through`, colour `#7a8294`; followed by an "Undo" row |
| Buttons | Export CSV… · Copy video chapters (32 px, 2-col) |
| Empty | "No actions yet." |

### Wide layout (bottom-docked) — `ObsWindow.dc.html`
Team columns: name + "Sets n", points 50 px, +1 64 px, row of −1 / Serve / T/O (32 px). Centre: set label, status banner, ON AIR, Undo + Swap, **size row** (− button 32, slider, + button 32, "100%"), "Next: C vs D" button.

### States
| Element | State | Behaviour |
|---|---|---|
| Any button | Hover | bg lighten ~6% |
| Any button | Pressed | bg darken ~6% |
| Any button | Disabled | 40% opacity, tooltip explains why |
| Dock | Locked | All score controls disabled except Unlock; padlock icon in tab row |
| Dock | Server error | Thin red bar under tabs: "Overlay not connected — retrying" (scoring still works) |

### Accessibility
Tab order: tabs → ON AIR → Undo → Team A (+1, −1, Serve, Timeout) → Team B → bottom row. Every icon-only button has an accessible name. Status banner changes are announced (`QAccessible::Event` / live region equivalent).

---

## 3. Match queue dialog — `Queue.dc.html`
Modal-less Qt dialog, default 880×600, min 760×520, title "Match Queue — Rallypoint".

| Area | Spec |
|---|---|
| Left list (260 px) | Cards: "#n · Round", status tag (LIVE red / NEXT · READY yellow / READY yellow / DRAFT grey), "TEAM ▮▮ vs TEAM ▮▮" (colour chips show main + second), time. Selected = `accent` border, `#2f2b1d` bg. Scrolls. "+ Add match" (30 px dashed) |
| Right editor | Match #n + tag + hint text. Row: Round/title · Scheduled time · Rules. Two team fieldsets: Name on screen, Subtitle, Main colour, Second colour, Logo 1…, Logo 2…. Checkboxes: Use the event's 4 logos; Show "Up next" card. Row: Move up · Move down · Duplicate · Delete |
| Footer | Cancel · Apply · **OK** (primary `dialog-primary`) |

Rules: the LIVE match can't be moved or deleted; edits to it apply on the next state push. A match is READY when both team names are filled; otherwise DRAFT. Delete asks for confirmation.

---

## 4. Match setup dialog — `Settings.dc.html`
Sections: Event title · Rules preset (Indoor / Beach / Custom + Best of, Points per set, Deciding set, Timeouts per set, Win by 2, side-switch reminder, Point cap) · Team A / Team B (Name on screen, Subtitle, Short (3 chars), Main colour, Second colour, Team logo 1, Team logo 2) · Event branding (4 event logos each with Side: Left/Right — defaults L, L, R, R; Several logos layout; Show logo; Corner; Rotate every (s)) · Overlay theme · Animation · Scoreboard size (%). Footer: Cancel · Save and start match.

Validation: short name max 3 chars (auto-uppercase); points per set 1–99; deciding set ≤ points per set; logo files PNG/SVG/JPG/WebP ≤ 10 MB, warn if < 512 px.

---

## 5. Overlays — `Main.dc.html`, `SideView.dc.html`, `Overlays.dc.html`, `Themes.dc.html`
Rendered by the theme HTML in the Browser Source. Sizes below at 1280×720 reference; multiply by canvasWidth/1280.

### 5.1 Side view (horizontal bar, bottom centre)
Bottom inset 36 px (5%). Stack: top tab (26 px: "[Event] · Set 4" + optional white "Set point · Alpha") → bar (60 px) → set-history chips ("S1 25–21", 17 px) → optional event-logo row.
Bar, left→right: event logo tile (64, optional) · colour strip (main 8 px + second 4 px) · team logos (2 × 36 px circles) · name (28 px) / subtitle (11 px) right-aligned · serve icon · sets (28 px on `sets-bg`) · **score** "24 : 22" (44 px on `score-bg`) · sets · name/subtitle left-aligned · serve icon · team logos · strip (second 4 + main 8). Mirrors exactly for the right team.

### 5.2 End line (stacked scorebug, top left)
Inset 64/36 px. Optional event logo column (88 px). Header 26 px (event · "Best of 5"). Two 56 px team rows: grid `10px 84px 1fr 28px [34px×3 set history] 48px 72px` = colour strip (main + 4 px second) · 2 team logos (32 px) · name 27 px + subtitle 11 px · serve icon · set history · sets · points (40 px on `score-bg`). Footer 28 px: "Set 4" + "Set point · Alpha".

### 5.3 Event logos (up to 4, each Left or Right)
| Layout | Placement |
|---|---|
| Left + right corners (default) | Left logos top-left, right logos top-right, 80 px tiles, gap 10, panel `rgba(10,16,28,0.45)` radius 12 |
| Beside scoreboard | Left logos left of the bar, right logos right of it, 64 px tiles on `#0a101c` |
| Row | All in one corner |
| Rotate | One 96 px slot, dots below, cycles every N s (cross-fade 300 ms) |
| Under scoreboard | 44 px tiles in a row under the bar |
With 1 logo, two-sided layouts fall back to Row. "Show logo: Off" hides all. In **end-line view** the scorebug owns the top-left corner, so all event logos go to the right-hand corner.

### 5.4 Other graphics (`Overlays.dc.html`)
Compact one-line bar (top centre, vertical/phone streams) · Full scoreboard table (sets 1–5, "–" for unplayed, winning set scores bold) · Set/Match point banner (72 px: yellow label + team block) · Timeout tag with mm:ss countdown and remaining dots · Video challenge tag (white label) + result tag (green "CHALLENGE SUCCESSFUL" / grey "Challenge failed").

### Motion
| Element | Trigger | Animation | Duration | Easing |
|---|---|---|---|---|
| Scoreboard | Show/hide | slide 12 px + fade | 250 ms | ease-out / ease-in |
| Points digit | point() | vertical flip of changed digit only | 200 ms | ease-out |
| Points digit | removePoint/undo | instant swap (no flip) | 0 | — |
| Point banner | set/match point reached (or changes team / set → match point) | slide in from left | 250 ms | ease-out; hides by itself after 5 s (the tab line keeps showing the status) |
| Logo rotate | timer | cross-fade | 300 ms | linear |
| Theme / scale change | user | instant re-layout | 0 | — |
Minimal Bar and Classic LED: no motion. Respect a global "Reduce motion" setting.

### Edge cases
- Names > 14 chars: shrink-to-fit down to 80% font size, then elide. Subtitles elide at the bar's max width (side view max bar width = 90% of canvas).
- Missing team logo: slot collapses (no empty circle on air). Missing event logo file: skip it, log a warning.
- Scores ≥ 30 (long deuce): score block widens; tabular numerals keep it stable.
- Overlay disconnected from server: keep last state on screen, reconnect with backoff (1, 2, 4, 8 s max).
