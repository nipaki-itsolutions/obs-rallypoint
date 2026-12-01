#include "style.hpp"

#include <obs-module.h>
#include <util/bmem.h>

#include <QFontDatabase>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTimer>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace rp::ui {

namespace {
QString g_family;
bool g_loaded = false;
} // namespace

void loadFonts()
{
	if (g_loaded)
		return;
	g_loaded = true;
	for (const char *file : {"fonts/BarlowCondensed-SemiBold.ttf", "fonts/BarlowCondensed-Bold.ttf",
				 "fonts/BarlowCondensed-ExtraBold.ttf"}) {
		char *path = obs_module_file(file);
		if (!path)
			continue;
		const int id = QFontDatabase::addApplicationFont(QString::fromUtf8(path));
		bfree(path);
		if (id >= 0 && g_family.isEmpty()) {
			const QStringList fam = QFontDatabase::applicationFontFamilies(id);
			if (!fam.isEmpty())
				g_family = fam.first();
		}
	}
}

QFont scoreFont(int px, int weight)
{
	loadFonts();
	QFont f(g_family.isEmpty() ? QStringLiteral("Bahnschrift Condensed") : g_family);
	f.setPixelSize(px);
	f.setWeight(static_cast<QFont::Weight>(weight));
	f.setStretch(g_family.isEmpty() ? QFont::Condensed : QFont::Unstretched);
	f.setStyleHint(QFont::SansSerif);
	// Barlow's default figures are tabular; OpenType feature control needs Qt 6.7+.
	return f;
}

QColor readableOn(const QColor &bg)
{
	const double l = 0.2126 * bg.redF() + 0.7152 * bg.greenF() + 0.0722 * bg.blueF();
	return l > 0.6 ? QColor(color::accentOn) : QColor(Qt::white);
}

QString dockStyleSheet()
{
	// Kept small and scoped by object name so OBS themes still style everything else.
	QString s = QStringLiteral(R"(
QWidget#rpDock { background: @bg; }
QWidget#rpDock QLabel { color: @text; }
QLabel[muted="true"] { color: @textMuted; }
QFrame#teamCard { background: @surface; border: 1px solid @borderSubtle; border-radius: @radiusCardpx; }
QWidget#rpDock QPushButton { border-radius: @radiuspx; border: 1px solid @border; background: #2a2d37; color: @text; padding: 0 6px; }
QWidget#rpDock QPushButton:hover { background: #31343f; }
QWidget#rpDock QPushButton:pressed { background: #23262f; }
QWidget#rpDock QPushButton:disabled { color: rgba(230,233,239,0.4); background: rgba(42,45,55,0.4); border-color: rgba(59,64,80,0.4); }
QWidget#rpDock QPushButton#primary { font-size: 26px; font-weight: 800; border: none; }
QWidget#rpDock QPushButton#accent, QWidget#rpDock QPushButton#serve:checked { background: @accent; color: @accentOn; border: none; font-weight: 700; }
QWidget#rpDock QPushButton#danger { color: @dangerText; border-color: @dangerBorder; }
QWidget#rpDock QPushButton#addSource { background: @accent; color: @accentOn; border: none; font-size: 15px; font-weight: 800; }
QWidget#rpDock QPushButton#switchDue { border: 2px solid @accent; }
QWidget#rpDock QPushButton#onAir { font-weight: 800; }
QWidget#rpDock QPushButton#onAir:checked { background: @onAir; border: none; color: white; }
QWidget#rpDock QPushButton#toggleRow { text-align: left; padding-left: 8px; }
QWidget#rpDock QPushButton#toggleRow:checked { background: @toggleOnBg; border-color: @toggleOnBorder; }
QWidget#rpDock QPushButton#preset:checked { background: @accent; color: @accentOn; border: none; }
QLabel#banner { background: @accent; color: @accentOn; font-size: 11px; font-weight: 800; border-radius: @radiuspx; padding: 0 8px; }
QLabel#banner[empty="true"] { background: transparent; }
QWidget#rpDock QLabel#points { font-family: "@scoreFamily"; font-size: 50px; font-weight: 800; }
QWidget#rpDock QLabel#teamName { font-family: "@scoreFamily"; font-size: 18px; font-weight: 700; }
QLabel#serverError { background: #5a2226; color: white; font-size: 11px; padding: 2px 8px; }
QWidget#rpDock QLabel#queueNumber { color: @textMuted; font-weight: 700; }
QWidget#rpDock QListWidget#queueList { background: transparent; border: none; outline: none; }
QWidget#rpDock QListWidget#queueList::item, QWidget#rpDock QListWidget#queueList::item:selected,
QWidget#rpDock QListWidget#queueList::item:hover { background: transparent; border: none; padding: 0; }
QLabel#tagNow { background: @onAir; color: white; font-size: 10px; font-weight: 800; padding: 1px 6px; border-radius: 3px; }
QLabel#tagNext { background: @accent; color: @accentOn; font-size: 10px; font-weight: 800; padding: 1px 6px; border-radius: 3px; }
QLabel#tagLater { background: @border; color: @text; font-size: 10px; font-weight: 800; padding: 1px 6px; border-radius: 3px; }
QToolButton#tab { min-height: @tabpx; border: none; border-bottom: 2px solid transparent; color: @textMuted; padding: 0 8px; background: transparent; }
QToolButton#tab:checked { color: white; border-bottom: 2px solid @accent; }
)");
	loadFonts();
	s.replace(QLatin1String("@scoreFamily"), g_family.isEmpty() ? QStringLiteral("Bahnschrift Condensed") : g_family);
	// Longest names first so "@textMuted" isn't clobbered by "@text".
	const std::pair<const char *, QString> tokens[] = {
		{"@toggleOnBorder", color::toggleOnBorder}, {"@toggleOnBg", color::toggleOnBg},
		{"@borderSubtle", color::borderSubtle},     {"@dangerBorder", color::dangerBorder},
		{"@btnPrimary", QString::number(size::buttonPrimary)},
		{"@radiusCard", QString::number(size::radiusCard)},
		{"@dangerText", color::dangerText},         {"@textMuted", color::textMuted},
		{"@accentOn", color::accentOn},             {"@surface", color::surface},
		{"@border", color::border},                 {"@accent", color::accent},
		{"@radius", QString::number(size::radius)}, {"@onAir", color::onAir},
		{"@text", color::text},                     {"@btn", QString::number(size::buttonStandard)},
		{"@tab", QString::number(size::tab)},       {"@bg", color::bg},
	};
	for (const auto &t : tokens)
		s.replace(QLatin1String(t.first), t.second);
	return s;
}

namespace {
class WheelGuard : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override
	{
		if (ev->type() == QEvent::Wheel) {
			auto *w = qobject_cast<QWidget *>(obj);
			// Sliders (scoreboard size) never take the wheel, even when focused: click or drag only.
			if (w && (!w->hasFocus() || qobject_cast<QAbstractSlider *>(w))) {
				ev->ignore(); // not accepted: Qt passes it on to the parent (scroll area)
				return true;  // and the box itself never sees it
			}
		}
		return QObject::eventFilter(obj, ev);
	}
};
} // namespace

void guardWheel(QWidget *root)
{
	auto *guard = new WheelGuard(root);
	auto protect = [guard](QWidget *w) {
		w->setFocusPolicy(Qt::StrongFocus); // click or Tab gives focus; the wheel no longer does
		w->installEventFilter(guard);
	};
	for (QAbstractSpinBox *w : root->findChildren<QAbstractSpinBox *>())
		protect(w);
	for (QComboBox *w : root->findChildren<QComboBox *>())
		protect(w);
	for (QAbstractSlider *w : root->findChildren<QAbstractSlider *>())
		if (!qobject_cast<QScrollBar *>(w)) // scrollbars keep scrolling with the wheel
			protect(w);
}

void fixButtonHeights(QWidget *root)
{
	for (QPushButton *b : root->findChildren<QPushButton *>()) {
		if (b->minimumHeight() == b->maximumHeight())
			continue; // already fixed (e.g. the undo button)
		b->setFixedHeight(std::max(b->minimumHeight(), int(size::buttonStandard)));
	}
}

void fitScrollWidth(QScrollArea *scroll)
{
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto fit = [scroll] {
		QWidget *content = scroll->widget();
		if (!content)
			return;
		const int need = content->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width() +
				 2 * scroll->frameWidth();
		scroll->setMinimumWidth(need);
		QWidget *win = scroll->window();
		const int winNeed = win->minimumSizeHint().width();
		if (win->width() < winNeed)
			win->resize(winNeed, win->height());
	};
	fit();                                    // first estimate: the dialog opens wide enough
	QTimer::singleShot(0, scroll, fit);       // again once styles and fonts are applied
}

void uniformButtonHeights(QWidget *root, int px)
{
	for (QPushButton *b : root->findChildren<QPushButton *>()) {
		if (!b->property("rpKeepHeight").toBool())
			b->setFixedHeight(px);
	}
}

} // namespace rp::ui
