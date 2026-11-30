# API — overlays, remote control, hotkeys

## 1. Local server
- Default bind `127.0.0.1:47290` (configurable; pick the next free port if busy and update the browser source URL automatically).
- Phone scoring (optional, off by default): additionally bind the LAN interface, require a 4–6 digit PIN, show URL + QR code in the dock.
- **Recommended library:** IXWebSocket (BSD-3, provides both HTTP server and WebSocket server, no Boost). Alternatives: cpp-httplib (HTTP) + websocketpp/asio (what obs-websocket uses). Confirm licence compatibility with the user before adding.
- Optional fallback to investigate: pushing state into the page via obs-browser's JavaScript event mechanism instead of WebSocket. Verify it exists in the targeted OBS version before relying on it.

### HTTP routes
| Route | Purpose |
|---|---|
| `GET /overlay?theme=<id>&view=side|endline` | Theme page (served from `data/themes/<id>/`) |
| `GET /themes/<id>/<file>` | Theme assets |
| `GET /assets/<file>` | Logos copied into the event folder |
| `GET /state` | Current state JSON (same shape as the `state` message) |
| `GET /phone` | Phone scoring page (only when enabled) |

## 2. WebSocket `/ws`
JSON messages, one object per frame.

### Server → client
```json
{ "type": "state", "rev": 128, "state": { ... } }
{ "type": "event", "name": "pointBanner" | "setWon" | "matchWon" | "timeoutStarted" | "timeoutCancelled" | "technicalTimeout" | "courtChange" | "challenge", "data": { ... } }
```
`state` is always the full state (see below). Clients ignore messages with a lower `rev` than the last seen.

### Client → server (phone page / external tools)
```json
{ "type": "hello", "role": "overlay" | "phone", "pin": "1234" }
{ "type": "action", "action": "point", "team": "A" }
```
Actions: `point`, `removePoint`, `setServe`, `timeout`, `cancelTimeout` (all take `team: "A"|"B"`; `cancelTimeout` gives back that team's last timeout of the set without undoing anything else, and sends the `timeoutCancelled` event so overlays stop the countdown), `setServer` (`team` plus `number` and/or `name`: picks who serves for that team; points never change it), `endSet`, `undo`, `swapSides`, `loadNextMatch`, `setVisible` (`graphic`, `visible`), `setScale` (`value` 0.5–1.5), `setTheme` (`id`). Overlays (`role: overlay`) may not send actions.

Keep-alive and resync (any client): `{"type":"ping"}` is answered with `{"type":"pong","rev":<newest state rev>}`; `{"type":"sync"}` resends the current `state` message. The phone page pings every 3 s, treats 7 s of silence as a lost connection, asks for `sync` when a pong shows a newer `rev` than it has, and locks its buttons until a fresh state has arrived on the current connection.

### State shape
```json
{
  "event": { "title": "[Event name]", "logos": [ { "src": "/assets/logo1.png", "side": "L" } ] },
  "settings": { "theme": "broadcast-dark", "view": "side", "scale": 1.0, "logoLayout": "corners", "logoPlacement": "both", "rotateSeconds": 10, "safeArea": 0.05, "reduceMotion": false },
  "visibility": { "scoreboard": true, "setScores": true, "fullScoreboard": false, "autoBanner": true, "timeoutTag": true, "eventLogos": true, "rotateLogos": false, "logoCard": false },
  "match": {
    "id": "m2", "round": "Final", "rules": { "bestOf": 5, "points": 25, "decider": 15, "winBy": 2, "cap": null, "timeouts": 2 },
    "teams": {
      "A": { "name": "ALPHA", "short": "ALP", "subtitle": "", "colors": ["#e0463c", "#ffffff"], "logos": ["/assets/a1.png", "/assets/a2.png"] },
      "B": { "name": "BRAVO", "short": "BRA", "subtitle": "", "colors": ["#2f7de1", "#ffc72c"], "logos": [] }
    },
    "leftTeam": "A",
    "set": 4, "points": { "A": 24, "B": 22 }, "sets": { "A": 2, "B": 1 },
    "history": [ { "A": 25, "B": 21 }, { "A": 22, "B": 25 }, { "A": 25, "B": 19 } ],
    "serve": "A", "timeoutsUsed": { "A": 1, "B": 2 },
    "server": { "A": { "number": 7, "name": "SANTOS" }, "B": null },
    "status": { "kind": "setPoint", "team": "A" },
    "firstServeOfSet": "B", "tossNeeded": false,
    "switchDue": false, "finished": false
  },
  "next": { "id": "m3", "label": "CHARLIE vs DELTA", "round": "[Round]" }
}
```
`status.kind`: `none | setPoint | matchPoint | setWon | matchWon`.
`server`: each team's current server from the optional roster (`null` without one); `number` and `name` are each optional. The overlay shows the serving team's entry as a corner tag when `visibility.serverTag` is true. `visibility.serverTagSeconds`: 0 = the tag stays up; 3–30 = it appears only on a show request and hides after that many seconds. `visibility.serverTagShowId` increases on each show request (picking a server, the Show button on the serving team's card, the hotkey); scoring never changes it.
`tossNeeded`: true at the start of the deciding set until the operator sets the serve; the overlay hides the serve icon meanwhile.
Events also include `technicalTimeout` (beach, sets 1–2 at combined 21) and `courtChange`.
When a technical time-out and a court change fall on the same point (beach: 21 combined is also a multiple of 7), only one event is sent: `technicalTimeout` with `"data": { "seconds": 30, "courtChange": true }`. Overlays show the TTO tag; `match.switchDue` is also true.

## 3. obs-websocket vendor
Register vendor `rallypoint` (`obs_websocket_register_vendor`). Requests mirror the WebSocket actions (`Point`, `RemovePoint`, `SetServe`, `SetServer`, `Timeout`, `CancelTimeout`, `EndSet`, `Undo`, `SwapSides`, `LoadNextMatch`, `SetVisible`, `SetScale`, `SetTheme`, `GetState`). Emit vendor event `StateChanged` with the state object. This is what Stream Deck / Bitfocus Companion users will bind to.

## 4. Hotkeys (`obs_hotkey_register_frontend`, unbound by default)
| ID | Name |
|---|---|
| `rallypoint.point_left` / `rallypoint.point_right` | Point to left / right team (follows court side — survives swaps) |
| `rallypoint.remove_left` / `rallypoint.remove_right` | Remove point left / right |
| `rallypoint.serve_left` / `rallypoint.serve_right` | Set serve |
| `rallypoint.timeout_left` / `rallypoint.timeout_right` | Timeout |
| `rallypoint.cancel_timeout_left` / `rallypoint.cancel_timeout_right` | Cancel timeout (give the last one back) |
| `rallypoint.undo` | Undo |
| `rallypoint.swap` | Swap sides |
| `rallypoint.toggle_onair` | Show/hide all graphics |
| `rallypoint.show_server_tag` | Show server tag now (for the auto-hide seconds) |
| `rallypoint.toggle_server_tag` | Show/hide server tag |
| `rallypoint.toggle_full` | Full scoreboard |
| `rallypoint.scale_up` / `rallypoint.scale_down` | Scoreboard size ±10% |
| `rallypoint.next_match` | Load next match |

Left/right (not A/B) because the operator watches the court; the mapping flips with Swap sides.
