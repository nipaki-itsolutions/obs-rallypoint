// Dock design tokens (design/tokens.json → dock.*). Don't invent colours or sizes here.
#pragma once

#include <QColor>
#include <QFont>
#include <QString>

class QScrollArea;
class QWidget;

namespace rp::ui {

namespace color {
inline const char *bg = "#1e2027";
inline const char *surface = "#272a33";
inline const char *surfaceSunken = "#22252d";
inline const char *inputBg = "#15171c";
inline const char *border = "#3b4050";
inline const char *borderSubtle = "#343846";
inline const char *text = "#e6e9ef";
inline const char *textMuted = "#a3abbb";
inline const char *accent = "#ffc72c";
inline const char *accentOn = "#14161c";
inline const char *onAir = "#c8323a";
inline const char *dangerText = "#f2a3a3";
inline const char *dangerBorder = "#5a3438";
inline const char *toggleOnBg = "#2d3a2f";
inline const char *toggleOnBorder = "#3f8f55";
inline const char *toggleOnDot = "#4fd17a";
inline const char *toggleOffDot = "#6b7385";
inline const char *dialogPrimary = "#3b6fd8";
inline const char *logPoint = "#4fd17a";
inline const char *logSet = "#ffc72c";
inline const char *logTimeout = "#2f7de1";
inline const char *logFix = "#f08a24";
inline const char *logUndo = "#a3abbb";
inline const char *logSetRowBg = "#2a2d22";
inline const char *logUndoneText = "#7a8294";
} // namespace color

namespace size {
constexpr int dockWidthDefault = 360; // widened 2026-11-30 so two-digit scores fit comfortably
constexpr int dockWidthMin = 300;
constexpr int tallLayoutMinHeight = 360;
constexpr int tab = 32;
constexpr int buttonPrimary = 64; // +1 buttons (enlarged at the user's request, 2026-11-30)
constexpr int buttonStandard = 32;
constexpr int buttonLarge = 48; // "Add scoreboard to current scene" (enlarged at the user's request, 2026-12-01)
constexpr int buttonCompact = 28;
constexpr int inputDialog = 28;
constexpr int radius = 4;
constexpr int radiusCard = 6;
constexpr int space1 = 4;
constexpr int space2 = 6;
constexpr int space3 = 8;
constexpr int space4 = 10;
constexpr int wideCentre = 190;
} // namespace size

// Loads the bundled Barlow Condensed faces once (data/fonts). Safe to call repeatedly.
void loadFonts();
// Barlow Condensed (tabular numerals) at `px` pixels, falling back to a condensed system face.
QFont scoreFont(int px, int weight);

// Stylesheet shared by the dock and dialogs. Object names select variants:
// "primary" (+1), "accent", "danger", "onAir", "toggleRow", "tag".
QString dockStyleSheet();

// Gives every push button under `root` the same fixed height (dialogs: OK / Cancel / Apply,
// Logo..., Clear, Move up...), so the theme's padding and our own styles can't make them differ.
// Buttons with the property "rpKeepHeight" set (colour swatches sized like inputs) are skipped.
void uniformButtonHeights(QWidget *root, int px);

// Live-safety: number boxes and drop-downs under `root` ignore the mouse wheel unless they have
// keyboard focus (clicked into); sliders ignore it always (click / drag only), so scrolling a dialog or the dock can't silently change rules,
// the server or a setting. The wheel scrolls the surrounding page instead.
void guardWheel(QWidget *root);

// Never a horizontal scrollbar: the scroll area (and so its dialog) is kept at least as wide as
// its content. Measured once the dialog is shown and styled; the dialog grows if needed.
void fitScrollWidth(QScrollArea *scroll);

// Gives every push button under `root` a fixed height: its minimum height if one was set in code
// (+1 = buttonPrimary, ON AIR = 36), otherwise buttonStandard. Heights live in code only, not in
// the style sheet: Qt sizes buttons from a hint that ignores style-sheet min-height, so the two
// disagreed and the card drew +1 over the -1 / Serve row. Already fixed-size buttons are skipped.
void fixButtonHeights(QWidget *root);

// Text colour (black or white) that reads on top of `bg`.
QColor readableOn(const QColor &bg);

} // namespace rp::ui
