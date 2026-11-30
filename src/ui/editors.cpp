#include "editors.hpp"

#include "obs/strings.hpp"
#include "persist/file_io.hpp"
#include "style.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>

#include <thread>

namespace rp::ui {

// ---- ColorButton ---------------------------------------------------------------------

ColorButton::ColorButton(QWidget *parent) : QPushButton(parent)
{
	setMinimumHeight(size::inputDialog);
	setProperty("rpKeepHeight", true);
	connect(this, &QPushButton::clicked, this, [this] {
		const QColor c = QColorDialog::getColor(QColor(hex_), this);
		if (c.isValid()) {
			setColor(c.name());
			emit colorChanged(hex_);
		}
	});
	setColor(hex_);
}

void ColorButton::setColor(const QString &hex)
{
	hex_ = QColor(hex).isValid() ? QColor(hex).name() : QStringLiteral("#ffffff");
	setText(hex_);
	const QColor c(hex_);
	setStyleSheet(QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: %4px; }")
			      .arg(hex_, readableOn(c).name(), QLatin1String(color::border))
			      .arg(size::radius));
	setAccessibleName(hex_);
}

// ---- LogoPicker ----------------------------------------------------------------------

LogoPicker::LogoPicker(const QString &label, std::filesystem::path eventDir, QString slugHint, QWidget *parent)
	: QWidget(parent), eventDir_(std::move(eventDir)), slug_(std::move(slugHint))
{
	auto *h = new QHBoxLayout(this);
	h->setContentsMargins(0, 0, 0, 0);
	pick_ = new QPushButton(label, this);
	clear_ = new QPushButton(T("QueueDlg.ClearLogo"), this);
	name_ = new QLabel(this);
	name_->setProperty("muted", true);
	h->addWidget(pick_);
	h->addWidget(name_, 1);
	h->addWidget(clear_);
	connect(pick_, &QPushButton::clicked, this, &LogoPicker::choose);
	connect(clear_, &QPushButton::clicked, this, [this] {
		setPath(QString());
		emit pathChanged(path_);
	});
	showPath();
}

void LogoPicker::setPath(const QString &relative)
{
	path_ = relative;
	showPath();
}

void LogoPicker::showPath()
{
	name_->setText(path_.isEmpty() ? QStringLiteral("—") : QFileInfo(path_).fileName());
	name_->setToolTip(path_);
	clear_->setEnabled(!path_.isEmpty());
}

void LogoPicker::choose()
{
	const QString file = QFileDialog::getOpenFileName(this, T("Dlg.ChooseLogo"), QString(), T("Dlg.ImageFilter"));
	if (file.isEmpty())
		return;
	const QFileInfo fi(file);
	if (fi.size() > 10LL * 1024 * 1024) {
		emit message(T("Dlg.LogoTooBig"), true);
		return;
	}
	QImageReader reader(file);
	const QSize sz = reader.size(); // header only, cheap
	if (sz.isValid() && fi.suffix().compare("svg", Qt::CaseInsensitive) != 0 &&
	    std::max(sz.width(), sz.height()) < 512)
		emit message(T("Dlg.LogoSmall"), false);

	pick_->setEnabled(false);
	QPointer<LogoPicker> self(this);
	const std::filesystem::path src = std::filesystem::u8path(file.toStdString());
	const std::filesystem::path dir = eventDir_;
	const std::string slug = slug_.toStdString();
	std::thread([self, src, dir, slug]() {
		std::string err;
		const auto rel = copyLogoIntoEvent(dir, src, slug, &err);
		QMetaObject::invokeMethod(
			qApp,
			[self, rel, err]() {
				if (!self)
					return;
				self->pick_->setEnabled(true);
				if (!rel) {
					emit self->message(T("Dlg.LogoFailed").arg(QString::fromStdString(err)), true);
					return;
				}
				self->setPath(QString::fromStdString(*rel));
				emit self->pathChanged(self->path_);
			},
			Qt::QueuedConnection);
	}).detach();
}

// ---- TeamEditor ----------------------------------------------------------------------

TeamEditor::TeamEditor(const QString &title, std::filesystem::path eventDir, bool withShort, QWidget *parent)
	: QGroupBox(title, parent)
{
	auto *f = new QFormLayout(this);
	f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	name_ = new QLineEdit(this);
	name_->setMaxLength(24);
	subtitle_ = new QLineEdit(this);
	subtitle_->setMaxLength(48);
	f->addRow(T("QueueDlg.Name"), name_);
	f->addRow(T("QueueDlg.Subtitle"), subtitle_);
	if (withShort) {
		short_ = new QLineEdit(this);
		short_->setMaxLength(3);
		f->addRow(T("QueueDlg.Short"), short_);
		connect(short_, &QLineEdit::textEdited, this, [this](const QString &t) {
			const int pos = short_->cursorPosition();
			short_->setText(t.toUpper());
			short_->setCursorPosition(pos);
		});
	}
	// One or two team colours. One colour is stored as main == second (no file-format change):
	// the colour strips on the dock and the overlay then show a single solid colour.
	colourCount_ = new QComboBox(this);
	colourCount_->addItem(T("QueueDlg.OneColour"));
	colourCount_->addItem(T("QueueDlg.TwoColours"));
	colourCount_->setCurrentIndex(1);
	main_ = new ColorButton(this);
	second_ = new ColorButton(this);
	f->addRow(T("QueueDlg.Colours"), colourCount_);
	f->addRow(T("QueueDlg.MainColour"), main_);
	f->addRow(T("QueueDlg.SecondColour"), second_);
	form_ = f;
	logo1_ = new LogoPicker(T("QueueDlg.Logo1"), eventDir, title, this);
	logo2_ = new LogoPicker(T("QueueDlg.Logo2"), eventDir, title, this);
	f->addRow(QString(), logo1_);
	f->addRow(QString(), logo2_);
	players_ = new QPlainTextEdit(this);
	players_->setPlaceholderText(T("Roster.Placeholder"));
	players_->setToolTip(T("Roster.Hint"));
	players_->setAccessibleName(T("Roster.Label"));
	players_->setTabChangesFocus(true);
	players_->setFixedHeight(110);
	f->addRow(T("Roster.Label"), players_);
	auto *rosterHint = new QLabel(T("Roster.Hint"), this);
	rosterHint->setWordWrap(true);
	rosterHint->setProperty("muted", true);
	f->addRow(QString(), rosterHint);

	auto emitChanged = [this] {
		if (!loading_)
			emit changed();
	};
	connect(name_, &QLineEdit::textChanged, this, [this, emitChanged](const QString &n) {
		logo1_->setSlugHint(n);
		logo2_->setSlugHint(n);
		emitChanged();
	});
	connect(subtitle_, &QLineEdit::textChanged, this, emitChanged);
	connect(players_, &QPlainTextEdit::textChanged, this, emitChanged);
	if (short_)
		connect(short_, &QLineEdit::textChanged, this, emitChanged);
	connect(main_, &ColorButton::colorChanged, this, emitChanged);
	connect(second_, &ColorButton::colorChanged, this, emitChanged);
	connect(colourCount_, &QComboBox::currentIndexChanged, this, [this, emitChanged](int index) {
		const bool two = index == 1;
		// Back to two colours with nothing distinct picked yet: offer a readable second colour.
		if (two && !loading_ && second_->color().compare(main_->color(), Qt::CaseInsensitive) == 0)
			second_->setColor(readableOn(QColor(main_->color())).name());
		form_->setRowVisible(second_, two);
		emitChanged();
	});
	for (LogoPicker *p : {logo1_, logo2_}) {
		connect(p, &LogoPicker::pathChanged, this, emitChanged);
		connect(p, &LogoPicker::message, this, &TeamEditor::message);
	}
}

void TeamEditor::setTeam(const Team &t)
{
	loading_ = true;
	name_->setText(QString::fromStdString(t.name));
	subtitle_->setText(QString::fromStdString(t.subtitle));
	if (short_)
		short_->setText(QString::fromStdString(t.shortName));
	main_->setColor(QString::fromStdString(t.colors[0]));
	second_->setColor(QString::fromStdString(t.colors[1]));
	const bool one = QString::fromStdString(t.colors[0]).compare(QString::fromStdString(t.colors[1]), Qt::CaseInsensitive) == 0;
	colourCount_->setCurrentIndex(one ? 0 : 1);
	form_->setRowVisible(second_, !one);
	logo1_->setPath(t.logos.size() > 0 ? QString::fromStdString(t.logos[0]) : QString());
	logo2_->setPath(t.logos.size() > 1 ? QString::fromStdString(t.logos[1]) : QString());
	logo1_->setSlugHint(name_->text());
	logo2_->setSlugHint(name_->text());
	players_->setPlainText(QString::fromStdString(formatRoster(t.players)));
	loading_ = false;
}

Team TeamEditor::team() const
{
	Team t;
	t.name = name_->text().trimmed().toStdString();
	t.subtitle = subtitle_->text().trimmed().toStdString();
	if (short_)
		t.shortName = short_->text().trimmed().toUpper().toStdString();
	if (t.shortName.empty())
		t.shortName = name_->text().trimmed().left(3).toUpper().toStdString();
	const bool one = colourCount_->currentIndex() == 0;
	t.colors = {main_->color().toStdString(), (one ? main_ : second_)->color().toStdString()};
	for (const LogoPicker *p : {logo1_, logo2_})
		if (!p->path().isEmpty())
			t.logos.push_back(p->path().toStdString());
	t.players = parseRoster(players_->toPlainText().toStdString());
	return t;
}

// ---- RulesEditor ---------------------------------------------------------------------

RulesEditor::RulesEditor(QWidget *parent) : QWidget(parent)
{
	auto *f = new QFormLayout(this);
	f->setContentsMargins(0, 0, 0, 0);
	preset_ = new QComboBox(this);
	preset_->addItem(T("Rules.Indoor"));
	preset_->addItem(T("Rules.Beach"));
	preset_->addItem(T("Rules.Custom"));
	f->addRow(T("SetupDlg.RulesPreset"), preset_);

	bestOf_ = new QComboBox(this);
	for (int n : {1, 3, 5})
		bestOf_->addItem(QString::number(n), n);
	f->addRow(T("Rules.BestOf"), bestOf_);
	points_ = new QSpinBox(this);
	points_->setRange(1, 99);
	f->addRow(T("Rules.Points"), points_);
	decider_ = new QSpinBox(this);
	decider_->setRange(1, 99);
	f->addRow(T("Rules.Decider"), decider_);
	timeouts_ = new QSpinBox(this);
	timeouts_->setRange(0, 5);
	f->addRow(T("Rules.Timeouts"), timeouts_);
	winBy2_ = new QCheckBox(T("Rules.WinBy2"), this);
	f->addRow(QString(), winBy2_);
	switchEvery_ = new QSpinBox(this);
	switchEvery_->setRange(0, 99);
	switchEvery_->setSpecialValueText(T("Rules.CapOff"));
	f->addRow(T("Rules.SideSwitch"), switchEvery_);
	cap_ = new QSpinBox(this);
	cap_->setRange(0, 199);
	cap_->setSpecialValueText(T("Rules.CapOff"));
	f->addRow(T("Rules.Cap"), cap_);
	onCourt_ = new QSpinBox(this);
	onCourt_->setRange(1, 6);
	f->addRow(T("Rules.OnCourt"), onCourt_);
	error_ = new QLabel(this);
	error_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)));
	error_->hide();
	f->addRow(QString(), error_);

	connect(preset_, &QComboBox::activated, this, &RulesEditor::applyPreset);
	auto onEdit = [this] {
		if (loading_)
			return;
		if (preset_->currentIndex() != 2) {
			loading_ = true;
			preset_->setCurrentIndex(2); // any manual change makes it Custom
			loading_ = false;
		}
		QString why;
		error_->setVisible(!valid(&why));
		error_->setText(why);
		emit changed();
	};
	connect(bestOf_, &QComboBox::activated, this, onEdit);
	for (QSpinBox *s : {points_, decider_, timeouts_, switchEvery_, cap_, onCourt_})
		connect(s, &QSpinBox::valueChanged, this, onEdit);
	connect(winBy2_, &QCheckBox::toggled, this, onEdit);
}

void RulesEditor::applyPreset(int index)
{
	if (index == 0)
		setRules(indoorRules());
	else if (index == 1)
		setRules(beachRules());
	else {
		Rules r = rules();
		r.preset = Preset::Custom;
		base_ = r;
	}
	emit changed();
}

void RulesEditor::setRules(const Rules &r)
{
	loading_ = true;
	base_ = r;
	preset_->setCurrentIndex(r.preset == Preset::Indoor ? 0 : r.preset == Preset::Beach ? 1 : 2);
	bestOf_->setCurrentIndex(bestOf_->findData(r.bestOf));
	points_->setValue(r.points);
	decider_->setValue(r.decider);
	timeouts_->setValue(r.timeouts);
	winBy2_->setChecked(r.winBy2);
	switchEvery_->setValue(r.switchEvery.value_or(0));
	cap_->setValue(r.cap.value_or(0));
	onCourt_->setValue(r.playersOnCourt);
	error_->hide();
	loading_ = false;
}

Rules RulesEditor::rules() const
{
	Rules r = base_;
	switch (preset_->currentIndex()) {
	case 0: r.preset = Preset::Indoor; break;
	case 1: r.preset = Preset::Beach; break;
	default: r.preset = Preset::Custom; break;
	}
	r.bestOf = bestOf_->currentData().toInt();
	r.points = points_->value();
	r.decider = decider_->value();
	r.timeouts = timeouts_->value();
	r.winBy2 = winBy2_->isChecked();
	r.switchEvery = switchEvery_->value() > 0 ? std::optional<int>(switchEvery_->value()) : std::nullopt;
	r.cap = cap_->value() > 0 ? std::optional<int>(cap_->value()) : std::nullopt;
	r.playersOnCourt = onCourt_->value();
	sanitizeRules(r);
	return r;
}

bool RulesEditor::valid(QString *why) const
{
	if (decider_->value() > points_->value()) {
		if (why)
			*why = T("Rules.DeciderTooHigh");
		return false;
	}
	return true;
}

} // namespace rp::ui
