// "Add scoreboard to current scene": creates OBS's own Browser Source, preconfigured for
// the Rallypoint overlay (docs/SPEC.md §4 — users never type a URL). Sources made this way
// carry a "rallypoint": true marker in their settings so their URL follows the server port.
//
// (A custom source type wrapping a private browser_source was tried first; OBS's browser
// did not paint through it in OBS 33, so the proven Browser Source is used directly.)
#pragma once

#include <QString>

namespace rp {

// Adds the scoreboard to the scene currently on program (preview in Studio Mode).
// Returns the new source's name, or an empty string with `error` set.
QString addScoreboardToCurrentScene(int port, QString *error);

// Called whenever the server (re)starts: points every marked Browser Source at `port`.
void setScoreboardPort(int port);

} // namespace rp
