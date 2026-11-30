#include "queue_dialog.hpp"

#include "editors.hpp"
#include "obs/controller.hpp"
#include "obs/strings.hpp"
#include "style.hpp"
#include "widgets.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QIcon>
#include <QListWidget>
#include <QAbstractItemModel>
#include <QTimer>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace rp::ui {

MatchQueueDialog::MatchQueueDialog(Controller *controller, QWidget *parent) : QDialog(parent), c_(controller)
{
	setWindowTitle(T("QueueDlg.Title"));
	resize(880, 600);
	setMinimumSize(760, 520);
	work_ = c_->session().event().matches;
	const std::filesystem::path eventDir = c_->session().eventDir();

	auto *root = new QVBoxLayout(this);
	auto *body = new QHBoxLayout();
	root->addLayout(body, 1);

	// Left: match list + add.
	auto *left = new QVBoxLayout();
	list_ = new QListWidget(this);
	list_->setFixedWidth(260);
	list_->setSpacing(2);
	list_->setAccessibleName(T("QueueDlg.Title"));
	// Drag a match to a new place (same rules as Move up / Move down: the live match stays put).
	list_->setDragDropMode(QAbstractItemView::InternalMove);
	list_->setDefaultDropAction(Qt::MoveAction);
	list_->setIconSize(QSize(9, 14));
	list_->viewport()->setCursor(Qt::OpenHandCursor);
	list_->setToolTip(T("Queue.DragTip"));
	connect(list_->model(), &QAbstractItemModel::rowsMoved, this,
		[this](const QModelIndex &, int start, int, const QModelIndex &, int dest) {
			// Called inside the view's drop handling: rebuild the list once it has finished.
			QTimer::singleShot(0, this, [this, start, dest] { moveRow(start, dest > start ? dest - 1 : dest); });
		});
	left->addWidget(list_, 1);
	auto *add = new QPushButton(T("Queue.AddMatch"), this);
	add->setMinimumHeight(30);
	add->setStyleSheet(QStringLiteral("QPushButton { border: 1px dashed %1; border-radius: %2px; }")
				   .arg(QLatin1String(color::border))
				   .arg(size::radius));
	left->addWidget(add);
	body->addLayout(left);

	// Right: editor.
	auto *rightHost = new QWidget(this);
	auto *right = new QVBoxLayout(rightHost);
	auto *headRow = new QHBoxLayout();
	heading_ = new QLabel(rightHost);
	QFont hf = heading_->font();
	hf.setBold(true);
	hf.setPixelSize(15);
	heading_->setFont(hf);
	tag_ = new QLabel(rightHost);
	headRow->addWidget(heading_);
	headRow->addWidget(tag_);
	headRow->addStretch(1);
	right->addLayout(headRow);
	hint_ = new QLabel(T("QueueDlg.Hint"), rightHost);
	hint_->setProperty("muted", true);
	hint_->setWordWrap(true);
	right->addWidget(hint_);

	noSelection_ = new QLabel(T("QueueDlg.NoSelection"), rightHost);
	right->addWidget(noSelection_);

	editor_ = new QWidget(rightHost);
	auto *ev = new QVBoxLayout(editor_);
	ev->setContentsMargins(0, 0, 0, 0);
	auto *meta = new QFormLayout();
	round_ = new QLineEdit(editor_);
	round_->setMaxLength(40);
	time_ = new QLineEdit(editor_);
	time_->setMaxLength(20);
	meta->addRow(T("QueueDlg.Round"), round_);
	meta->addRow(T("QueueDlg.Time"), time_);
	ev->addLayout(meta);
	rules_ = new RulesEditor(editor_);
	ev->addWidget(rules_);
	auto *teams = new QHBoxLayout();
	teamA_ = new TeamEditor(T("QueueDlg.TeamA"), eventDir, true, editor_);
	teamB_ = new TeamEditor(T("QueueDlg.TeamB"), eventDir, true, editor_);
	teams->addWidget(teamA_);
	teams->addWidget(teamB_);
	ev->addLayout(teams);
	useEventLogos_ = new QCheckBox(T("QueueDlg.UseEventLogos"), editor_);
	showUpNext_ = new QCheckBox(T("QueueDlg.ShowUpNext"), editor_);
	ev->addWidget(useEventLogos_);
	ev->addWidget(showUpNext_);
	auto *moveRow = new QHBoxLayout();
	up_ = new QPushButton(T("QueueDlg.MoveUp"), editor_);
	down_ = new QPushButton(T("QueueDlg.MoveDown"), editor_);
	dup_ = new QPushButton(T("QueueDlg.Duplicate"), editor_);
	del_ = new QPushButton(T("QueueDlg.Delete"), editor_);
	for (QPushButton *b : {up_, down_, dup_, del_})
		moveRow->addWidget(b);
	moveRow->addStretch(1);
	ev->addLayout(moveRow);
	right->addWidget(editor_);
	right->addStretch(1);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(rightHost);
	fitScrollWidth(scroll); // wide enough for both team columns: no sideways scrollbar
	body->addWidget(scroll, 1);

	message_ = new QLabel(this);
	message_->setWordWrap(true);
	root->addWidget(message_);

	auto *buttons = new QDialogButtonBox(this);
	QPushButton *cancel = buttons->addButton(T("Dlg.Cancel"), QDialogButtonBox::RejectRole);
	QPushButton *applyBtn = buttons->addButton(T("Dlg.Apply"), QDialogButtonBox::ApplyRole);
	QPushButton *ok = buttons->addButton(T("Dlg.OK"), QDialogButtonBox::AcceptRole);
	ok->setDefault(true);
	ok->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: white; border: none; border-radius: %2px; "
					 "min-height: %3px; padding: 0 14px; }")
				  .arg(QLatin1String(color::dialogPrimary))
				  .arg(size::radius)
				  .arg(size::inputDialog));
	root->addWidget(buttons);
	uniformButtonHeights(this, size::buttonStandard);
	guardWheel(this);

	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(applyBtn, &QPushButton::clicked, this, [this] { apply(); });
	connect(ok, &QPushButton::clicked, this, [this] {
		if (apply())
			accept();
	});
	connect(add, &QPushButton::clicked, this, &MatchQueueDialog::addMatch);
	connect(up_, &QPushButton::clicked, this, [this] { moveSelected(-1); });
	connect(down_, &QPushButton::clicked, this, [this] { moveSelected(1); });
	connect(dup_, &QPushButton::clicked, this, &MatchQueueDialog::duplicateSelected);
	connect(del_, &QPushButton::clicked, this, &MatchQueueDialog::deleteSelected);
	connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (loading_)
			return;
		storeEditor();
		row_ = row;
		loadEditor();
		rebuildList();
	});
	auto edited = [this] {
		if (loading_)
			return;
		storeEditor();
		rebuildList();
	};
	connect(round_, &QLineEdit::textChanged, this, edited);
	connect(time_, &QLineEdit::textChanged, this, edited);
	connect(rules_, &RulesEditor::changed, this, edited);
	connect(teamA_, &TeamEditor::changed, this, edited);
	connect(teamB_, &TeamEditor::changed, this, edited);
	connect(useEventLogos_, &QCheckBox::toggled, this, edited);
	connect(showUpNext_, &QCheckBox::toggled, this, edited);
	auto showMessage = [this](const QString &text, bool error) {
		message_->setText(text);
		message_->setStyleSheet(error ? QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)) : QString());
	};
	connect(teamA_, &TeamEditor::message, this, showMessage);
	connect(teamB_, &TeamEditor::message, this, showMessage);

	// Start on the live match.
	int cur = 0;
	for (int i = 0; i < static_cast<int>(work_.size()); ++i)
		if (work_[static_cast<std::size_t>(i)].id == c_->session().event().currentMatchId)
			cur = i;
	row_ = work_.empty() ? -1 : cur;
	rebuildList();
	loadEditor();
}

bool MatchQueueDialog::isLive(int row) const
{
	return c_ && row >= 0 && row < static_cast<int>(work_.size()) &&
	       work_[static_cast<std::size_t>(row)].id == c_->session().event().currentMatchId;
}

QString MatchQueueDialog::statusTag(int row, QString *objectName) const
{
	const MatchRecord &m = work_[static_cast<std::size_t>(row)];
	if (isLive(row)) {
		*objectName = QStringLiteral("tagNow");
		return T("QueueDlg.Live");
	}
	if (m.status == MatchStatus::Finished) {
		*objectName = QStringLiteral("tagLater");
		return T("QueueDlg.Finished");
	}
	const bool ready = !m.teams.a.name.empty() && !m.teams.b.name.empty();
	if (!ready) {
		*objectName = QStringLiteral("tagLater");
		return T("QueueDlg.Draft");
	}
	// NEXT · READY = first unfinished match after the live one.
	int live = -1;
	for (int i = 0; i < static_cast<int>(work_.size()); ++i)
		if (isLive(i))
			live = i;
	for (int i = live + 1; i < static_cast<int>(work_.size()); ++i) {
		if (work_[static_cast<std::size_t>(i)].status == MatchStatus::Finished)
			continue;
		*objectName = QStringLiteral("tagNext");
		return i == row ? T("QueueDlg.NextReady") : T("QueueDlg.Ready");
	}
	*objectName = QStringLiteral("tagNext");
	return T("QueueDlg.Ready");
}

void MatchQueueDialog::rebuildList()
{
	loading_ = true;
	list_->clear();
	for (int i = 0; i < static_cast<int>(work_.size()); ++i) {
		const MatchRecord &m = work_[static_cast<std::size_t>(i)];
		QString tagName;
		const QString tag = statusTag(i, &tagName);
		auto nameOf = [](const Team &t, const char *fallback) {
			return t.name.empty() ? QString::fromUtf8(fallback) : QString::fromStdString(t.name);
		};
		const QString line1 = QStringLiteral("#%1 · %2   [%3]").arg(i + 1).arg(QString::fromStdString(m.round), tag);
		const QString line2 = QStringLiteral("%1 ▮▮ vs %2 ▮▮").arg(nameOf(m.teams.a, "—"), nameOf(m.teams.b, "—"));
		auto *item = new QListWidgetItem(line1 + "\n" + line2 + (m.time.empty() ? "" : "\n" + QString::fromStdString(m.time)));
		item->setToolTip(item->text());
		// Drag handle on every movable match; the live one can't be dragged (it can still be a
		// drop neighbour) and gets an empty icon of the same size so the text stays aligned.
		item->setIcon(QIcon(gripPixmap(QColor(QLatin1String(color::textMuted)), 14, !isLive(i))));
		if (isLive(i))
			item->setFlags(item->flags() & ~Qt::ItemIsDragEnabled);
		list_->addItem(item);
	}
	if (row_ >= 0 && row_ < list_->count())
		list_->setCurrentRow(row_);
	loading_ = false;
	updateButtons();
}

void MatchQueueDialog::loadEditor()
{
	const bool has = row_ >= 0 && row_ < static_cast<int>(work_.size());
	editor_->setVisible(has);
	noSelection_->setVisible(!has);
	heading_->setVisible(has);
	tag_->setVisible(has);
	if (!has)
		return;
	loading_ = true;
	const MatchRecord &m = work_[static_cast<std::size_t>(row_)];
	heading_->setText(T("QueueDlg.MatchN").arg(row_ + 1));
	QString tagName;
	tag_->setText(statusTag(row_, &tagName));
	tag_->setObjectName(tagName);
	tag_->setStyleSheet(dockStyleSheet());
	round_->setText(QString::fromStdString(m.round));
	time_->setText(QString::fromStdString(m.time));
	rules_->setRules(m.rules);
	teamA_->setTeam(m.teams.a);
	teamB_->setTeam(m.teams.b);
	useEventLogos_->setChecked(m.useEventLogos);
	showUpNext_->setChecked(m.showUpNext);
	hint_->setVisible(isLive(row_));
	loading_ = false;
	updateButtons();
}

void MatchQueueDialog::storeEditor()
{
	if (row_ < 0 || row_ >= static_cast<int>(work_.size()))
		return;
	MatchRecord &m = work_[static_cast<std::size_t>(row_)];
	m.round = round_->text().trimmed().toStdString();
	m.time = time_->text().trimmed().toStdString();
	if (rules_->valid())
		m.rules = rules_->rules();
	m.teams.a = teamA_->team();
	m.teams.b = teamB_->team();
	m.useEventLogos = useEventLogos_->isChecked();
	m.showUpNext = showUpNext_->isChecked();
	if (m.status == MatchStatus::Draft || m.status == MatchStatus::Ready)
		m.status = (!m.teams.a.name.empty() && !m.teams.b.name.empty()) ? MatchStatus::Ready : MatchStatus::Draft;
}

void MatchQueueDialog::updateButtons()
{
	const int n = static_cast<int>(work_.size());
	const bool has = row_ >= 0 && row_ < n;
	const bool live = isLive(row_);
	const QString lockedTip = live ? T("QueueDlg.LiveLocked") : QString();
	up_->setEnabled(has && !live && row_ > 0 && !isLive(row_ - 1));
	down_->setEnabled(has && !live && row_ < n - 1 && !isLive(row_ + 1));
	del_->setEnabled(has && !live);
	dup_->setEnabled(has);
	for (QPushButton *b : {up_, down_, del_})
		b->setToolTip(lockedTip);
}

void MatchQueueDialog::addMatch()
{
	storeEditor();
	Event tmp;
	tmp.matches = work_;
	MatchRecord m;
	m.id = newMatchId(tmp);
	const Event &live = c_->session().event();
	m.rules = live.defaultRules ? *live.defaultRules : indoorRules();
	m.status = MatchStatus::Draft;
	work_.push_back(m);
	row_ = static_cast<int>(work_.size()) - 1;
	rebuildList();
	loadEditor();
}

void MatchQueueDialog::moveRow(int from, int to)
{
	storeEditor();
	const int n = static_cast<int>(work_.size());
	if (from < 0 || from >= n || to < 0 || to >= n || from == to || isLive(from)) {
		rebuildList(); // put the list back as it was
		return;
	}
	MatchRecord m = std::move(work_[static_cast<std::size_t>(from)]);
	work_.erase(work_.begin() + from);
	work_.insert(work_.begin() + to, std::move(m));
	row_ = to;
	rebuildList();
	loadEditor();
}

void MatchQueueDialog::moveSelected(int delta)
{
	storeEditor();
	const int to = row_ + delta;
	if (row_ < 0 || to < 0 || to >= static_cast<int>(work_.size()) || isLive(row_) || isLive(to))
		return;
	std::swap(work_[static_cast<std::size_t>(row_)], work_[static_cast<std::size_t>(to)]);
	row_ = to;
	rebuildList();
	loadEditor();
}

void MatchQueueDialog::duplicateSelected()
{
	storeEditor();
	if (row_ < 0)
		return;
	Event tmp;
	tmp.matches = work_;
	MatchRecord copy = work_[static_cast<std::size_t>(row_)];
	copy.id = newMatchId(tmp);
	copy.score.reset();
	copy.log.clear();
	copy.status = MatchStatus::Ready;
	work_.insert(work_.begin() + row_ + 1, copy);
	row_ += 1;
	rebuildList();
	loadEditor();
}

void MatchQueueDialog::deleteSelected()
{
	if (row_ < 0 || isLive(row_))
		return;
	const MatchRecord &m = work_[static_cast<std::size_t>(row_)];
	const QString label = QString::fromStdString(m.teams.a.name + " vs " + m.teams.b.name);
	QuietPrompt box(T("Confirm.Delete.Title"), T("Confirm.Delete.Text").arg(label), this);
	box.addButton(T("Dlg.Cancel")); // 1 (default): Enter never deletes
	box.addButton(T("Confirm.Delete.Do"));
	if (box.exec() != 2)
		return;
	work_.erase(work_.begin() + row_);
	row_ = std::min(row_, static_cast<int>(work_.size()) - 1);
	rebuildList();
	loadEditor();
}

bool MatchQueueDialog::apply()
{
	if (!c_)
		return false;
	storeEditor();
	const std::vector<MatchRecord> edited = work_;
	const bool ok = c_->editEvent([&edited](Event &e) { mergeQueue(e, edited); });
	if (ok)
		work_ = c_->session().event().matches; // pick up live score/status
	rebuildList();
	return ok;
}

} // namespace rp::ui
