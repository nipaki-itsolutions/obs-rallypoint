// Match queue dialog (docs/UI-HANDOFF.md §3). Modeless. Edits a working copy of the
// queue; Apply/OK merge it into the live event (scores and logs stay engine-owned).
#pragma once

#include "model/event.hpp"

#include <QDialog>
#include <QPointer>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace rp {
class Controller;
}

namespace rp::ui {

class RulesEditor;
class TeamEditor;

class MatchQueueDialog : public QDialog {
	Q_OBJECT
public:
	MatchQueueDialog(Controller *controller, QWidget *parent = nullptr);

private:
	void rebuildList();
	void loadEditor();
	void storeEditor();
	void selectRow(int row);
	bool apply();
	bool isLive(int row) const;
	void addMatch();
	void moveSelected(int delta);
	void moveRow(int from, int to); // drag and drop
	void duplicateSelected();
	void deleteSelected();
	void updateButtons();
	QString statusTag(int row, QString *objectName) const;

	QPointer<Controller> c_;
	std::vector<MatchRecord> work_;
	int row_ = -1;
	bool loading_ = false;

	QListWidget *list_ = nullptr;
	QLabel *heading_ = nullptr;
	QLabel *tag_ = nullptr;
	QLabel *hint_ = nullptr;
	QWidget *editor_ = nullptr;
	QLabel *noSelection_ = nullptr;
	QLineEdit *round_ = nullptr;
	QLineEdit *time_ = nullptr;
	RulesEditor *rules_ = nullptr;
	TeamEditor *teamA_ = nullptr;
	TeamEditor *teamB_ = nullptr;
	QCheckBox *useEventLogos_ = nullptr;
	QCheckBox *showUpNext_ = nullptr;
	QPushButton *up_ = nullptr;
	QPushButton *down_ = nullptr;
	QPushButton *dup_ = nullptr;
	QPushButton *del_ = nullptr;
	QLabel *message_ = nullptr;
};

} // namespace rp::ui
