#include "widgets.hpp"

#include <algorithm>

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <QPixmap>

namespace rp::ui {

ElidedLabel::ElidedLabel(QWidget *parent) : QLabel(parent)
{
	setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void ElidedLabel::setFullText(const QString &text)
{
	if (text == full_)
		return;
	full_ = text;
	setText(text); // keeps accessibility name and size hint height correct
	setToolTip(text);
	update();
}

QSize ElidedLabel::minimumSizeHint() const
{
	return {fontMetrics().horizontalAdvance(QStringLiteral("W…")), QLabel::minimumSizeHint().height()};
}

void ElidedLabel::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setPen(palette().color(foregroundRole()));
	const QRect r = contentsRect();
	const QString shown = fontMetrics().elidedText(full_, Qt::ElideRight, r.width());
	p.drawText(r, static_cast<int>(alignment()) | Qt::TextSingleLine, shown);
}

ColorStrip::ColorStrip(Qt::Orientation o, int thickness, QWidget *parent) : QWidget(parent), orientation_(o)
{
	if (o == Qt::Horizontal)
		setFixedHeight(thickness);
	else
		setFixedWidth(thickness);
	setAttribute(Qt::WA_OpaquePaintEvent);
}

void ColorStrip::setColors(const QColor &main, const QColor &second)
{
	if (main == main_ && second == second_)
		return;
	main_ = main;
	second_ = second;
	update();
}

void ColorStrip::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const QRect r = rect();
	if (orientation_ == Qt::Horizontal) {
		const int split = r.width() * 2 / 3;
		p.fillRect(QRect(r.left(), r.top(), split, r.height()), main_);
		p.fillRect(QRect(r.left() + split, r.top(), r.width() - split, r.height()), second_);
	} else {
		const int split = r.height() * 2 / 3;
		p.fillRect(QRect(r.left(), r.top(), r.width(), split), main_);
		p.fillRect(QRect(r.left(), r.top() + split, r.width(), r.height() - split), second_);
	}
}

QPixmap dotPixmap(const QColor &c, int px)
{
	QPixmap pm(px * 2, px * 2);
	pm.setDevicePixelRatio(2.0);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(c);
	p.drawEllipse(QRectF(0, 0, px, px));
	return pm;
}

QPixmap gripPixmap(const QColor &c, int px, bool visible)
{
	const int w = std::max(6, px * 6 / 10);
	QPixmap pm(w * 2, px * 2);
	pm.setDevicePixelRatio(2.0);
	pm.fill(Qt::transparent);
	if (!visible)
		return pm;
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setPen(Qt::NoPen);
	p.setBrush(c);
	const qreal d = px / 6.0; // dot diameter
	for (int col = 0; col < 2; ++col)
		for (int row = 0; row < 3; ++row)
			p.drawEllipse(QRectF(col * (w - d), row * (px - d) / 2.0, d, d));
	return pm;
}

namespace {

QPixmap undoPixmap(const QColor &c, int px)
{
	QPixmap pm(px * 2, px * 2);
	pm.setDevicePixelRatio(2.0);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.scale(px / 24.0, px / 24.0); // drawn on a 24 x 24 grid
	// Shaft: from the arrowhead right, round the bend, back left along the bottom.
	QPainterPath shaft;
	shaft.moveTo(7, 9);
	shaft.lineTo(14.5, 9);
	shaft.cubicTo(18.6, 9, 21, 11.6, 21, 14.5);
	shaft.cubicTo(21, 17.4, 18.6, 20, 14.5, 20);
	shaft.lineTo(9, 20);
	p.setPen(QPen(c, 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(Qt::NoBrush);
	p.drawPath(shaft);
	// Arrowhead pointing left.
	QPainterPath head;
	head.moveTo(2, 9);
	head.lineTo(9, 3.5);
	head.lineTo(9, 14.5);
	head.closeSubpath();
	p.setPen(QPen(c, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
	p.setBrush(c);
	p.drawPath(head);
	return pm;
}

} // namespace

QIcon undoIcon(const QColor &on, const QColor &off, int px)
{
	QIcon icon;
	icon.addPixmap(undoPixmap(on, px), QIcon::Normal);
	icon.addPixmap(undoPixmap(on, px), QIcon::Active);
	icon.addPixmap(undoPixmap(off, px), QIcon::Disabled);
	return icon;
}

QuietPrompt::QuietPrompt(const QString &title, const QString &text, QWidget *parent) : QDialog(parent)
{
	setWindowTitle(title);
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(18, 18, 18, 14);
	root->setSpacing(16);
	auto *body = new QHBoxLayout();
	body->setSpacing(14);
	auto *icon = new QLabel(this);
	const int px = style()->pixelMetric(QStyle::PM_MessageBoxIconSize, nullptr, this);
	icon->setPixmap(style()->standardIcon(QStyle::SP_MessageBoxQuestion, nullptr, this).pixmap(px, px));
	icon->setAlignment(Qt::AlignTop);
	auto *label = new QLabel(text, this);
	label->setWordWrap(true);
	label->setMinimumWidth(280);
	label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	body->addWidget(icon);
	body->addWidget(label, 1);
	root->addLayout(body);
	buttons_ = new QHBoxLayout();
	buttons_->addStretch(1);
	root->addLayout(buttons_);
}

QPushButton *QuietPrompt::addButton(const QString &label)
{
	auto *b = new QPushButton(label, this);
	const int result = ++count_;
	connect(b, &QPushButton::clicked, this, [this, result] { done(result); });
	buttons_->addWidget(b);
	if (result == 1) {
		b->setDefault(true);
		b->setFocus();
	}
	return b;
}

} // namespace rp::ui
