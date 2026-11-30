// The overlay `state` message (docs/API.md §2). Pure C++: built from the event,
// the engine and the visibility flags, sent whole on every change (< 4 KB).
#pragma once

#include "../core/match_engine.hpp"
#include "event.hpp"
#include "json.hpp"

namespace rp {

// Which graphics are shown on program. Session state (not part of the event file).
struct Visibility {
	bool onAir = true; // master switch (ON AIR); off hides everything
	bool scoreboard = true;
	bool setScores = true;
	bool fullScoreboard = false;
	bool autoBanner = true;
	bool timeoutTag = true;
	bool eventLogos = true;
	bool rotateLogos = false;
	bool logoCard = false;
	bool serverTag = true; // "SERVING #7 SANTOS" corner tag (only when rosters are entered)
	int serverTagSeconds = 0; // auto-hide: 0 = stays up; 3..30 = shows for N s per show request
	// Bumped only by explicit requests (picking a server, "Show server tag now", its hotkey).
	// With auto-hide on, the overlay shows the tag when this changes — never because of points.
	int serverTagShowId = 0;
	// Quick hide: bumped by the Hide button / hotkey. serverTagHeld = the last request was a hide,
	// so with auto-hide off the tag stays down until the next show request.
	int serverTagHideId = 0;
	bool serverTagHeld = false;
	// Event logo size, independent of the scoreboard size: 0.5 .. 2.0 (1 = design size).
	double logoScale = 1.0;
};

// Event-relative logo path ("assets/x.png") → URL served by the plugin ("/assets/x.png").
std::string assetUrl(const std::string &relative);

Json visibilityToJson(const Visibility &v);

// The `state` object. `technicalTimeout` marks an active beach TTO for the overlay tag.
Json overlayState(const Event &event, const MatchEngine &engine, const Visibility &vis);

// Full message: { "type": "state", "rev": n, "state": {...} }.
Json stateMessage(const Json &state, std::uint64_t rev);

// { "type": "event", "name": "...", "data": {...} } for an engine event.
Json eventMessage(const EngineEvent &ev, const MatchInfo &info);

} // namespace rp
