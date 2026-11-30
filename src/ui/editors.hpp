// Editors shared by the Match queue and Match setup dialogs.
#pragma once

#include "core/types.hpp"
#include "model/event.hpp"

#include <QGroupBox>
#include <QPointer>
#include <QPushButton>
#include <QWidget>

#include <filesystem>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QSpinBox;

namespace rp::ui {

// Colour swatch button that opens QColorDialog.
class ColorButton : public QPushButton {
	Q_OBJECT
public:
	explicit ColorButton(QWidget *parent = nullptr);
	void setColor(const QString &hex);
	QString color() const { return hex_; }
signals:
	void colorChanged(const QString &hex);

private:
	QString hex_ = QStringLiteral("#ffffff");
};

// Picks an image, validates it (≤ 10 MB, warns < 512 px), copies it into the event's
// assets/ folder on a worker thread, and stores the relative path.
class LogoPicker : public QWidget {
	Q_OBJECT
public:
	LogoPicker(const QString &label, std::filesystem::path eventDir, QString slugHint, QWidget *parent = nullptr);
	void setPath(const QString &relative);
	QString path() const { return path_; }
	void setSlugHint(const QString &hint) { slug_ = hint; }
signals:
	void pathChanged(const QString &relative);
	void message(const QString &text, bool error);

private:
	void choose();
	void showPath();

	std::filesystem::path eventDir_;
	QString slug_;
	QString path_;
	QPushButton *pick_ = nullptr;
	QPushButton *clear_ = nullptr;
	QLabel *name_ = nullptr;
};

class TeamEditor : public QGroupBox {
	Q_OBJECT
public:
	TeamEditor(const QString &title, std::filesystem::path eventDir, bool withShort, QWidget *parent = nullptr);
	void setTeam(const Team &t);
	Team team() const;
signals:
	void changed();
	void message(const QString &text, bool error);

private:
	QLineEdit *name_ = nullptr;
	QLineEdit *subtitle_ = nullptr;
	QLineEdit *short_ = nullptr;
	QComboBox *colourCount_ = nullptr; // 1 or 2 colours
	ColorButton *main_ = nullptr;
	ColorButton *second_ = nullptr;
	QFormLayout *form_ = nullptr;
	LogoPicker *logo1_ = nullptr;
	LogoPicker *logo2_ = nullptr;
	QPlainTextEdit *players_ = nullptr;
	bool loading_ = false;
};

class RulesEditor : public QWidget {
	Q_OBJECT
public:
	explicit RulesEditor(QWidget *parent = nullptr);
	void setRules(const Rules &r);
	Rules rules() const;
	bool valid(QString *why = nullptr) const;
signals:
	void changed();

private:
	void applyPreset(int index);
	void syncEnabled();

	QComboBox *preset_ = nullptr;
	QComboBox *bestOf_ = nullptr;
	QSpinBox *points_ = nullptr;
	QSpinBox *decider_ = nullptr;
	QSpinBox *timeouts_ = nullptr;
	QCheckBox *winBy2_ = nullptr;
	QSpinBox *switchEvery_ = nullptr;
	QSpinBox *cap_ = nullptr;
	QSpinBox *onCourt_ = nullptr;
	QLabel *error_ = nullptr;
	Rules base_ = indoorRules(); // keeps fields this editor doesn't show (TTO, switch-at-8…)
	bool loading_ = false;
};

} // namespace rp::ui
