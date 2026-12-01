#pragma once

#include <QColor>
#include <QDialog>
#include <QIcon>
#include <QLabel>
#include <QWidget>

class QHBoxLayout;
class QPushButton;

namespace rp::ui {

// Single-line label that elides with "…" (Qt::ElideRight) and shows the full text as tooltip.
class ElidedLabel : public QLabel {
	Q_OBJECT
public:
	explicit ElidedLabel(QWidget *parent = nullptr);
	void setFullText(const QString &text);
	const QString &fullText() const { return full_; }
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	QString full_;
};

// Team colour strip: main colour (2 parts) + second colour (1 part). Horizontal or vertical.
class ColorStrip : public QWidget {
	Q_OBJECT
public:
	explicit ColorStrip(Qt::Orientation o, int thickness, QWidget *parent = nullptr);
	void setColors(const QColor &main, const QColor &second);

protected:
	void paintEvent(QPaintEvent *e) override;

private:
	Qt::Orientation orientation_;
	QColor main_{Qt::gray};
	QColor second_{Qt::white};
};

// A small filled circle pixmap, used for log-kind dots and status dots.
QPixmap dotPixmap(const QColor &c, int px);

// Drag handle: two columns of three dots, `px` tall (width px * 0.6). Transparent if !visible,
// so rows that can't be dragged keep the same alignment.
QPixmap gripPixmap(const QColor &c, int px, bool visible = true);

// Bold "undo" arrow (↶ drawn with a thick stroke: the font glyph is too thin to see at a glance),
// `px` square, `on` colour when enabled and `off` when disabled.
QIcon undoIcon(const QColor &on, const QColor &off, int px);

// Confirmation box that looks like QMessageBox but stays silent: on Windows, Qt plays the system
// alert "ding" for every QMessageBox, which would be heard on a live stream. Each button closes
// the dialog with its 1-based index as the result; Esc / the window's X give 0.
class QuietPrompt : public QDialog {
public:
	QuietPrompt(const QString &title, const QString &text, QWidget *parent);
	QPushButton *addButton(const QString &label);

private:
	QHBoxLayout *buttons_ = nullptr;
	int count_ = 0;
};

} // namespace rp::ui
