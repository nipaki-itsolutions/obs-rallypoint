#include "setup_dialog.hpp"

#include "editors.hpp"
#include "obs/controller.hpp"
#include "obs/strings.hpp"
#include "style.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QRandomGenerator>
#include <QRegularExpressionValidator>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include <obs-frontend-api.h>
#include <util/bmem.h>

#include <algorithm>
#include <cmath>

namespace rp::ui {

namespace {

QComboBox *enumCombo(const char *prefix, std::initializer_list<const char *> ids, QWidget *parent)
{
	auto *c = new QComboBox(parent);
	for (const char *id : ids)
		c->addItem(T((std::string(prefix) + id).c_str()), QString::fromLatin1(id));
	return c;
}

void selectData(QComboBox *c, const std::string &value)
{
	const int i = c->findData(QString::fromStdString(value));
	c->setCurrentIndex(i >= 0 ? i : 0);
}

std::string dataOf(const QComboBox *c)
{
	return c->currentData().toString().toStdString();
}

} // namespace

MatchSetupDialog::MatchSetupDialog(Controller *controller, QWidget *parent) : QDialog(parent), c_(controller)
{
	setWindowTitle(T("SetupDlg.Title"));
	resize(720, 760);
	const std::filesystem::path eventDir = c_->session().eventDir();

	auto *root = new QVBoxLayout(this);
	auto *host = new QWidget(this);
	auto *v = new QVBoxLayout(host);

	auto *eventBox = new QGroupBox(T("SetupDlg.Event"), host);
	auto *ef = new QFormLayout(eventBox);
	title_ = new QLineEdit(eventBox);
	title_->setMaxLength(80);
	ef->addRow(T("SetupDlg.EventTitle"), title_);
	v->addWidget(eventBox);

	auto *rulesBox = new QGroupBox(T("QueueDlg.Rules"), host);
	auto *rv = new QVBoxLayout(rulesBox);
	rules_ = new RulesEditor(rulesBox);
	rv->addWidget(rules_);
	followCourts_ = new QCheckBox(T("SetupDlg.FollowCourts"), rulesBox);
	rv->addWidget(followCourts_);
	v->addWidget(rulesBox);

	auto *teams = new QHBoxLayout();
	teamA_ = new TeamEditor(T("QueueDlg.TeamA"), eventDir, true, host);
	teamB_ = new TeamEditor(T("QueueDlg.TeamB"), eventDir, true, host);
	teams->addWidget(teamA_);
	teams->addWidget(teamB_);
	v->addLayout(teams);

	auto *brand = new QGroupBox(T("SetupDlg.Branding"), host);
	auto *bf = new QFormLayout(brand);
	for (int i = 0; i < 4; ++i) {
		auto *row = new QWidget(brand);
		auto *h = new QHBoxLayout(row);
		h->setContentsMargins(0, 0, 0, 0);
		logos_[static_cast<std::size_t>(i)] =
			new LogoPicker(T("Dlg.ChooseLogo"), eventDir, QStringLiteral("event-%1").arg(i + 1), row);
		auto *side = new QComboBox(row);
		side->addItem(T("SetupDlg.Left"), QStringLiteral("L"));
		side->addItem(T("SetupDlg.Right"), QStringLiteral("R"));
		side->setAccessibleName(T("SetupDlg.Side"));
		sides_[static_cast<std::size_t>(i)] = side;
		h->addWidget(logos_[static_cast<std::size_t>(i)], 1);
		h->addWidget(new QLabel(T("SetupDlg.Side"), row));
		h->addWidget(side);
		bf->addRow(T("SetupDlg.EventLogoN").arg(i + 1), row);
	}
	layout_ = enumCombo("SetupDlg.Layout.", {"corners", "beside", "row", "rotate", "under"}, brand);
	placement_ = enumCombo("SetupDlg.Placement.", {"both", "scorebug", "corner", "off"}, brand);
	corner_ = enumCombo("SetupDlg.Corner.", {"top-right", "top-left", "bottom-right", "bottom-left"}, brand);
	rotate_ = new QSpinBox(brand);
	rotate_->setRange(3, 120);
	bf->addRow(T("SetupDlg.LogoLayout"), layout_);
	bf->addRow(T("SetupDlg.ShowLogo"), placement_);
	bf->addRow(T("SetupDlg.Corner"), corner_);
	bf->addRow(T("SetupDlg.RotateEvery"), rotate_);
	v->addWidget(brand);

	auto *overlay = new QGroupBox(T("SetupDlg.Overlay"), host);
	auto *of = new QFormLayout(overlay);
	theme_ = enumCombo("Theme.", {"broadcast-dark", "broadcast-light", "team-colours", "minimal-bar", "arena-gold", "classic-led"},
			   overlay);
	animation_ = enumCombo("SetupDlg.Animation.", {"slide-flip", "fade", "none"}, overlay);
	size_ = new QSpinBox(overlay);
	size_->setRange(50, 150);
	size_->setSingleStep(5);
	size_->setSuffix(QStringLiteral("%"));
	of->addRow(T("SetupDlg.Theme"), theme_);
	of->addRow(T("SetupDlg.Animation"), animation_);
	of->addRow(T("SetupDlg.Size"), size_);
	v->addWidget(overlay);

	auto *scenes = new QGroupBox(T("SetupDlg.HideScenes"), host);
	auto *sv = new QVBoxLayout(scenes);
	auto *sceneHint = new QLabel(T("SetupDlg.HideScenes.Hint"), scenes);
	sceneHint->setWordWrap(true);
	sceneHint->setProperty("muted", true);
	sv->addWidget(sceneHint);
	hideScenes_ = new QListWidget(scenes);
	hideScenes_->setMaximumHeight(140);
	hideScenes_->setAccessibleName(T("SetupDlg.HideScenes"));
	sv->addWidget(hideScenes_);
	v->addWidget(scenes);

	auto *phone = new QGroupBox(T("SetupDlg.Phone"), host);
	auto *pf = new QFormLayout(phone);
	phoneOn_ = new QCheckBox(T("SetupDlg.Phone.Enable"), phone);
	pin_ = new QLineEdit(phone);
	pin_->setMaxLength(6);
	pin_->setValidator(new QRegularExpressionValidator(QRegularExpression(QStringLiteral("[0-9]{0,6}")), pin_));
	pin_->setEchoMode(QLineEdit::Password); // hidden; tick Show to read it
	auto *showPin = new QCheckBox(T("SetupDlg.Phone.ShowPin"), phone);
	connect(showPin, &QCheckBox::toggled, this,
		[this](bool on) { pin_->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password); });
	auto *pinRow = new QHBoxLayout();
	pinRow->addWidget(pin_, 1);
	pinRow->addWidget(showPin);
	auto *phoneHint = new QLabel(T("SetupDlg.Phone.Hint"), phone);
	phoneHint->setWordWrap(true);
	phoneHint->setProperty("muted", true);
	pf->addRow(QString(), phoneOn_);
	pf->addRow(T("SetupDlg.Phone.Pin"), pinRow);
	pf->addRow(QString(), phoneHint);
	v->addWidget(phone);
	connect(phoneOn_, &QCheckBox::toggled, this, [this](bool on) {
		pin_->setEnabled(on);
		if (on && pin_->text().size() < 4) // suggest a random PIN rather than 0000
			pin_->setText(QString::number(QRandomGenerator::global()->bounded(1000, 10000)));
	});
	v->addStretch(1);

	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(host);
	fitScrollWidth(scroll);
	root->addWidget(scroll, 1);

	message_ = new QLabel(this);
	message_->setWordWrap(true);
	root->addWidget(message_);

	auto *buttons = new QDialogButtonBox(this);
	QPushButton *cancel = buttons->addButton(T("Dlg.Cancel"), QDialogButtonBox::RejectRole);
	QPushButton *saveBtn = buttons->addButton(T("SetupDlg.Save"), QDialogButtonBox::AcceptRole);
	saveBtn->setDefault(true);
	saveBtn->setStyleSheet(QStringLiteral("QPushButton { background: %1; color: white; border: none; border-radius: %2px; "
					      "min-height: %3px; padding: 0 14px; }")
				       .arg(QLatin1String(color::dialogPrimary))
				       .arg(size::radius)
				       .arg(size::inputDialog));
	root->addWidget(buttons);
	uniformButtonHeights(this, size::buttonStandard);
	guardWheel(this);
	connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
	connect(saveBtn, &QPushButton::clicked, this, [this] {
		if (save())
			accept();
	});

	auto showMessage = [this](const QString &text, bool error) {
		message_->setText(text);
		message_->setStyleSheet(error ? QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)) : QString());
	};
	connect(teamA_, &TeamEditor::message, this, showMessage);
	connect(teamB_, &TeamEditor::message, this, showMessage);
	for (LogoPicker *p : logos_)
		connect(p, &LogoPicker::message, this, showMessage);

	load();
}

void MatchSetupDialog::load()
{
	const Event &e = c_->session().event();
	const MatchRecord &m = c_->session().currentMatch();
	title_->setText(QString::fromStdString(e.title));
	rules_->setRules(m.rules);
	followCourts_->setChecked(e.settings.followCourtChanges);
	teamA_->setTeam(m.teams.a);
	teamB_->setTeam(m.teams.b);
	const char defaultSides[] = {'L', 'L', 'R', 'R'};
	for (std::size_t i = 0; i < 4; ++i) {
		const bool has = i < e.logos.size();
		logos_[i]->setPath(has ? QString::fromStdString(e.logos[i].file) : QString());
		const char side = has ? e.logos[i].side : defaultSides[i];
		sides_[i]->setCurrentIndex(side == 'R' ? 1 : 0);
	}
	selectData(layout_, e.settings.logoLayout);
	selectData(placement_, e.settings.logoPlacement);
	selectData(corner_, e.settings.corner);
	rotate_->setValue(e.settings.rotateSeconds);
	selectData(theme_, e.settings.theme);
	selectData(animation_, e.settings.animation);
	size_->setValue(static_cast<int>(std::lround(e.settings.scale * 100)));

	hideScenes_->clear();
	char **names = obs_frontend_get_scene_names();
	for (char **n = names; n && *n; ++n) {
		auto *item = new QListWidgetItem(QString::fromUtf8(*n), hideScenes_);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		bool hidden = false;
		for (const auto &sc : e.settings.hideOnScenes)
			hidden |= sc == *n;
		item->setCheckState(hidden ? Qt::Checked : Qt::Unchecked);
	}
	bfree(names);
	pin_->setText(QString::fromStdString(e.settings.phoneScoring.pin));
	phoneOn_->setChecked(e.settings.phoneScoring.enabled);
	pin_->setEnabled(e.settings.phoneScoring.enabled);
}

bool MatchSetupDialog::save()
{
	QString why;
	if (!rules_->valid(&why)) {
		message_->setText(why);
		message_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)));
		return false;
	}
	const std::string title = title_->text().trimmed().toStdString();
	const Rules rules = rules_->rules();
	const Team a = teamA_->team(), b = teamB_->team();
	std::vector<EventLogo> logos;
	for (std::size_t i = 0; i < 4; ++i) {
		if (logos_[i]->path().isEmpty())
			continue;
		EventLogo l;
		l.file = logos_[i]->path().toStdString();
		l.side = sides_[i]->currentData().toString() == "R" ? 'R' : 'L';
		logos.push_back(l);
	}
	const std::string layout = dataOf(layout_), placement = dataOf(placement_), corner = dataOf(corner_);
	const std::string theme = dataOf(theme_), animation = dataOf(animation_);
	const int rotate = rotate_->value();
	const double scale = size_->value() / 100.0;
	const bool follow = followCourts_->isChecked();
	const std::string current = c_->session().event().currentMatchId;
	std::vector<std::string> hideOn;
	for (int i = 0; i < hideScenes_->count(); ++i)
		if (hideScenes_->item(i)->checkState() == Qt::Checked)
			hideOn.push_back(hideScenes_->item(i)->text().toStdString());
	const bool phoneOn = phoneOn_->isChecked();
	const std::string pin = pin_->text().toStdString();
	if (phoneOn && (pin.size() < 4 || pin.size() > 6)) {
		message_->setText(T("SetupDlg.Phone.PinInvalid"));
		message_->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(color::dangerText)));
		return false;
	}

	return c_->editEvent([&](Event &e) {
		e.title = title;
		e.logos = logos;
		e.settings.logoLayout = layout;
		e.settings.logoPlacement = placement;
		e.settings.corner = corner;
		e.settings.rotateSeconds = rotate;
		e.settings.theme = theme;
		e.settings.animation = animation;
		e.settings.scale = std::clamp(std::round(scale * 20.0) / 20.0, 0.5, 1.5);
		e.settings.followCourtChanges = follow;
		e.settings.hideOnScenes = hideOn;
		e.settings.phoneScoring.enabled = phoneOn;
		if (!pin.empty())
			e.settings.phoneScoring.pin = pin;
		if (MatchRecord *m = e.findMatch(current)) {
			m->rules = rules;
			m->teams.a = a;
			m->teams.b = b;
		}
	});
}

} // namespace rp::ui
