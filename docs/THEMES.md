# Theme authoring guide

An overlay theme is one folder of plain HTML, CSS and JS. Themes run in OBS's Browser Source
and are served by Rallypoint at `/themes/<id>/`. They don't use frameworks or a build step,
and nothing in a theme may load from the internet: overlays must work offline.

## Folder layout

```
data/themes/<id>/
  index.html   loads the shared base CSS + engine, then the theme's own files
  theme.json   metadata
  style.css    colour/shape tokens (and any overrides)
  overlay.js   one line: Rallypoint.start({...})
data/themes/_shared/
  rallypoint-base.css      layout for every graphic (sizes, positions, motion)
  rallypoint-overlay.js    transport, rendering, scale, logos, banners, countdowns, demo mode
```

`<id>` must match `[a-z0-9_-]{1,40}`.

## The smallest theme

The quickest start is to copy `broadcast-dark` and edit `style.css`. Every colour and shape
is a CSS variable:

```css
:root {
  --panel: #121b2d; --panel-deep: #0a101c; --text: #ffffff; --subtitle: #b9c5d6;
  --sets-bg: #1d2a43; --sets-text: #ffffff; --score-bg: #ffc72c; --score-text: #0a101c;
  --muted: #8d9ab0; --divider: #24314a; --radius: 6px; --border: none;
  --serve: #ffc72c; --banner-bg: #ffc72c; --banner-text: #0a101c;
  --font-score: 'Barlow Condensed', sans-serif; --score-weight: 800;
}
```

`overlay.js`:

```js
Rallypoint.start({ id: 'my-theme', animation: true }); // animation: false = no motion at all
```

**Fonts.** Bundled fonts are served at `/fonts/`: Barlow Condensed 600/700/800 and Share
Tech Mono. To add your own, put the file in `data/fonts/`, keep its licence next to it, and
declare it with `@font-face` in `style.css`.

## Sizing rules (important)

All sizes are reference pixels on a 1280×720 canvas, multiplied by `--k`:

```css
.my-thing { height: calc(var(--k) * 60px); }
```

- `--k` = canvas width ÷ 1280 × the operator's **Scoreboard size**, so the scoreboard
  re-renders sharp at every size and is never stretched.
- `--u` is the same without the size factor; use it for positions that shouldn't grow.
- Keep everything inside the safe area: `calc(var(--safe) * 100vh)` and
  `calc(var(--safe) * 100vw)`. The safe area is 5 % by default.

## Elements you can style

| Selector | Graphic |
|---|---|
| `.side`, `.side .tab`, `.side .bar`, `.side .team`, `.side .sets`, `.side .score`, `.side .chips span` | Side-view bar (bottom centre) |
| `.endline .bug`, `.eh`, `.erow`, `.hist`, `.esets`, `.epts`, `.ef` | End-line scorebug (top left) |
| `.banner .bl`, `.banner .bt` | Set point / match point banner |
| `.tag`, `.tag .count`, `.tag.challenge` | Timeout / technical time-out countdown, challenge tag |
| `.full`, `.full td`, `.upnext` | Full scoreboard and *Up next* card |
| `.corner`, `.beside`, `.under`, `.rot`, `.card` | Event logos (corners, beside, under, rotating slot, full-screen card) |
| `.serve`, `.strip .c1/.c2`, `.tlogos img`, `.name`, `.sub`, `.digit` | Shared parts |

**Team colours** are available as these variables:

- `--cA1` / `--cA2` / `--cB1` / `--cB2`: main and second colour of teams A and B.
- `--tA` / `--tB`: the main colour, darkened until white text reads at 4.5:1.
- `--team`: set on each team block. See `team-colours/style.css` for an example.

**Motion.** `<body>` gets the class `anim-slide-flip`, `anim-fade` or `anim-none`, depending
on the operator's *Animation* setting, *Reduce motion*, and your `animation` flag. Keep every
transition at 300 ms or less, and never animate a correction: the engine only adds `.flip`
to digits that went *up*.

## Testing without OBS

Open `index.html` straight from disk, or add `?demo=1`. The engine then plays a demo match.
Other useful URL parameters:

| Parameter | Effect |
|---|---|
| `view=endline` | End-line scorebug instead of the side bar |
| `scale=1.4` | Test the XL size |
| `full=1` | Show the full scoreboard |
| `logos=beside` (or `under`, `row`, `rotate`) | Test an event-logo layout |
| `debug=1` | Show the connection indicator |

When the files are served (for example by Rallypoint itself), the bundled fonts load too.

## State and events

Themes receive the full `state` message on every change, plus `event` messages:
`pointBanner`, `setWon`, `matchWon`, `timeoutStarted`, `technicalTimeout` and `courtChange`.
The message shapes are documented in `docs/API.md` §2. If you need more than CSS, you can
replace `overlay.js` with your own renderer. Connect to `ws://<host>/ws`, send
`{"type":"hello","role":"overlay"}`, and ignore messages whose `rev` isn't newer than the
last one you saw.
