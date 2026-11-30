# Rallypoint – user guide

Rallypoint is a free volleyball scoreboard for OBS Studio (30.0 or newer, Windows 10/11).
You keep score in a dock inside OBS. The scoreboard appears on your stream through a source
you add once.

## 1. Install

**Installer.** Run `obs-rallypoint-<version>-Windows-Installer.exe` with OBS closed. The
installer isn't code-signed, so Windows SmartScreen may warn you. Choose **More info → Run
anyway**.

**Portable zip.** Close OBS, then extract `obs-rallypoint-<version>-windows-x64.zip` into
your OBS folder (usually `C:\Program Files\obs-studio`). The `obs-plugins` and `data` folders
merge with the ones already there.

**To uninstall**, use *Apps & features*. If you used the zip, delete
`obs-plugins\64bit\obs-rallypoint.dll` and `data\obs-plugins\obs-rallypoint`.

## 2. First match in five minutes

1. Start OBS. Open **Docks → Rallypoint**. New docks start hidden.
2. In the dock, open **Queue → Match setup…**. Enter the event title, pick the rules
   (*Indoor 6v6*, *Beach 2v2* or *Custom*) and enter both teams: name, short name, colours
   and logos. Click **Save and start match**. Under **Team colours**, choose **1 colour** for a
   single solid team colour or **2 colours** for a main and a second colour.
3. Add the graphics to a scene: select the scene, then in the dock open **Graphics → Add
   scoreboard to current scene**. This adds a Browser Source named *Rallypoint Scoreboard*,
   already sized to your canvas and muted in the Audio Mixer (the scoreboard makes no sound). Pick the camera view in **Graphics → Camera view**:
   - **Side view**: horizontal bar at the bottom.
   - **End line**: stacked scorebug at the top left.

   Don't resize the source in the preview; use **Scoreboard size** instead.
4. Press **Serve** on the team that serves first, then score with the big **+1** buttons.

## 3. The dock

| Tab | What it does |
|---|---|
| **Score** | **ON AIR** shows or hides every graphic. Each team card has +1, −1, Serve and Timeout (the dots show timeouts left). The small **↶** button next to Timeout gives that team's last timeout back if it was taken by mistake: only the timeout is undone, points scored since stay, and it can itself be undone. Below are **Swap sides**, **End set** and **Reset match**, then the set history. |
| **Queue** | The day's matches, numbered #1, #2… in the same order as the queue editor, each tagged NOW / NEXT / LATER / DONE. **Load next match** switches to the next one, and Undo goes back. **Edit queue…** opens the queue editor. **Export event…** / **Import event…** save or load the whole event (see §7). |
| **Graphics** | Theme, camera view, scoreboard size (50–150 %, presets S/M/L/XL), **Event logo size** (50–200 %, independent of the scoreboard size) and switches for each graphic. Sliders only change when clicked or dragged, never with the mouse wheel. **Copy overlay URL** is for a Browser Source you add yourself. **Score from your phone** has step-by-step phone setup (see §8). |
| **Log** | Every action with stream time. Undone entries are struck through. **Export CSV…** saves the log. **Copy video chapters** puts YouTube chapter lines on the clipboard. |

- **Undo (↶)** reverses the last action, including a set or match win, a loaded match or a
  reset. Nothing is ever deleted from the log.
- **Lock (🔓)** disables the score buttons so a stray click can't change the score.
  Hotkeys and remote control still work.
- If you dock Rallypoint at the bottom of OBS and it's shorter than 360 px, it switches to a
  wide three-column layout. The tabs move into the **⋯** menu.

### Banners in the dock

| Banner | What to do |
|---|---|
| **SET POINT / MATCH POINT** | Nothing; this is information only. On the stream, the big banner shows for 5 seconds and then hides; the small line above the score keeps showing it. |
| **DECIDING SET · TOSS** | Points are blocked until you press **Serve** for the team that won the toss. Use **Swap sides** first if the toss also changed sides. |
| **TEAMS CHANGE COURTS** | With *Follow court changes automatically* on (the default), the overlay has already flipped sides. Press **Swap sides** if the teams didn't actually switch. |
| **TECHNICAL TIME-OUT** | Beach, sets 1–2, at 21 combined points. The overlay shows a 30 s countdown. |

## 4. Rules

Indoor and Beach follow the FIVB 2025–2028 rules:

- Sets go to 25 or 21, win by 2; the deciding set goes to 15.
- Rally scoring: the team that wins the rally serves next.
- Time-outs reset every set.
- The first serve alternates between sets; a toss decides the deciding set.

**Custom** lets you change best of, points per set, deciding-set points, win by 2, the
number of time-outs, the side-switch interval and an optional point cap.

## 5. Players and the server tag (optional)

You can show who is serving, for example **SERVING #7 SANTOS**, in the bottom corner on the
serving team's side.

1. In **Match setup** or **Edit queue…**, type the team's players in **Players**, one per line:
   `7 Santos`, `#12`, or just `Cruz`. Number and name are both optional.
2. The first player in the list is the team's server to begin with.
3. To change who serves, pick the player in the **Server** list at the bottom of the team card,
   under the Timeout button. Scoring never
   changes it by itself: the server stays whoever you picked until you pick someone else.
4. Undo also undoes a server change.
5. Show or hide the tag with **Graphics → Server tag**, or bind the hotkey *Rallypoint: Show/hide
   server tag*.
6. To have the tag appear only briefly, tick **Graphics → Auto-hide server tag after** and set the
   seconds (3–30). The tag then appears only when you ask for it, and hides by itself:
   - when you pick a server in the team's **Server** list, or
   - with the **Show** button under the Server list on the serving team's card, or the hotkey
     *Rallypoint: Show server tag now*.

   **Hide** (next to Show, or the hotkey *Rallypoint: Hide server tag now*) takes the tag off the
   stream immediately; with auto-hide unticked it stays off until you press Show or pick a server.

   Scoring never makes it appear. With auto-hide unticked, the tag stays up the whole time.

Leave **Players** empty and nothing changes: no server list, no tag.

## 6. Hotkeys

Set them in **Settings → Hotkeys**. They're all listed under *Rallypoint: …* and are unbound
by default.

Hotkeys work by court side, not by team: *Point to left team* always means the team on the
left of your screen, even after the teams swap sides. The full set:

- **Per side:** point, remove point, serve and timeout, left and right.
- **General:** undo, swap sides, show/hide all graphics, show/hide server tag, full scoreboard,
  size ±10 %, and
  load next match.

## 7. Safety: your score is never lost

- Every action is saved to disk immediately, in a crash-safe way.
- If OBS or the PC goes down mid-match, Rallypoint shows **Resume match?** when OBS starts
  again. The score, serve, sides, time-outs, sets and log come back exactly as they were.
  Pressing Esc or closing the prompt also resumes.
- **Where your data lives:** the event file is in
  `%APPDATA%\obs-studio\plugin_config\obs-rallypoint\events\default\`. Logos you pick are
  copied into its `assets` folder, so you can move the folder to another PC.

### Export and import an event

**Queue → Export event…** saves the whole event to one `.rallypoint` file: teams, short
names, colours, logos, players, rules, the match queue, scores and logs. Use it as a backup
before a tournament day, or to move the event to another PC.

**Queue → Import event…** loads a `.rallypoint` file and **replaces** the current event:

1. Rallypoint checks the file first and tells you what's in it (event name, number of matches
   and logos). Nothing changes until you click **Replace event**; **Cancel** is the default.
2. The current event is backed up first, to
   `…\events\default\backups\<date-time>\` (event file and logos), so nothing is lost.
   To go back, import is not needed: copy that `event.json` back while OBS is closed.
3. The imported event becomes the current event. The undo history starts fresh.

For safety an import never turns on phone scoring (that opens a network port) and never sets
a custom theme folder from another PC; turn phone scoring on again in Match setup if needed.

## 8. Remote control

**Stream Deck / Bitfocus Companion (obs-websocket).** Use *vendor requests* with vendor
`rallypoint`:

- Requests: `Point`, `RemovePoint`, `SetServe`, `SetServer`, `Timeout`, `EndSet`, `Undo`, `SwapSides`,
  `LoadNextMatch`, `SetVisible`, `SetScale`, `SetTheme` and `GetState`.
- For team actions, send `{"team": "A"}` or `{"side": "left"}`.
- Rallypoint emits the vendor event `StateChanged` after every change.

### Score from your phone (optional, off by default)

The same steps are in the dock: **Graphics → Score from your phone**.

1. **Turn it on.** Graphics tab → **Phone scoring settings…** (this opens **Match setup**). In
   **Phone scoring**, tick *Let a phone on the same Wi-Fi keep score*, type a PIN of 4–6
   digits, and click **Save and start match**. The current score is kept.
2. **Allow it in Windows Firewall.** The first time, Windows may ask whether OBS may use the
   network. Tick **Private networks** and click **Allow**.
3. **Same Wi-Fi.** Connect the phone to the same Wi-Fi as the PC. Mobile data or a guest
   Wi-Fi network won't work.
4. **Open the page.** The Graphics tab now shows an address like
   `http://192.168.1.20:47290/phone` and a QR code. Scan the code with the phone's camera, or
   type the address into its browser. The QR code contains only the address, never the PIN.
5. **Enter the PIN** and tap **Start scoring**. The dock shows the PIN as •••• so it never
   appears on a capture by accident; press **Show PIN** to see it for 10 seconds. In Match
   setup the PIN box is hidden too; tick **Show** next to it to read it.
6. **Score.** The phone has +1 / −1 for each team, Serve, Timeout, Swap sides and Undo.
   Everything it does is logged in the dock and can be undone there as usual.

OBS always keeps the real score; the phone only shows it. If the connection drops (Wi-Fi blip,
phone screen locked, walked out of range) the phone shows a red **Offline — waiting for OBS**
banner and locks its buttons, so nothing can be scored from an old score. It reconnects by
itself, picks up the current score from OBS (including points scored in the dock meanwhile) and
unlocks. When the phone wakes up or the browser tab comes back, it always re-syncs first.

If the page doesn't open on the phone:

- Check the phone really is on the same Wi-Fi (not mobile data, not a guest network).
- Try the other addresses listed under the QR code ("If the phone can't open it, try: …"). Rallypoint
  shows the address of the PC's main network first and leaves out virtual adapters
  (Hyper-V / WSL, VirtualBox, VMware, VPNs) that a phone can never reach.
- In Windows **Settings → Network & internet**, set the PC's network to **Private**.
- In **Windows Defender Firewall → Allow an app**, make sure OBS Studio is allowed on Private
  networks.
- Some public or venue Wi-Fi networks block devices from talking to each other. Use your own
  router or the phone's hotspot (connect the PC to the hotspot) instead.

- Five wrong PINs lock that phone out for a minute.
- Rallypoint only listens on your local network while this is on. Nothing is reachable from
  the internet.
- Allow it in Windows Firewall only for *Private* networks, never *Public*.
- Turning phone scoring off in Match setup closes the network port again.

## 9. Hide graphics on some scenes

In **Match setup → Hide scoreboard on scenes**, tick scenes such as *Intermission* or
*Replay*. All Rallypoint graphics hide while those scenes are on program and come back
afterwards. The ON AIR toggle isn't changed.

## 10. Troubleshooting

| Problem | Fix |
|---|---|
| No dock | **Docks → Rallypoint**. |
| The source is blank | Check that the *Browser* plugin is installed (it ships with OBS). In OBS's log (**Help → Log Files**), look for `[rallypoint] overlay server on 127.0.0.1:<port>`. If another program used port 47290, Rallypoint picks the next free port and updates the sources it added automatically. A Browser Source you added by hand with a copied URL isn't updated. |
| Red bar "Overlay not connected" | An overlay that was connected has gone away, or the server couldn't start. Scoring still works and is still saved. |
| The scoreboard looks blurry | Don't stretch the source in the preview. Use **Graphics → Scoreboard size**, which redraws it at the new size. |
