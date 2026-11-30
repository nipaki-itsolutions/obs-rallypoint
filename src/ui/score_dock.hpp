// The "Rallypoint" dock (docs/UI-HANDOFF.md §2). OBS draws the title bar.
#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class QButtonGroup;
class QCheckBox;
class QSpinBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;
class QSlider;
class QStackedWidget;
class QToolButton;
class QTreeWidget;
class QVBoxLayout;

namespace rp {
class Controller;
}

namespace rp::ui {

class TeamCard;

class ScoreDock : public QWidget {
	Q_OBJECT
public:
	explicit ScoreDock(Controller *controller, QWidget *parent = nullptr);
	QSize sizeHint() const override;

	// Shows "Resume match?" if the event was reopened mid-match. Call once OBS is up.
	void askResume();
	void setServerError(bool error);
	// OBS is exiting: close our prompt and dialogs so no Rallypoint window outlives the
	// frontend (open top-level windows were seen to stall OBS's browser/CEF teardown).
	void closeTransientWindows();

protected:
	void resizeEvent(QResizeEvent *e) override;
	void showEvent(QShowEvent *e) override;

private:
	void build();
	QWidget *buildScoreTall();
	QWidget *buildScoreWide();
	QWidget *buildQueue();
	QWidget *buildGraphics();
	QWidget *buildLog();

	void selectTab(int tab);
	void updateLayoutMode();
	void refreshAll();
	void refreshScore();
	void refreshQueue();
	void refreshGraphics();
	void refreshLog();
	void showFooter(const QString &text, bool error);
	void confirmReset();
	void openQueueDialog();
	void openSetupDialog();
	void exportCsv();
	void exportEvent();
	void reorderQueue(const QStringList &order);
	void importEvent();
	void confirmImport(const QString &title, int matches, int logos, bool phoneWasOn);
	void copyChapters();
	QString statusText() const;

	QPointer<Controller> c_;
	QList<QPointer<QWidget>> transient_; // resume prompt + dialogs we opened
	bool built_ = false;
	bool wide_ = false;
	int tab_ = 0;
	bool logDirty_ = true;
	QString lastBanner_;

	// Header
	QButtonGroup *tabGroup_ = nullptr;
	QWidget *tabRow_ = nullptr;
	QToolButton *overflow_ = nullptr;
	QToolButton *lock_ = nullptr;
	QLabel *serverError_ = nullptr;
	QStackedWidget *pages_ = nullptr; // 0 score tall, 1 queue, 2 graphics, 3 log, 4 score wide
	QLabel *footer_ = nullptr;

	// Score (tall)
	QPushButton *onAir_ = nullptr;
	QPushButton *undo_ = nullptr;
	QLabel *setLabel_ = nullptr;
	QLabel *rulesLabel_ = nullptr;
	QLabel *banner_ = nullptr;
	TeamCard *cardLeft_ = nullptr;
	TeamCard *cardRight_ = nullptr;
	QPushButton *swap_ = nullptr;
	QPushButton *endSet_ = nullptr;
	QPushButton *reset_ = nullptr;
	QLabel *history_ = nullptr;

	// Score (wide)
	TeamCard *wideLeft_ = nullptr;
	TeamCard *wideRight_ = nullptr;
	QLabel *wideSetLabel_ = nullptr;
	QLabel *wideBanner_ = nullptr;
	QPushButton *wideOnAir_ = nullptr;
	QPushButton *wideUndo_ = nullptr;
	QPushButton *wideSwap_ = nullptr;
	QSlider *wideSize_ = nullptr;
	QLabel *wideSizeLabel_ = nullptr;
	QPushButton *wideNext_ = nullptr;

	// Queue
	QListWidget *queueList_ = nullptr;
	QString queueSignature_; // what the queue rows currently show
	QPushButton *loadNext_ = nullptr;
	QLabel *queueEmpty_ = nullptr;

	// Graphics
	QComboBox *theme_ = nullptr;
	QComboBox *view_ = nullptr;
	QSlider *size_ = nullptr;
	QLabel *sizeLabel_ = nullptr;
	QList<QPushButton *> sizePresets_;
	QList<QPair<QString, QPushButton *>> toggles_;
	QLabel *phoneSteps_ = nullptr;
	QPushButton *phoneSetup_ = nullptr;
	QSlider *logoSize_ = nullptr;
	QLabel *logoSizeLabel_ = nullptr;
	QLabel *phoneInfo_ = nullptr;
	QPushButton *showPin_ = nullptr;
	QTimer *pinTimer_ = nullptr;
	QCheckBox *serverAutoHide_ = nullptr;
	QSpinBox *serverSeconds_ = nullptr;
	QLabel *phoneQr_ = nullptr;
	QString phoneQrUrl_; // URL the current QR image encodes

	// Log
	QLabel *logCount_ = nullptr;
	QTreeWidget *log_ = nullptr;
	QLabel *logEmpty_ = nullptr;
};

} // namespace rp::ui
