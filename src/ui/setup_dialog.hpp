// Match setup dialog (docs/UI-HANDOFF.md §4): event, rules, teams, branding, overlay.
// Edits the current match and event settings; "Save and start match" applies them.
#pragma once

#include <QDialog>
#include <QPointer>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;

namespace rp {
class Controller;
}

namespace rp::ui {

class LogoPicker;
class RulesEditor;
class TeamEditor;

class MatchSetupDialog : public QDialog {
	Q_OBJECT
public:
	MatchSetupDialog(Controller *controller, QWidget *parent = nullptr);

private:
	void load();
	bool save();

	QPointer<Controller> c_;
	QLineEdit *title_ = nullptr;
	RulesEditor *rules_ = nullptr;
	QCheckBox *followCourts_ = nullptr;
	TeamEditor *teamA_ = nullptr;
	TeamEditor *teamB_ = nullptr;
	std::array<LogoPicker *, 4> logos_{};
	std::array<QComboBox *, 4> sides_{};
	QComboBox *layout_ = nullptr;
	QComboBox *placement_ = nullptr;
	QComboBox *corner_ = nullptr;
	QSpinBox *rotate_ = nullptr;
	QComboBox *theme_ = nullptr;
	QComboBox *animation_ = nullptr;
	QSpinBox *size_ = nullptr;
	QListWidget *hideScenes_ = nullptr;
	QCheckBox *phoneOn_ = nullptr;
	QLineEdit *pin_ = nullptr;
	QLabel *message_ = nullptr;
};

} // namespace rp::ui
