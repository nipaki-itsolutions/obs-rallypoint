// One team's scoring card (docs/UI-HANDOFF.md §2 "Team card"). The card is bound to a
// court side; which team it shows follows leftTeam, so it flips on Swap sides.
#pragma once

#include "core/types.hpp"
#include "model/event.hpp"

#include <QFrame>
#include <QPointer>

class QComboBox;
class QLabel;
class QPushButton;

namespace rp {
class Controller;
}

namespace rp::ui {

class ElidedLabel;
class ColorStrip;

class TeamCard : public QFrame {
	Q_OBJECT
public:
	// compact = wide (bottom-docked) layout: no subtitle, −1 / Serve / T/O in one row.
	TeamCard(Controller *controller, bool compact, QWidget *parent = nullptr);

	void refresh(TeamId team, const Team &team_data, const MatchState &s, const Rules &rules, bool locked);
	QPushButton *plusButton() const { return plus_; }
	QPushButton *minusButton() const { return minus_; }
	QPushButton *serveButton() const { return serve_; }
	QPushButton *timeoutButton() const { return timeout_; }

private:
	QPointer<Controller> controller_;
	bool compact_;
	TeamId team_ = TeamId::A;
	ColorStrip *strip_ = nullptr;
	ElidedLabel *name_ = nullptr;
	ElidedLabel *subtitle_ = nullptr;
	QLabel *sets_ = nullptr;
	QLabel *serveIcon_ = nullptr;
	QLabel *points_ = nullptr;
	QPushButton *plus_ = nullptr;
	QPushButton *minus_ = nullptr;
	QPushButton *serve_ = nullptr;
	QPushButton *timeout_ = nullptr;
	QPushButton *cancelTimeout_ = nullptr; // give a mistaken timeout back
	QWidget *serverRow_ = nullptr;
	QComboBox *server_ = nullptr;
	QPushButton *showServer_ = nullptr;
	QPushButton *hideServer_ = nullptr;
	QWidget *tagRow_ = nullptr;
	std::vector<Player> serverChoices_;
	QString lastPlusStyle_;
};

} // namespace rp::ui
