#include "score_dock.hpp"

#include "model/log_export.hpp"
#include "model/qr.hpp"
#include "obs/controller.hpp"
#include "obs/scoreboard_source.hpp"
#include "obs/strings.hpp"
#include "persist/file_io.hpp"
#include "about_dialog.hpp"
#include "queue_dialog.hpp"
#include "setup_dialog.hpp"
#include "style.hpp"
#include "team_card.hpp"
#include "widgets.hpp"

#include <obs-frontend-api.h>

#include <QAccessible>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QSpinBox>
#include <QClipboard>
#include <QComboBox>
#include <QFileDialog>
#include <QFontMetrics>
#include <QRegularExpression>
#include <QDate>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QPainter>
#include <QLabel>
#include <QAbstractItemModel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSlider>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <thread>

namespace rp::ui {

namespace {

constexpr int kPageScore = 0, kPageQueue = 1, kPageGraphics = 2, kPageLog = 3, kPageWide = 4;

QLabel *mutedLabel(const QString &text, int px, QWidget *parent)
{
	auto *l = new QLabel(text, parent);
	l->setProperty("muted", true);
	QFont f = l->font();
	f.setPixelSize(px);
	l->setFont(f);
	return l;
}

QWidget *scrollable(QWidget *content)
{
	auto *sa = new QScrollArea();
	sa->setWidgetResizable(true);
	sa->setFrameShape(QFrame::NoFrame);
	sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	sa->setWidget(content);
	return sa;
}

QString teamName(const MatchRecord &m, TeamId t)
{
	const std::string &n = m.teams[t].name;
	return QString::fromStdString(n.empty() ? str(t) : n);
}

QString historyText(const MatchState &s)
{
	if (s.history.empty())
		return T("Score.NoSets");
	QStringList parts;
	for (int i = 0; i < static_cast<int>(s.history.size()); ++i)
		parts << T("Score.SetHistoryItem").arg(i + 1).arg(s.history[i].a).arg(s.history[i].b);
	return parts.join(QStringLiteral(" · "));
}

QString logColor(LogKind k)
{
	switch (k) {
	case LogKind::Point: return color::logPoint;
	case LogKind::Set:
	case LogKind::Match:
	case LogKind::Load: return color::logSet;
	case LogKind::Timeout: return color::logTimeout;
	case LogKind::Fix: return color::logFix;
	case LogKind::Undo: return color::logUndo;
	}
	return color::logUndo;
}

const struct {
	const char *key;
	const char *label;
} kToggles[] = {
	{"scoreboard", "Graphics.Scoreboard"},   {"setScores", "Graphics.SetScores"},
	{"fullScoreboard", "Graphics.FullScoreboard"}, {"autoBanner", "Graphics.AutoBanner"},
	{"timeoutTag", "Graphics.TimeoutTag"},   {"eventLogos", "Graphics.EventLogos"},
	{"rotateLogos", "Graphics.RotateLogos"}, {"logoCard", "Graphics.LogoCard"},
	{"serverTag", "Graphics.ServerTag"},
};

// Black-on-white with a 4-module quiet zone, as phone cameras expect.
QPixmap qrPixmap(const QrMatrix &qr)
{
	if (qr.size == 0)
		return {};
	const int quiet = 4, px = std::max(3, 160 / (qr.size + 2 * quiet));
	const int side = (qr.size + 2 * quiet) * px;
	QImage img(side, side, QImage::Format_RGB32);
	img.fill(Qt::white);
	QPainter p(&img);
	p.setPen(Qt::NoPen);
	p.setBrush(Qt::black);
	for (int y = 0; y < qr.size; ++y)
		for (int x = 0; x < qr.size; ++x)
			if (qr.dark(x, y))
				p.drawRect((x + quiet) * px, (y + quiet) * px, px, px);
	p.end();
	return QPixmap::fromImage(img);
}

const char *const kThemeIds[] = {"broadcast-dark", "broadcast-light", "team-colours",
				 "minimal-bar",    "arena-gold",      "classic-led"};

bool visValue(const Visibility &v, const QString &key)
{
	if (key == "scoreboard") return v.scoreboard;
	if (key == "setScores") return v.setScores;
	if (key == "fullScoreboard") return v.fullScoreboard;
	if (key == "autoBanner") return v.autoBanner;
	if (key == "timeoutTag") return v.timeoutTag;
	if (key == "eventLogos") return v.eventLogos;
	if (key == "rotateLogos") return v.rotateLogos;
	if (key == "logoCard") return v.logoCard;
	if (key == "serverTag") return v.serverTag;
	return false;
}

} // namespace

ScoreDock::ScoreDock(Controller *controller, QWidget *parent) : QWidget(parent), c_(controller)
{
	// Cheap shell only: OBS adds docks hidden, so the widgets are built on first show
	// (build()) and module load stays fast. Scoring, hotkeys and the server don't need them.
	setObjectName("rpDock");
	setAttribute(Qt::WA_StyledBackground);
	setMinimumWidth(size::dockWidthMin);
	if (c_)
		tab_ = c_->lastTab();
}

void ScoreDock::showEvent(QShowEvent *e)
{
	if (!built_)
		build();
	QWidget::showEvent(e);
}

void ScoreDock::build()
{
	built_ = true;
	loadFonts();
	setStyleSheet(dockStyleSheet());

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	// Tab row: Score | Queue | Graphics | Log … lock. In wide layout: ⋯ menu instead.
	auto *header = new QHBoxLayout();
	header->setContentsMargins(size::space2, 0, size::space2, 0);
	header->setSpacing(0);
	tabRow_ = new QWidget(this);
	auto *tabs = new QHBoxLayout(tabRow_);
	tabs->setContentsMargins(0, 0, 0, 0);
	tabs->setSpacing(0);
	tabGroup_ = new QButtonGroup(this);
	tabGroup_->setExclusive(true);
	const char *tabKeys[] = {"Tab.Score", "Tab.Queue", "Tab.Graphics", "Tab.Log"};
	for (int i = 0; i < 4; ++i) {
		auto *b = new QToolButton(tabRow_);
		b->setObjectName("tab");
		b->setText(T(tabKeys[i]));
		b->setCheckable(true);
		b->setFocusPolicy(Qt::TabFocus);
		tabGroup_->addButton(b, i);
		tabs->addWidget(b);
	}
	header->addWidget(tabRow_);
	header->addStretch(1);

	overflow_ = new QToolButton(this);
	overflow_->setText(QStringLiteral("⋯"));
	overflow_->setAccessibleName(T("Tab.More"));
	overflow_->setToolTip(T("Tab.More"));
	overflow_->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(overflow_);
	for (int i = 0; i < 4; ++i)
		menu->addAction(T(tabKeys[i]), this, [this, i] { selectTab(i); });
	overflow_->setMenu(menu);
	header->addWidget(overflow_);

	auto *about = new QToolButton(this);
	about->setText(QStringLiteral("ⓘ"));
	about->setAccessibleName(T("About.Button"));
	about->setToolTip(T("About.Button"));
	connect(about, &QToolButton::clicked, this, [this] { (new AboutDialog(this))->open(); });
	header->addWidget(about);

	lock_ = new QToolButton(this);
	lock_->setCheckable(true);
	lock_->setText(QStringLiteral("🔓"));
	lock_->setAccessibleName(T("Score.Lock"));
	lock_->setToolTip(T("Score.Lock"));
	header->addWidget(lock_);
	root->addLayout(header);

	serverError_ = new QLabel(T("Server.Error"), this);
	serverError_->setObjectName("serverError");
	serverError_->hide();
	root->addWidget(serverError_);

	pages_ = new QStackedWidget(this);
	pages_->addWidget(scrollable(buildScoreTall()));
	pages_->addWidget(scrollable(buildQueue()));
	pages_->addWidget(scrollable(buildGraphics()));
	pages_->addWidget(buildLog());
	pages_->addWidget(buildScoreWide());
	root->addWidget(pages_, 1);

	footer_ = mutedLabel(T("Score.Footer"), 10, this);
	footer_->setContentsMargins(size::space3, 2, size::space3, 4);
	footer_->setWordWrap(true);
	root->addWidget(footer_);

	connect(tabGroup_, &QButtonGroup::idClicked, this, &ScoreDock::selectTab);
	connect(lock_, &QToolButton::toggled, this, [this](bool on) {
		if (c_)
			c_->setLocked(on);
	});

	if (c_) {
		connect(c_, &Controller::stateChanged, this, [this] {
			logDirty_ = true;
			refreshScore();
			refreshQueue();
			if (pages_->currentIndex() == kPageLog)
				refreshLog();
		});
		connect(c_, &Controller::graphicsChanged, this, [this] {
			refreshGraphics();
			refreshScore();
		});
		connect(c_, &Controller::dockStateChanged, this, &ScoreDock::refreshScore);
		connect(c_, &Controller::serverStatusChanged, this, [this] {
			setServerError(!c_->serverRunning() || c_->overlayLost());
			refreshGraphics();
		});
		connect(c_, &Controller::rejected, this, [this](const QString &why) { showFooter(why, true); });
		connect(c_, &Controller::exportFinished, this, [this](bool ok, const QString &msg) { showFooter(msg, !ok); });
		connect(c_, &Controller::importFinished, this, [this](bool ok, const QString &msg) { showFooter(msg, !ok); });
		connect(c_, &Controller::importReady, this, &ScoreDock::confirmImport);
		connect(c_, &Controller::saveFailed, this,
			[this](const QString &msg) { showFooter(T("Save.Error").arg(msg), true); });
		tab_ = c_->lastTab();
	}

	guardWheel(this);
	fixButtonHeights(this);
	refreshAll();
	selectTab(tab_);
	updateLayoutMode();
	if (c_)
		setServerError(!c_->serverRunning() || c_->overlayLost());
}

QSize ScoreDock::sizeHint() const
{
	return {size::dockWidthDefault, 640};
}

// ---- Score: tall layout --------------------------------------------------------------

QWidget *ScoreDock::buildScoreTall()
{
	auto *page = new QWidget();
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(size::space3, size::space3, size::space3, size::space3);
	v->setSpacing(size::space3);

	// Notification banner first (above ON AIR): SET POINT, MATCH POINT, toss, court change...
	banner_ = new QLabel(page);
	banner_->setObjectName("banner");
	banner_->setAlignment(Qt::AlignCenter);
	// Fixed height, always in the layout: when a status appears nothing below it moves.
	banner_->setFixedHeight(26);
	banner_->setProperty("empty", true);
	v->addWidget(banner_);
	auto *top = new QHBoxLayout();
	top->setSpacing(size::space2);
	onAir_ = new QPushButton(T("Score.OnAir"), page);
	onAir_->setObjectName("onAir");
	onAir_->setMinimumHeight(36);
	onAir_->setCheckable(true);
	onAir_->setToolTip(T("Score.OnAir.Tip"));
	undo_ = new QPushButton(page);
	undo_->setIcon(undoIcon(QColor(color::text), QColor(color::toggleOffDot), 22));
	undo_->setIconSize(QSize(22, 22));
	undo_->setFixedSize(36, 36);
	undo_->setAccessibleName(T("Score.Undo"));
	undo_->setToolTip(T("Score.Undo"));
	top->addWidget(onAir_, 1);
	top->addWidget(undo_);
	v->addLayout(top);

	setLabel_ = new QLabel(page);
	QFont bold = setLabel_->font();
	bold.setPixelSize(13);
	bold.setBold(true);
	setLabel_->setFont(bold);
	rulesLabel_ = mutedLabel(QString(), 11, page);
	setLabel_->setAlignment(Qt::AlignCenter);
	rulesLabel_->setAlignment(Qt::AlignCenter);
	auto *labels = new QVBoxLayout();
	labels->setSpacing(0);
	labels->addWidget(setLabel_);
	labels->addWidget(rulesLabel_);
	v->addLayout(labels);


	auto *cards = new QGridLayout();
	cards->setSpacing(size::space2);
	cardLeft_ = new TeamCard(c_, false, page);
	cardRight_ = new TeamCard(c_, false, page);
	cards->addWidget(cardLeft_, 0, 0);
	cards->addWidget(cardRight_, 0, 1);
	cards->setColumnStretch(0, 1);
	cards->setColumnStretch(1, 1);
	v->addLayout(cards);

	auto *bottom = new QHBoxLayout();
	bottom->setSpacing(size::space2);
	swap_ = new QPushButton(T("Score.SwapSides"), page);
	endSet_ = new QPushButton(T("Score.EndSet"), page);
	reset_ = new QPushButton(T("Score.ResetMatch"), page);
	reset_->setObjectName("danger");
	for (QPushButton *b : {swap_, endSet_, reset_}) {
		b->setMinimumWidth(24); // shrink with narrow docks instead of clipping the row
		b->setMinimumHeight(size::buttonStandard);
	}
	bottom->addWidget(swap_, 1);
	bottom->addWidget(endSet_, 1);
	bottom->addWidget(reset_, 1);
	v->addLayout(bottom);

	history_ = mutedLabel(QString(), 11, page);
	history_->setWordWrap(true);
	history_->setAlignment(Qt::AlignCenter);
	v->addWidget(history_);
	v->addStretch(1);

	connect(onAir_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->toggleOnAir();
	});
	connect(undo_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->apply(Action::undo());
	});
	connect(swap_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->apply(Action::swapSides());
	});
	connect(endSet_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->apply(Action::endSet());
	});
	connect(reset_, &QPushButton::clicked, this, &ScoreDock::confirmReset);

	// Tab order: tabs → ON AIR → Undo → left team → right team → bottom row.
	QWidget *order[] = {onAir_,
			    undo_,
			    cardLeft_->plusButton(),
			    cardLeft_->minusButton(),
			    cardLeft_->serveButton(),
			    cardLeft_->timeoutButton(),
			    cardRight_->plusButton(),
			    cardRight_->minusButton(),
			    cardRight_->serveButton(),
			    cardRight_->timeoutButton(),
			    swap_,
			    endSet_,
			    reset_};
	for (std::size_t i = 1; i < std::size(order); ++i)
		QWidget::setTabOrder(order[i - 1], order[i]);
	return page;
}

// ---- Score: wide layout (dock shorter than 360 px) ------------------------------------

QWidget *ScoreDock::buildScoreWide()
{
	auto *page = new QWidget();
	auto *h = new QHBoxLayout(page);
	h->setContentsMargins(size::space3, size::space2, size::space3, size::space2);
	h->setSpacing(size::space3);

	wideLeft_ = new TeamCard(c_, true, page);
	wideRight_ = new TeamCard(c_, true, page);

	auto *centre = new QWidget(page);
	centre->setFixedWidth(size::wideCentre);
	auto *cv = new QVBoxLayout(centre);
	cv->setContentsMargins(0, 0, 0, 0);
	cv->setSpacing(size::space1);
	wideSetLabel_ = new QLabel(centre);
	QFont bold = wideSetLabel_->font();
	bold.setPixelSize(13);
	bold.setBold(true);
	wideSetLabel_->setFont(bold);
	wideSetLabel_->setAlignment(Qt::AlignCenter);
	cv->addWidget(wideSetLabel_);
	wideBanner_ = new QLabel(centre);
	wideBanner_->setObjectName("banner");
	wideBanner_->setAlignment(Qt::AlignCenter);
	wideBanner_->setWordWrap(true);
	wideBanner_->setFixedHeight(34); // two lines in the 190 px column
	wideBanner_->setProperty("empty", true);
	cv->addWidget(wideBanner_);
	wideOnAir_ = new QPushButton(T("Score.OnAir"), centre);
	wideOnAir_->setObjectName("onAir");
	wideOnAir_->setMinimumHeight(36);
	wideOnAir_->setCheckable(true);
	cv->addWidget(wideOnAir_);
	auto *row = new QHBoxLayout();
	row->setSpacing(size::space1);
	wideUndo_ = new QPushButton(centre);
	wideUndo_->setIcon(undoIcon(QColor(color::text), QColor(color::toggleOffDot), 20));
	wideUndo_->setIconSize(QSize(20, 20));
	wideUndo_->setAccessibleName(T("Score.Undo"));
	wideUndo_->setToolTip(T("Score.Undo"));
	wideSwap_ = new QPushButton(T("Score.SwapSides"), centre);
	row->addWidget(wideUndo_);
	row->addWidget(wideSwap_, 1);
	cv->addLayout(row);
	auto *sizeRow = new QHBoxLayout();
	sizeRow->setSpacing(size::space1);
	auto *minus = new QPushButton(QStringLiteral("−"), centre);
	minus->setFixedWidth(32);
	minus->setAccessibleName(T("Hotkey.ScaleDown"));
	auto *plus = new QPushButton(QStringLiteral("+"), centre);
	plus->setFixedWidth(32);
	plus->setAccessibleName(T("Hotkey.ScaleUp"));
	wideSize_ = new QSlider(Qt::Horizontal, centre);
	wideSize_->setRange(50, 150);
	wideSize_->setSingleStep(5);
	wideSize_->setPageStep(10);
	wideSize_->setAccessibleName(T("Graphics.Size"));
	wideSizeLabel_ = mutedLabel(QStringLiteral("100%"), 11, centre);
	sizeRow->addWidget(minus);
	sizeRow->addWidget(wideSize_, 1);
	sizeRow->addWidget(plus);
	sizeRow->addWidget(wideSizeLabel_);
	cv->addLayout(sizeRow);
	wideNext_ = new QPushButton(centre);
	cv->addWidget(wideNext_);
	cv->addStretch(1);

	h->addWidget(wideLeft_, 1);
	h->addWidget(centre);
	h->addWidget(wideRight_, 1);

	connect(wideOnAir_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->toggleOnAir();
	});
	connect(wideUndo_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->apply(Action::undo());
	});
	connect(wideSwap_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->apply(Action::swapSides());
	});
	connect(minus, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->stepScale(-10);
	});
	connect(plus, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->stepScale(10);
	});
	connect(wideSize_, &QSlider::valueChanged, this, [this](int v) {
		if (c_)
			c_->setScale(v / 100.0);
	});
	connect(wideNext_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->loadNextMatch();
	});
	return page;
}

// ---- Queue tab -----------------------------------------------------------------------

QWidget *ScoreDock::buildQueue()
{
	auto *page = new QWidget();
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(size::space3, size::space3, size::space3, size::space3);
	v->setSpacing(size::space3);

	// Drag a match up or down to change the order (applies right away; the NOW match stays put).
	queueList_ = new QListWidget(page);
	queueList_->setDragDropMode(QAbstractItemView::InternalMove);
	queueList_->setDefaultDropAction(Qt::MoveAction);
	queueList_->setSelectionMode(QAbstractItemView::SingleSelection);
	queueList_->setFrameShape(QFrame::NoFrame);
	queueList_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	queueList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	queueList_->setSpacing(size::space1);
	queueList_->setFocusPolicy(Qt::NoFocus);
	queueList_->setObjectName("queueList");
	queueList_->setToolTip(T("Queue.DragTip"));
	queueList_->setAccessibleName(T("Tab.Queue"));
	v->addWidget(queueList_);
	connect(queueList_->model(), &QAbstractItemModel::rowsMoved, this, [this] {
		// Called inside the drop: read the new order, apply it once the view has finished.
		QStringList order;
		for (int i = 0; i < queueList_->count(); ++i)
			order << queueList_->item(i)->data(Qt::UserRole).toString();
		QTimer::singleShot(0, this, [this, order] { reorderQueue(order); });
	});

	queueEmpty_ = mutedLabel(T("Queue.Empty"), 12, page);
	v->addWidget(queueEmpty_);

	loadNext_ = new QPushButton(T("Queue.LoadNext"), page);
	loadNext_->setObjectName("accent");
	loadNext_->setMinimumHeight(36);
	v->addWidget(loadNext_);

	auto *row = new QHBoxLayout();
	row->setSpacing(size::space2);
	auto *add = new QPushButton(T("Queue.AddMatch"), page);
	auto *edit = new QPushButton(T("Queue.EditQueue"), page);
	row->addWidget(add, 1);
	row->addWidget(edit, 1);
	v->addLayout(row);
	auto *setup = new QPushButton(T("Queue.Setup"), page);
	v->addWidget(setup);
	// Whole event in one file: backup, or move a tournament to another PC.
	auto *transfer = new QHBoxLayout();
	transfer->setSpacing(size::space2);
	auto *exportBtn = new QPushButton(T("Transfer.Export"), page);
	auto *importBtn = new QPushButton(T("Transfer.Import"), page);
	exportBtn->setToolTip(T("Transfer.Export.Tip"));
	importBtn->setToolTip(T("Transfer.Import.Tip"));
	for (QPushButton *b : {exportBtn, importBtn}) {
		b->setMinimumWidth(24);
		transfer->addWidget(b, 1);
	}
	v->addLayout(transfer);
	v->addStretch(1);
	connect(exportBtn, &QPushButton::clicked, this, &ScoreDock::exportEvent);
	connect(importBtn, &QPushButton::clicked, this, &ScoreDock::importEvent);

	connect(loadNext_, &QPushButton::clicked, this, [this] {
		if (c_)
			c_->loadNextMatch();
	});
	connect(add, &QPushButton::clicked, this, [this] {
		if (!c_)
			return;
		c_->editEvent([](Event &e) {
			int n = static_cast<int>(e.matches.size()) + 1;
			std::string id;
			do {
				id = "m" + std::to_string(n++);
			} while (e.findMatch(id));
			MatchRecord m;
			m.id = id;
			m.rules = e.defaultRules ? *e.defaultRules : indoorRules();
			m.status = MatchStatus::Draft;
			e.matches.push_back(m);
		});
	});
	connect(edit, &QPushButton::clicked, this, &ScoreDock::openQueueDialog);
	connect(setup, &QPushButton::clicked, this, &ScoreDock::openSetupDialog);
	return page;
}

// ---- Graphics tab --------------------------------------------------------------------

QWidget *ScoreDock::buildGraphics()
{
	auto *page = new QWidget();
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(size::space3, size::space3, size::space3, size::space3);
	v->setSpacing(size::space3);

	v->addWidget(new QLabel(T("Graphics.Theme"), page));
	theme_ = new QComboBox(page);
	for (const char *id : kThemeIds)
		theme_->addItem(T((std::string("Theme.") + id).c_str()), QString::fromLatin1(id));
	theme_->setAccessibleName(T("Graphics.Theme"));
	v->addWidget(theme_);

	v->addWidget(new QLabel(T("Graphics.View"), page));
	view_ = new QComboBox(page);
	view_->addItem(T("Graphics.View.Side"), QStringLiteral("side"));
	view_->addItem(T("Graphics.View.Endline"), QStringLiteral("endline"));
	view_->setAccessibleName(T("Graphics.View"));
	v->addWidget(view_);

	auto *sizeHead = new QHBoxLayout();
	sizeHead->addWidget(new QLabel(T("Graphics.Size"), page), 1);
	sizeLabel_ = new QLabel(QStringLiteral("100%"), page);
	sizeHead->addWidget(sizeLabel_);
	v->addLayout(sizeHead);
	size_ = new QSlider(Qt::Horizontal, page);
	size_->setRange(50, 150);
	size_->setSingleStep(5);
	size_->setPageStep(10);
	size_->setTickInterval(10);
	size_->setAccessibleName(T("Graphics.Size"));
	v->addWidget(size_);
	auto *presets = new QHBoxLayout();
	presets->setSpacing(size::space2);
	const std::pair<const char *, int> presetDefs[] = {{"S", 80}, {"M", 100}, {"L", 120}, {"XL", 140}};
	for (const auto &p : presetDefs) {
		auto *b = new QPushButton(QString::fromLatin1(p.first), page);
		b->setObjectName("preset");
		b->setCheckable(true);
		b->setProperty("percent", p.second);
		b->setAccessibleName(QStringLiteral("%1 %2%").arg(T("Graphics.Size")).arg(p.second));
		presets->addWidget(b, 1);
		sizePresets_ << b;
		connect(b, &QPushButton::clicked, this, [this, pct = p.second] {
			if (c_)
				c_->setScale(pct / 100.0);
		});
	}
	v->addLayout(presets);
	auto *note = mutedLabel(T("Graphics.Size.Note"), 11, page);
	note->setWordWrap(true);
	v->addWidget(note);

	// Event logo size: its own slider, independent of the scoreboard size.
	auto *logoHead = new QHBoxLayout();
	logoHead->addWidget(new QLabel(T("Graphics.LogoSize"), page), 1);
	logoSizeLabel_ = new QLabel(QStringLiteral("100%"), page);
	logoHead->addWidget(logoSizeLabel_);
	v->addLayout(logoHead);
	logoSize_ = new QSlider(Qt::Horizontal, page);
	logoSize_->setRange(50, 200);
	logoSize_->setSingleStep(5);
	logoSize_->setPageStep(10);
	logoSize_->setAccessibleName(T("Graphics.LogoSize"));
	logoSize_->setToolTip(T("Graphics.LogoSize.Tip"));
	v->addWidget(logoSize_);
	connect(logoSize_, &QSlider::valueChanged, this, [this](int val) {
		logoSizeLabel_->setText(QStringLiteral("%1%").arg(val));
		if (c_)
			c_->setLogoScale(val / 100.0);
	});


	auto *addSource = new QPushButton(T("Graphics.AddSource"), page);
	addSource->setObjectName("addSource"); // accent colours + larger text (dock style sheet)
	addSource->setToolTip(T("Graphics.AddSource.Tip"));
	// Main action of the tab: taller. Height set in code (fixButtonHeights keeps a minimum height
	// set here); layouts ignore style-sheet heights.
	addSource->setMinimumHeight(size::buttonLarge);
	v->addWidget(addSource);
	connect(addSource, &QPushButton::clicked, this, [this] {
		if (!c_)
			return;
		QString error;
		const QString name = addScoreboardToCurrentScene(c_->serverPort(), &error);
		if (name.isEmpty())
			showFooter(T("Graphics.SourceFailed").arg(error), true);
		else
			showFooter(T("Graphics.SourceAdded").arg(name), false);
	});

	auto *copyUrl = new QPushButton(T("Graphics.CopyUrl"), page);
	copyUrl->setToolTip(T("Graphics.CopyUrl.Tip"));
	v->addWidget(copyUrl);
	connect(copyUrl, &QPushButton::clicked, this, [this] {
		if (!c_)
			return;
		const QString url = c_->overlayUrl(QString::fromStdString(c_->session().event().settings.view));
		QApplication::clipboard()->setText(url);
		showFooter(T("Graphics.UrlCopied").arg(url), false);
	});

	for (const auto &t : kToggles) {
		auto *b = new QPushButton(page);
		b->setObjectName("toggleRow");
		b->setCheckable(true);
		auto *bl = new QHBoxLayout(b);
		bl->setContentsMargins(size::space3, 0, size::space3, 0);
		auto *dot = new QLabel(b);
		dot->setObjectName("dot");
		auto *name = new QLabel(T(t.label), b);
		auto *state = new QLabel(b);
		state->setObjectName("state");
		state->setProperty("muted", true);
		for (QLabel *l : {dot, name, state})
			l->setAttribute(Qt::WA_TransparentForMouseEvents);
		bl->addWidget(dot);
		bl->addWidget(name, 1);
		bl->addWidget(state);
		b->setAccessibleName(T(t.label));
		v->addWidget(b);
		const QString key = QString::fromLatin1(t.key);
		toggles_ << qMakePair(key, b);
		connect(b, &QPushButton::toggled, this, [this, key](bool on) {
			if (c_)
				c_->setVisible(key, on);
		});
	}
	// Server tag auto-hide: off = the tag stays up while that player serves.
	auto *autoRow = new QHBoxLayout();
	autoRow->setContentsMargins(size::space3, 0, 0, 0);
	serverAutoHide_ = new QCheckBox(T("Graphics.ServerAutoHide"), page);
	serverAutoHide_->setToolTip(T("Graphics.ServerAutoHide.Tip"));
	serverSeconds_ = new QSpinBox(page);
	serverSeconds_->setRange(3, 30);
	serverSeconds_->setValue(5);
	serverSeconds_->setSuffix(T("Graphics.SecondsSuffix"));
	serverSeconds_->setAccessibleName(T("Graphics.ServerAutoHide"));
	autoRow->addWidget(serverAutoHide_, 1);
	autoRow->addWidget(serverSeconds_);
	v->addLayout(autoRow);
	auto applyAutoHide = [this] {
		if (c_)
			c_->setServerTagSeconds(serverAutoHide_->isChecked() ? serverSeconds_->value() : 0);
	};
	connect(serverAutoHide_, &QCheckBox::toggled, this, applyAutoHide);
	connect(serverSeconds_, &QSpinBox::valueChanged, this, applyAutoHide);
	// Phone scoring goes last: setup help, address and QR code at the bottom of the tab.
	v->addSpacing(size::space3);
	// Phone scoring: step-by-step help, always visible, adapted to on / off.
	auto *phoneHead = new QLabel(T("Phone.Heading"), page);
	QFont headFont = phoneHead->font();
	headFont.setBold(true);
	phoneHead->setFont(headFont);
	v->addWidget(phoneHead);
	phoneSteps_ = new QLabel(page);
	phoneSteps_->setWordWrap(true);
	phoneSteps_->setTextFormat(Qt::RichText);
	phoneSteps_->setProperty("muted", true);
	v->addWidget(phoneSteps_);
	phoneSetup_ = new QPushButton(T("Phone.Settings"), page);
	phoneSetup_->setToolTip(T("Phone.Settings.Tip"));
	v->addWidget(phoneSetup_);
	connect(phoneSetup_, &QPushButton::clicked, this, &ScoreDock::openSetupDialog);

	phoneInfo_ = new QLabel(page);
	phoneInfo_->setWordWrap(true);
	phoneInfo_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	phoneInfo_->hide();
	v->addWidget(phoneInfo_);
	// The PIN is hidden (the dock may be visible on a capture); Show PIN reveals it for 10 s.
	showPin_ = new QPushButton(T("Phone.ShowPin"), page);
	showPin_->setCheckable(true);
	showPin_->setToolTip(T("Phone.ShowPin.Tip"));
	showPin_->hide();
	v->addWidget(showPin_);
	pinTimer_ = new QTimer(this);
	pinTimer_->setSingleShot(true);
	pinTimer_->setInterval(10000);
	connect(pinTimer_, &QTimer::timeout, this, [this] {
		showPin_->setChecked(false);
		refreshGraphics();
	});
	connect(showPin_, &QPushButton::toggled, this, [this](bool on) {
		if (on)
			pinTimer_->start();
		else
			pinTimer_->stop();
		refreshGraphics();
	});
	phoneQr_ = new QLabel(page);
	phoneQr_->setAlignment(Qt::AlignCenter);
	phoneQr_->setAccessibleName(T("Graphics.PhoneQr"));
	phoneQr_->hide();
	v->addWidget(phoneQr_);
	v->addStretch(1);

	connect(theme_, &QComboBox::currentIndexChanged, this, [this](int i) {
		if (c_)
			c_->setTheme(theme_->itemData(i).toString());
	});
	connect(view_, &QComboBox::currentIndexChanged, this, [this](int i) {
		if (c_)
			c_->setView(view_->itemData(i).toString());
	});
	connect(size_, &QSlider::valueChanged, this, [this](int val) {
		if (c_)
			c_->setScale(val / 100.0);
	});
	return page;
}

// ---- Log tab -------------------------------------------------------------------------

QWidget *ScoreDock::buildLog()
{
	auto *page = new QWidget();
	auto *v = new QVBoxLayout(page);
	v->setContentsMargins(size::space3, size::space3, size::space3, size::space3);
	v->setSpacing(size::space2);

	auto *head = new QHBoxLayout();
	auto *title = new QLabel(T("Log.Title"), page);
	QFont b = title->font();
	b.setBold(true);
	title->setFont(b);
	head->addWidget(title);
	logCount_ = mutedLabel(QString(), 11, page);
	head->addWidget(logCount_);
	head->addStretch(1);
	head->addWidget(mutedLabel(T("Log.Sub"), 10, page));
	v->addLayout(head);

	log_ = new QTreeWidget(page);
	log_->setColumnCount(3);
	log_->setHeaderHidden(true);
	log_->setRootIsDecorated(false);
	log_->setUniformRowHeights(true);
	log_->setSelectionMode(QAbstractItemView::NoSelection);
	log_->setFocusPolicy(Qt::NoFocus);
	log_->header()->setStretchLastSection(false);
	log_->header()->setSectionResizeMode(0, QHeaderView::Fixed);
	log_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
	log_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
	log_->setColumnWidth(0, 64);
	log_->setTextElideMode(Qt::ElideRight);
	log_->setAccessibleName(T("Log.Title"));
	v->addWidget(log_, 1);

	logEmpty_ = mutedLabel(T("Log.Empty"), 12, page);
	v->addWidget(logEmpty_);

	auto *row = new QHBoxLayout();
	row->setSpacing(size::space2);
	auto *csv = new QPushButton(T("Log.ExportCsv"), page);
	auto *chapters = new QPushButton(T("Log.CopyChapters"), page);
	row->addWidget(csv, 1);
	row->addWidget(chapters, 1);
	v->addLayout(row);

	connect(csv, &QPushButton::clicked, this, &ScoreDock::exportCsv);
	connect(chapters, &QPushButton::clicked, this, &ScoreDock::copyChapters);
	return page;
}

// ---- Behaviour -----------------------------------------------------------------------

void ScoreDock::selectTab(int tab)
{
	tab_ = std::clamp(tab, 0, 3);
	if (!built_)
		return;
	if (auto *b = tabGroup_->button(tab_))
		b->setChecked(true);
	if (c_)
		c_->setLastTab(tab_);
	pages_->setCurrentIndex(tab_ == 0 && wide_ ? kPageWide : tab_);
	if (tab_ == kPageLog && logDirty_)
		refreshLog();
}

void ScoreDock::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	updateLayoutMode();
}

void ScoreDock::updateLayoutMode()
{
	if (!built_)
		return;
	const bool wide = height() > 0 && height() < size::tallLayoutMinHeight;
	if (wide == wide_ && pages_->currentIndex() != -1) {
		tabRow_->setVisible(!wide_);
		overflow_->setVisible(wide_);
		return;
	}
	wide_ = wide;
	tabRow_->setVisible(!wide_);
	overflow_->setVisible(wide_);
	footer_->setVisible(!wide_);
	selectTab(tab_);
}

void ScoreDock::refreshAll()
{
	refreshScore();
	refreshQueue();
	refreshGraphics();
	logDirty_ = true;
}

QString ScoreDock::statusText() const
{
	const MatchState &s = c_->state();
	const MatchRecord &m = c_->session().currentMatch();
	if (s.finished && s.status.team)
		return T("Status.MatchWon").arg(teamName(m, *s.status.team).toUpper());
	if (s.tossNeeded)
		return T("Status.Toss");
	if (c_->technicalTimeoutActive())
		return T("Status.TechnicalTimeout");
	if (s.switchDue)
		return T("Status.CourtChange");
	if (s.status.team && s.status.kind == StatusKind::MatchPoint)
		return T("Status.MatchPoint").arg(teamName(m, *s.status.team).toUpper());
	if (s.status.team && s.status.kind == StatusKind::SetPoint)
		return T("Status.SetPoint").arg(teamName(m, *s.status.team).toUpper());
	return {};
}

void ScoreDock::refreshScore()
{
	if (!built_)
		return;
	if (!c_)
		return;
	const MatchState &s = c_->state();
	const MatchRecord &m = c_->session().currentMatch();
	const Rules &r = c_->info().rules;
	const bool locked = c_->locked();

	const QString setText = s.finished ? T("Score.MatchComplete") : T("Score.SetLabel").arg(s.set).arg(s.sets.a).arg(s.sets.b);
	setLabel_->setText(setText);
	wideSetLabel_->setText(setText);
	QString round = QString::fromStdString(m.round);
	if (round.isEmpty())
		round = T(r.preset == Preset::Beach ? "Rules.Beach" : r.preset == Preset::Indoor ? "Rules.Indoor" : "Rules.Custom");
	rulesLabel_->setText((r.winBy2 ? T("Score.RulesLine") : T("Score.RulesLineNoWinBy2")).arg(round).arg(r.targetFor(s.set)));

	const QString banner = statusText();
	for (QLabel *b : {banner_, wideBanner_}) {
		b->setText(banner);
		b->setToolTip(banner); // full text if a very narrow dock clips it
		const bool empty = banner.isEmpty();
		if (b->property("empty").toBool() != empty) {
			b->setProperty("empty", empty);
			b->style()->unpolish(b);
			b->style()->polish(b);
		}
	}
	if (banner != lastBanner_) {
		lastBanner_ = banner;
		if (!banner.isEmpty()) {
			banner_->setAccessibleName(banner);
			// NameChanged, not Alert: on Windows Qt plays the system "ding" for every Alert
			// event, which was heard on stream at set point / set won / match finished.
			QAccessibleEvent ev(banner_, QAccessible::NameChanged);
			QAccessible::updateAccessibility(&ev);
		}
	}

	const TeamId left = s.leftTeam, right = other(left);
	cardLeft_->refresh(left, m.teams[left], s, r, locked);
	cardRight_->refresh(right, m.teams[right], s, r, locked);
	wideLeft_->refresh(left, m.teams[left], s, r, locked);
	wideRight_->refresh(right, m.teams[right], s, r, locked);

	const Visibility &vis = c_->visibility();
	for (QPushButton *b : {onAir_, wideOnAir_}) {
		b->setChecked(vis.onAir);
		b->setText(vis.onAir ? T("Score.OnAir") : T("Score.OffAir"));
	}

	const bool canUndo = c_->session().engine().canUndo();
	for (QPushButton *b : {undo_, wideUndo_})
		b->setEnabled(!locked && canUndo);

	for (QPushButton *b : {swap_, wideSwap_}) {
		const QString name = s.switchDue ? QStringLiteral("switchDue") : QString();
		if (b->objectName() != name) {
			b->setObjectName(name);
			b->style()->unpolish(b);
			b->style()->polish(b);
		}
		b->setEnabled(!locked);
		b->setToolTip(locked ? T("Score.Locked.Tip") : s.switchDue ? T("Score.SwapDue.Tip") : QString());
	}
	const bool tie = s.points.a == s.points.b;
	endSet_->setEnabled(!locked && !s.finished && !tie);
	endSet_->setToolTip(locked ? T("Score.Locked.Tip") : tie ? T("Score.EndSet.TieTip") : QString());
	reset_->setEnabled(!locked);
	history_->setText(historyText(s));

	lock_->blockSignals(true);
	lock_->setChecked(locked);
	lock_->blockSignals(false);
	lock_->setText(locked ? QStringLiteral("🔒") : QStringLiteral("🔓"));
	lock_->setAccessibleName(locked ? T("Score.Unlock") : T("Score.Lock"));
	lock_->setToolTip(lock_->accessibleName());

	const MatchRecord *next = c_->session().event().nextMatch();
	wideNext_->setText(next ? T("Score.Next").arg(T("Queue.Vs").arg(teamName(*next, TeamId::A), teamName(*next, TeamId::B)))
				: T("Score.NoNext"));
	wideNext_->setEnabled(next != nullptr && !locked);
}

void ScoreDock::refreshQueue()
{
	if (!built_)
		return;
	if (!c_)
		return;
	const Event &e = c_->session().event();
	const MatchRecord *next = e.nextMatch();
	// Points don't change the queue: rebuild the rows only when something they show changed.
	{
		QString sig = QString::fromStdString(e.currentMatchId) + QLatin1Char('|') +
			      (next ? QString::fromStdString(next->id) : QString()) + (c_->locked() ? "|L" : "|U");
		for (const MatchRecord &m : e.matches)
			sig += QStringLiteral("|%1/%2/%3/%4/%5/%6")
				       .arg(QString::fromStdString(m.id), QString::number(static_cast<int>(m.status)),
					    QString::fromStdString(m.teams.a.name), QString::fromStdString(m.teams.b.name),
					    QString::fromStdString(m.round), QString::fromStdString(m.time));
		if (sig == queueSignature_)
			return;
		queueSignature_ = sig;
	}
	queueList_->clear(); // also deletes the row widgets
	int number = 0;
	for (const MatchRecord &m : e.matches) {
		auto *row = new QFrame();
		row->setObjectName("teamCard");
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(size::space3, size::space2, size::space3, size::space2);
		h->setSpacing(size::space3);
		// Drag handle (none on the NOW match or while locked: those rows can't be dragged).
		const bool draggable = m.id != e.currentMatchId && !c_->locked();
		auto *grip = new QLabel(row);
		grip->setPixmap(gripPixmap(QColor(QLatin1String(color::textMuted)), 14, draggable));
		grip->setToolTip(draggable ? T("Queue.DragTip") : QString());
		if (draggable)
			row->setCursor(Qt::OpenHandCursor);
		h->addWidget(grip);
		h->setSpacing(size::space2);
		// Match number: same order and numbering as the Edit queue window (#1, #2, ...).
		auto *num = new QLabel(QStringLiteral("#%1").arg(++number), row);
		num->setObjectName("queueNumber");
		num->setMinimumWidth(QFontMetrics(num->font()).horizontalAdvance(QStringLiteral("#88")));
		h->addWidget(num);
		auto *tag = new QLabel(row);
		if (m.id == e.currentMatchId) {
			tag->setText(T("Queue.Now"));
			tag->setObjectName("tagNow");
		} else if (next && m.id == next->id) {
			tag->setText(T("Queue.Next"));
			tag->setObjectName("tagNext");
		} else {
			tag->setText(m.status == MatchStatus::Finished ? T("Queue.Done") : T("Queue.Later"));
			tag->setObjectName("tagLater");
		}
		h->addWidget(tag);
		auto *texts = new QVBoxLayout();
		texts->setSpacing(0);
		auto *vs = new ElidedLabel(row);
		vs->setFullText(T("Queue.Vs").arg(teamName(m, TeamId::A), teamName(m, TeamId::B)));
		texts->addWidget(vs);
		QStringList sub;
		if (!m.round.empty())
			sub << QString::fromStdString(m.round);
		if (!m.time.empty())
			sub << QString::fromStdString(m.time);
		if (!sub.isEmpty()) {
			auto *l = new ElidedLabel(row);
			l->setProperty("muted", true);
			l->setFullText(sub.join(QStringLiteral(" · ")));
			texts->addWidget(l);
		}
		h->addLayout(texts, 1);
		auto *item = new QListWidgetItem(queueList_);
		item->setData(Qt::UserRole, QString::fromStdString(m.id));
		if (!draggable)
			item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
		item->setSizeHint(row->sizeHint());
		queueList_->setItemWidget(item, row);
	}
	// Show every row: the tab scrolls as a whole, the list itself never does.
	int listHeight = 0;
	for (int i = 0; i < queueList_->count(); ++i)
		listHeight += queueList_->sizeHintForRow(i) + 2 * queueList_->spacing();
	queueList_->setFixedHeight(listHeight + 2);
	queueEmpty_->setVisible(next == nullptr && e.matches.size() <= 1);
	loadNext_->setEnabled(next != nullptr && !c_->locked());
}

void ScoreDock::refreshGraphics()
{
	if (!built_)
		return;
	if (!c_)
		return;
	const Settings &st = c_->session().event().settings;
	const int idx = theme_->findData(QString::fromStdString(st.theme));
	// Programmatic sync must not echo back as a user change.
	theme_->blockSignals(true);
	if (idx >= 0)
		theme_->setCurrentIndex(idx);
	theme_->blockSignals(false);
	view_->blockSignals(true);
	view_->setCurrentIndex(st.view == "endline" ? 1 : 0);
	view_->blockSignals(false);
	const int pct = static_cast<int>(std::lround(st.scale * 100));
	for (QSlider *s : {size_, wideSize_}) {
		s->blockSignals(true);
		s->setValue(pct);
		s->blockSignals(false);
	}
	sizeLabel_->setText(QStringLiteral("%1%").arg(pct));
	wideSizeLabel_->setText(QStringLiteral("%1%").arg(pct));
	{
		const int logoPct = static_cast<int>(std::lround(c_->visibility().logoScale * 100));
		logoSize_->blockSignals(true);
		logoSize_->setValue(logoPct);
		logoSize_->blockSignals(false);
		logoSizeLabel_->setText(QStringLiteral("%1%").arg(logoPct));
	}
	for (QPushButton *b : sizePresets_)
		b->setChecked(b->property("percent").toInt() == pct);

	QString phoneUrl;
	if (st.phoneScoring.enabled) {
		const QStringList urls = c_->phoneUrls();
		phoneUrl = urls.isEmpty() ? QString() : urls.front();
		const QString pinText = showPin_->isChecked() ? QString::fromStdString(st.phoneScoring.pin)
							       : QStringLiteral("\u2022\u2022\u2022\u2022"); // ••••
		QString info = phoneUrl.isEmpty() ? T("Graphics.PhoneNoLan") : T("Graphics.Phone").arg(phoneUrl, pinText);
		if (urls.size() > 1)
			info += QStringLiteral("\n") + T("Graphics.PhoneOther").arg(urls.mid(1).join(QStringLiteral("  ·  ")));
		phoneInfo_->setText(info);
	}
	phoneInfo_->setVisible(st.phoneScoring.enabled);
	showPin_->setVisible(st.phoneScoring.enabled);
	showPin_->setText(showPin_->isChecked() ? T("Phone.HidePin") : T("Phone.ShowPin"));
	{
		// Numbered steps; the first one (turning it on) only while phone scoring is off.
		QStringList steps;
		if (!st.phoneScoring.enabled)
			steps << T("Phone.Step.TurnOn");
		steps << T("Phone.Step.Firewall") << T("Phone.Step.Wifi")
		      << (st.phoneScoring.enabled ? T("Phone.Step.ScanBelow") : T("Phone.Step.Scan")) << T("Phone.Step.Pin")
		      << T("Phone.Step.Score");
		QString html = QStringLiteral("<ol style=\"margin-left:-24px\">");
		for (const QString &s : steps)
			html += QStringLiteral("<li>%1</li>").arg(s.toHtmlEscaped());
		html += QStringLiteral("</ol>");
		if (st.phoneScoring.enabled)
			html += QStringLiteral("<p>%1</p>").arg(T("Phone.Step.Trouble").toHtmlEscaped());
		phoneSteps_->setText(html);
	}
	// QR of the URL only: the PIN is never in the code, the scorer types it.
	if (phoneUrl != phoneQrUrl_) {
		phoneQrUrl_ = phoneUrl;
		phoneQr_->setPixmap(phoneUrl.isEmpty() ? QPixmap() : qrPixmap(makeQr(phoneUrl.toStdString())));
	}
	phoneQr_->setVisible(!phoneUrl.isEmpty() && !phoneQr_->pixmap().isNull());

	const Visibility &vis = c_->visibility();
	for (const auto &t : toggles_) {
		const bool on = visValue(vis, t.first);
		QPushButton *b = t.second;
		b->blockSignals(true);
		b->setChecked(on);
		b->blockSignals(false);
		if (auto *dot = b->findChild<QLabel *>("dot"))
			dot->setPixmap(dotPixmap(QColor(on ? color::toggleOnDot : color::toggleOffDot), 8));
		if (auto *state = b->findChild<QLabel *>("state"))
			state->setText(on ? T("Graphics.Shown") : T("Graphics.Hidden"));
		b->setAccessibleDescription(on ? T("Graphics.Shown") : T("Graphics.Hidden"));
	}

	const int secs = vis.serverTagSeconds;
	serverAutoHide_->blockSignals(true);
	serverSeconds_->blockSignals(true);
	serverAutoHide_->setChecked(secs > 0);
	if (secs > 0)
		serverSeconds_->setValue(secs);
	serverSeconds_->setEnabled(secs > 0);
	serverAutoHide_->setEnabled(vis.serverTag);

	serverAutoHide_->blockSignals(false);
	serverSeconds_->blockSignals(false);
}

void ScoreDock::refreshLog()
{
	if (!built_)
		return;
	if (!c_)
		return;
	logDirty_ = false;
	const auto &log = c_->session().currentMatch().log;
	logCount_->setText(T("Log.Entries").arg(log.size()));
	log_->setUpdatesEnabled(false);
	log_->clear();
	QList<QTreeWidgetItem *> items;
	items.reserve(static_cast<int>(log.size()));
	QFont mono(QStringLiteral("Consolas"));
	mono.setPixelSize(11);
	for (auto it = log.rbegin(); it != log.rend(); ++it) {
		auto *item = new QTreeWidgetItem();
		item->setText(0, QString::fromStdString(formatClock(it->t, true)));
		item->setFont(0, mono);
		item->setText(1, QString::fromStdString(it->text));
		item->setToolTip(1, QString::fromStdString(it->text));
		item->setIcon(1, QIcon(dotPixmap(QColor(logColor(it->kind)), 8)));
		item->setText(2, QString::fromStdString(it->score));
		item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
		if (it->kind == LogKind::Set || it->kind == LogKind::Match) {
			for (int col = 0; col < 3; ++col)
				item->setBackground(col, QColor(color::logSetRowBg));
		}
		if (it->undone) {
			QFont f = item->font(1);
			f.setStrikeOut(true);
			item->setFont(1, f);
			for (int col = 0; col < 3; ++col)
				item->setForeground(col, QColor(color::logUndoneText));
		}
		items << item;
	}
	log_->addTopLevelItems(items);
	log_->setUpdatesEnabled(true);
	logEmpty_->setVisible(log.empty());
	log_->setVisible(!log.empty());
}

void ScoreDock::showFooter(const QString &text, bool error)
{
	if (!built_)
		return;
	footer_->setText(text);
	footer_->setStyleSheet(error ? QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)) : QString());
	QTimer::singleShot(4000, footer_, [this, text] {
		if (footer_->text() == text) {
			footer_->setText(T("Score.Footer"));
			footer_->setStyleSheet(QString());
		}
	});
}

void ScoreDock::setServerError(bool error)
{
	if (built_)
		serverError_->setVisible(error);
}

void ScoreDock::confirmReset()
{
	if (!c_)
		return;
	QuietPrompt box(T("Confirm.Reset.Title"), T("Confirm.Reset.Text"), this);
	box.addButton(T("Dlg.Cancel")); // 1 (default): Enter never resets
	box.addButton(T("Confirm.Reset.Do"));
	if (box.exec() == 2)
		c_->apply(Action::resetMatch());
}

void ScoreDock::askResume()
{
	if (!c_ || !c_->resumePending())
		return;
	const MatchState &s = c_->state();
	const MatchRecord &m = c_->session().currentMatch();
	// Non-modal: no nested event loop, so OBS can still close safely while it's open.
	auto *box = new QuietPrompt(T("Confirm.Resume.Title"),
				    T("Confirm.Resume.Text")
					    .arg(teamName(m, TeamId::A), teamName(m, TeamId::B))
					    .arg(s.set)
					    .arg(s.points.a)
					    .arg(s.points.b),
				    static_cast<QWidget *>(obs_frontend_get_main_window()));
	box->setAttribute(Qt::WA_DeleteOnClose);
	box->setWindowModality(Qt::NonModal); // OBS can still be used (and closed) while it's open
	box->addButton(T("Confirm.Resume.Resume")); // 1 (default)
	box->addButton(T("Confirm.Resume.Fresh"));  // 2
	// Only "Start this match over" starts fresh; Esc / the window's X keep the match.
	connect(box, &QDialog::finished, this, [this](int result) {
		if (c_)
			c_->resolveResume(result != 2);
	});
	transient_ << box;
	box->show();
}

void ScoreDock::closeTransientWindows()
{
	for (const QPointer<QWidget> &w : transient_)
		if (w)
			w->close(); // WA_DeleteOnClose: deleted right away
	transient_.clear();
}

void ScoreDock::openQueueDialog()
{
	if (!c_)
		return;
	auto *dlg = new MatchQueueDialog(c_, static_cast<QWidget *>(obs_frontend_get_main_window()));
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	transient_ << dlg;
	dlg->show();
}

void ScoreDock::openSetupDialog()
{
	if (!c_)
		return;
	auto *dlg = new MatchSetupDialog(c_, static_cast<QWidget *>(obs_frontend_get_main_window()));
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	transient_ << dlg;
	dlg->show();
}

void ScoreDock::reorderQueue(const QStringList &order)
{
	if (!c_)
		return;
	std::vector<std::string> ids;
	for (const QString &id : order)
		ids.push_back(id.toStdString());
	const bool ok = c_->editEvent([&ids](Event &e) {
		if (ids.size() != e.matches.size())
			return;
		std::vector<MatchRecord> sorted;
		for (const auto &id : ids)
			if (const MatchRecord *m = e.findMatch(id))
				sorted.push_back(*m);
		if (sorted.size() == e.matches.size())
			e.matches = std::move(sorted);
	});
	if (!ok) {
		queueSignature_.clear(); // the view was rearranged by the drop: force a rebuild
		refreshQueue();          // put the list back
	}
}

void ScoreDock::exportEvent()
{
	if (!c_)
		return;
	const QString title = QString::fromStdString(c_->session().event().title);
	QString base = title.isEmpty() ? QStringLiteral("event") : title;
	base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9 _-]")), QStringLiteral("_"));
	const QString stamp = QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd"));
	const QString file = QFileDialog::getSaveFileName(this, T("Transfer.Export"),
							  QStringLiteral("%1 %2.rallypoint").arg(base, stamp),
							  T("Transfer.Filter"));
	if (file.isEmpty())
		return;
	showFooter(T("Transfer.Working"), false);
	c_->exportEvent(file);
}

void ScoreDock::importEvent()
{
	if (!c_)
		return;
	const QString file = QFileDialog::getOpenFileName(this, T("Transfer.Import"), QString(), T("Transfer.Filter"));
	if (file.isEmpty())
		return;
	showFooter(T("Transfer.Working"), false);
	c_->prepareImport(file);
}

void ScoreDock::confirmImport(const QString &title, int matches, int logos, bool phoneWasOn)
{
	if (!c_)
		return;
	QString text = T("Transfer.Confirm.Text")
			       .arg(title.isEmpty() ? T("Transfer.Untitled") : title)
			       .arg(matches)
			       .arg(logos);
	const MatchState &s = c_->state();
	const bool inProgress = !s.finished && (s.points.a + s.points.b + s.sets.a + s.sets.b) > 0;
	if (inProgress)
		text += QStringLiteral("\n\n") + T("Transfer.Confirm.InProgress");
	if (phoneWasOn)
		text += QStringLiteral("\n\n") + T("Transfer.Confirm.PhoneOff");
	QuietPrompt box(T("Transfer.Confirm.Title"), text, this);
	box.addButton(T("Dlg.Cancel")); // 1 (default): Enter never replaces the event
	box.addButton(T("Transfer.Confirm.Do"));
	if (box.exec() == 2) {
		c_->confirmImport();
	} else {
		c_->cancelImport();
		showFooter(QString(), false);
	}
}

void ScoreDock::exportCsv()
{
	if (!c_)
		return;
	const QString path = QFileDialog::getSaveFileName(this, T("Log.ExportCsv"), QStringLiteral("rallypoint-log.csv"),
							  QStringLiteral("CSV (*.csv)"));
	if (path.isEmpty())
		return;
	std::string csv = logToCsv(c_->session().currentMatch().log);
	const std::filesystem::path target = std::filesystem::u8path(path.toStdString());
	QPointer<ScoreDock> self(this);
	// Disk I/O off the UI thread.
	std::thread([self, target, csv = std::move(csv)]() {
		const bool ok = writeFileAtomic(target, csv);
		QMetaObject::invokeMethod(
			qApp,
			[self, ok]() {
				if (self)
					self->showFooter(ok ? T("Log.Exported") : T("Log.ExportFailed"), !ok);
			},
			Qt::QueuedConnection);
	}).detach();
}

void ScoreDock::copyChapters()
{
	if (!c_)
		return;
	const std::string text = videoChapters(c_->session().currentMatch().log);
	QApplication::clipboard()->setText(QString::fromStdString(text));
	showFooter(T("Log.Copied"), false);
}

} // namespace rp::ui
