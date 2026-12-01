#include "team_card.hpp"

#include "obs/controller.hpp"
#include "obs/strings.hpp"
#include "style.hpp"
#include "widgets.hpp"

#include <QFontMetrics>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>

namespace rp::ui {

TeamCard::TeamCard(Controller *controller, bool compact, QWidget *parent)
	: QFrame(parent), controller_(controller), compact_(compact)
{
	setObjectName("teamCard");
	auto *outer = new QVBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, size::space3);
	outer->setSpacing(size::space2);

	strip_ = new ColorStrip(Qt::Horizontal, 5, this);
	outer->addWidget(strip_);

	auto *body = new QVBoxLayout();
	body->setContentsMargins(size::space3, 0, size::space3, 0);
	body->setSpacing(size::space1);
	outer->addLayout(body);

	auto *head = new QHBoxLayout();
	head->setSpacing(size::space2);
	auto *names = new QVBoxLayout();
	names->setSpacing(0);
	name_ = new ElidedLabel(this);
	name_->setObjectName("teamName");
	name_->setFont(scoreFont(18, 700));
	names->addWidget(name_);
	if (!compact_) {
		subtitle_ = new ElidedLabel(this);
		subtitle_->setProperty("muted", true);
		QFont f = subtitle_->font();
		f.setPixelSize(10);
		subtitle_->setFont(f);
		names->addWidget(subtitle_);
	}
	head->addLayout(names, 1);
	sets_ = new QLabel(this);
	sets_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	sets_->setTextFormat(Qt::RichText);
	head->addWidget(sets_);
	body->addLayout(head);

	auto *pointsRow = new QHBoxLayout();
	pointsRow->setSpacing(size::space1);
	serveIcon_ = new QLabel(this);
	serveIcon_->setFixedWidth(16);
	serveIcon_->setAlignment(Qt::AlignCenter);
	serveIcon_->setStyleSheet(QStringLiteral("color: %1; font-size: 16px;").arg(QLatin1String(color::accent)));
	points_ = new QLabel(this);
	points_->setObjectName("points");
	points_->setFont(scoreFont(50, 800));
	points_->setFixedHeight(48);
	points_->setAlignment(Qt::AlignCenter);
	// Two digits ("88") at 50 px always fit; the layout widens the dock rather than clipping.
	points_->setMinimumWidth(QFontMetrics(scoreFont(50, 800)).horizontalAdvance(QStringLiteral("88")) + 8);
	pointsRow->addWidget(serveIcon_);
	pointsRow->addWidget(points_, 1);
	pointsRow->addSpacing(16); // keep the number centred against the serve icon
	body->addLayout(pointsRow);

	// Server picker: only shown when the team has a roster (names / numbers are optional).
	serverRow_ = new QWidget(this);
	auto *sr = new QHBoxLayout(serverRow_);
	sr->setContentsMargins(0, 0, 0, 0);
	sr->setSpacing(size::space1);
	auto *serverLabel = new QLabel(T("Score.Server"), serverRow_);
	serverLabel->setProperty("muted", true);
	server_ = new QComboBox(serverRow_);
	server_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	server_->setMinimumContentsLength(3);
	server_->setMinimumWidth(48); // may shrink with the dock; the full name is in the popup
	sr->addWidget(serverLabel);
	sr->addWidget(server_, 1);
	serverRow_->hide();

	// Quick Show / Hide of the server tag (serving team's card only).
	tagRow_ = new QWidget(this);
	auto *tr = new QHBoxLayout(tagRow_);
	tr->setContentsMargins(0, 0, 0, 0);
	tr->setSpacing(size::space2);
	showServer_ = new QPushButton(T("Score.ShowServer"), tagRow_);
	hideServer_ = new QPushButton(T("Score.HideServer"), tagRow_);
	for (QPushButton *b : {showServer_, hideServer_}) {
		b->setMinimumWidth(24);
		b->setMinimumHeight(size::buttonStandard);
		tr->addWidget(b, 1);
	}
	tagRow_->hide();
	connect(showServer_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->showServerTag();
	});
	connect(hideServer_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->hideServerTag();
	});
	connect(server_, &QComboBox::activated, this, [this](int i) {
		if (controller_ && i >= 0 && i < static_cast<int>(serverChoices_.size()))
			controller_->apply(Action::setServer(team_, serverChoices_[static_cast<std::size_t>(i)]));
	});

	plus_ = new QPushButton(T("Score.Plus1"), this);
	plus_->setObjectName("primary");
	body->addWidget(plus_);

	minus_ = new QPushButton(T("Score.Minus1"), this);
	serve_ = new QPushButton(T("Score.Serve"), this);
	serve_->setObjectName("serve");
	serve_->setCheckable(true);
	timeout_ = new QPushButton(this);
	// Separate on purpose: gives back a timeout taken by mistake without undoing anything else.
	cancelTimeout_ = new QPushButton(this); // bold undo icon: the font glyph was too thin to see
	cancelTimeout_->setIcon(undoIcon(QColor(color::text), QColor(color::toggleOffDot), 18));
	cancelTimeout_->setIconSize(QSize(18, 18));
	cancelTimeout_->setObjectName("cancelTimeout");
	cancelTimeout_->setFixedWidth(size::buttonStandard + 4);
	cancelTimeout_->setMinimumHeight(size::buttonStandard);
	// Let buttons shrink below their text width so both cards always fit the dock (300 px
	// minimum); otherwise the second card is clipped. The points keep their 2-digit minimum.
	for (QPushButton *b : {plus_, minus_, serve_, timeout_})
		b->setMinimumWidth(24);
	// Heights set in code, not only in the style sheet: layouts ignore style-sheet minimums when
	// sizing the card, which squeezed the rows and let +1 overlap the −1 / Serve row.
	plus_->setMinimumHeight(size::buttonPrimary);
	for (QPushButton *b : {minus_, serve_, timeout_})
		b->setMinimumHeight(size::buttonStandard);

	if (compact_) {
		auto *row = new QHBoxLayout();
		row->setSpacing(size::space2);
		row->addWidget(minus_);
		row->addWidget(serve_);
		row->addWidget(timeout_);
		row->addWidget(cancelTimeout_);
		body->addLayout(row);
	} else {
		auto *grid = new QGridLayout();
		grid->setSpacing(size::space2);
		grid->addWidget(minus_, 0, 0);
		grid->addWidget(serve_, 0, 1);
		auto *timeoutRow = new QHBoxLayout();
		timeoutRow->setSpacing(size::space2);
		timeoutRow->addWidget(timeout_, 1);
		timeoutRow->addWidget(cancelTimeout_);
		grid->addLayout(timeoutRow, 1, 0, 1, 2);
		body->addLayout(grid);
	}

	// Server picker + Show / Hide go last, under the Timeout button: they appear only with a roster,
	// so showing them never pushes the scoring buttons down.
	body->addWidget(serverRow_);
	body->addWidget(tagRow_);

	connect(plus_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->apply(Action::point(team_));
	});
	connect(minus_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->apply(Action::removePoint(team_));
	});
	connect(serve_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->apply(Action::setServe(team_));
	});
	connect(timeout_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->apply(Action::timeout(team_));
	});
	connect(cancelTimeout_, &QPushButton::clicked, this, [this] {
		if (controller_)
			controller_->apply(Action::cancelTimeout(team_));
	});
}

void TeamCard::refresh(TeamId team, const Team &team_data, const MatchState &s, const Rules &rules, bool locked)
{
	team_ = team;
	const QColor mainC(QString::fromStdString(team_data.colors[0]));
	const QColor secondC(QString::fromStdString(team_data.colors[1]));
	strip_->setColors(mainC, secondC);

	const QString name = QString::fromStdString(team_data.name.empty() ? str(team) : team_data.name);
	name_->setFullText(name);
	if (subtitle_) {
		subtitle_->setFullText(QString::fromStdString(team_data.subtitle));
		subtitle_->setVisible(!team_data.subtitle.empty());
	}
	sets_->setText(QStringLiteral("%1 <b>%2</b>").arg(T("Score.Sets").toHtmlEscaped()).arg(s.sets[team]));

	const bool serving = s.serve == team && !s.tossNeeded && !s.finished;
	serveIcon_->setText(serving ? QString(QChar(0x25CF)) : QString()); // U+25CF (escaped: encoding-proof)
	serveIcon_->setAccessibleName(serving ? T("Score.Serving") : QString());
	serveIcon_->setToolTip(serving ? T("Score.Serving") : QString());
	points_->setText(QString::number(s.points[team]));

	const QColor fg = readableOn(mainC);
	const QString style = QStringLiteral("QPushButton#primary { background: %1; color: %2; }"
					     "QPushButton#primary:hover { background: %3; }"
					     "QPushButton#primary:pressed { background: %4; }")
				      .arg(mainC.name(), fg.name(), mainC.lighter(112).name(), mainC.darker(112).name());
	if (style != lastPlusStyle_) {
		plus_->setStyleSheet(style);
		// A widget style sheet re-polishes the button and resets its maximum height to the plain
		// size hint (26 px), so the layout squeezed +1 over the -1 / Serve row. Pin it again.
		plus_->setFixedHeight(size::buttonPrimary);
		lastPlusStyle_ = style;
	}

	plus_->setAccessibleName(T("Score.AddPoint").arg(name));
	minus_->setAccessibleName(T("Score.RemovePoint").arg(name));
	serve_->setAccessibleName(T("Score.SetServe").arg(name));

	const int left = rules.timeouts - s.timeoutsUsed[team];
	QString dots;
	for (int i = 0; i < rules.timeouts; ++i)
		dots += i < left ? QChar(0x25CF) : QChar(0x25CB); // filled = remaining, open = used
	timeout_->setText((compact_ ? T("Score.TimeoutShort") : T("Score.Timeout")) + QStringLiteral("  ") + dots);
	timeout_->setAccessibleName(T("Score.TimeoutsLeft").arg(name).arg(left));

	serve_->setChecked(serving);

	// Server picker: serving order first, then bench players from the roster.
	const auto &order = s.serveOrder[team];
	std::vector<Player> choices = order;
	for (const Player &p : team_data.players)
		if (std::find(choices.begin(), choices.end(), p) == choices.end())
			choices.push_back(p);
	serverRow_->setVisible(!choices.empty());
	tagRow_->setVisible(!choices.empty());
	if (!choices.empty()) {
		const auto current = s.server(team);
		if (choices != serverChoices_) {
			server_->blockSignals(true);
			server_->clear();
			for (std::size_t i = 0; i < choices.size(); ++i) {
				const bool bench = i >= order.size();
				server_->addItem(QString::fromStdString(choices[i].label()) + (bench ? T("Score.Bench") : QString()));
			}
			server_->blockSignals(false);
			serverChoices_ = choices;
		}
		server_->blockSignals(true);
		int idx = -1;
		for (std::size_t i = 0; current && i < choices.size(); ++i)
			if (choices[i] == *current)
				idx = static_cast<int>(i);
		server_->setCurrentIndex(idx);
		server_->blockSignals(false);
		server_->setEnabled(!locked && !s.finished);
		server_->setAccessibleName(T("Score.ServerOf").arg(name));
		server_->setToolTip(locked ? T("Score.Locked.Tip") : T("Score.Server.Tip"));
		// Only on the serving team's card: the tag always shows the serving player.
		const bool canShow = s.serve == team && current.has_value() && !s.tossNeeded && !s.finished;
		showServer_->setEnabled(canShow);
		showServer_->setToolTip(canShow ? T("Score.ShowServer.Tip") : T("Score.ShowServer.NotServing"));
		showServer_->setAccessibleName(T("Score.ShowServerOf").arg(name));
		hideServer_->setEnabled(canShow);
		hideServer_->setToolTip(canShow ? T("Score.HideServer.Tip") : T("Score.ShowServer.NotServing"));
		hideServer_->setAccessibleName(T("Score.HideServerOf").arg(name));
	}

	const QString lockedTip = T("Score.Locked.Tip");
	plus_->setEnabled(!locked && !s.finished && !s.tossNeeded);
	plus_->setToolTip(locked ? lockedTip
			  : s.finished ? Controller::rejectText(Reject::MatchFinished)
			  : s.tossNeeded ? Controller::rejectText(Reject::TossNeeded)
					 : QString());
	minus_->setEnabled(!locked && !s.finished && s.points[team] > 0);
	minus_->setToolTip(locked ? lockedTip : s.points[team] <= 0 ? T("Score.RemovePoint.ZeroTip") : QString());
	serve_->setEnabled(!locked && !s.finished);
	serve_->setToolTip(locked ? lockedTip : QString());
	timeout_->setEnabled(!locked && !s.finished && left > 0);
	timeout_->setToolTip(locked ? lockedTip : left <= 0 ? T("Score.NoTimeoutsLeft") : timeout_->accessibleName());
	const int used = s.timeoutsUsed[team];
	cancelTimeout_->setEnabled(!locked && !s.finished && used > 0);
	cancelTimeout_->setAccessibleName(T("Score.CancelTimeoutOf").arg(name));
	cancelTimeout_->setToolTip(locked ? lockedTip : used > 0 ? T("Score.CancelTimeout.Tip").arg(name) : T("Score.CancelTimeout.None"));
}

} // namespace rp::ui
