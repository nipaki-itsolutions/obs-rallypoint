#include "about_dialog.hpp"

#include "obs/strings.hpp"
#include "style.hpp"

#include <obs.h>

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QUrl>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSysInfo>
#include <QTimer>
#include <QVBoxLayout>

#ifndef PLUGIN_VERSION
#define PLUGIN_VERSION "dev"
#endif

namespace rp::ui {

const char *AboutDialog::repoUrl()
{
	return "https://github.com/nipaki-itsolutions/obs-rallypoint";
}

const char *AboutDialog::supportUrl()
{
	return "https://ko-fi.com/nipaki";
}

const char *AboutDialog::organisationUrl()
{
	return "https://github.com/nipaki-itsolutions";
}

QString AboutDialog::versionInfo()
{
	return QStringLiteral("Rallypoint %1 · OBS %2 · %3")
		.arg(QStringLiteral(PLUGIN_VERSION), QString::fromUtf8(obs_get_version_string()),
		     QSysInfo::prettyProductName());
}

AboutDialog::AboutDialog(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(T("About.Title"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setAttribute(Qt::WA_DeleteOnClose);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(22, 20, 22, 16);
	root->setSpacing(size::space3);

	// Small muted section heading ("DEVELOPER", "SUPPORT RALLYPOINT").
	const auto heading = [this](const QString &text) {
		auto *l = new QLabel(text.toUpper(), this);
		l->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; font-weight: 800; letter-spacing: 1px;")
					 .arg(QString::fromLatin1(color::textMuted)));
		return l;
	};

	// Font in the style sheet too: OBS's theme styles QLabel, which overrides setFont().
	auto *name = new QLabel(QStringLiteral("RALLYPOINT"), this);
	const QFont nf = scoreFont(34, QFont::ExtraBold);
	name->setFont(nf);
	name->setStyleSheet(QStringLiteral("color: %1; font-family: \"%2\"; font-size: 34px; font-weight: 800;")
				    .arg(QString::fromLatin1(color::accent), nf.family()));
	root->addWidget(name);

	auto *tagline = new QLabel(T("About.Tagline"), this);
	QFont tf = tagline->font();
	tf.setBold(true);
	tagline->setFont(tf);
	root->addWidget(tagline);

	auto *version = new QLabel(T("About.Version").arg(QStringLiteral(PLUGIN_VERSION),
							  QString::fromUtf8(obs_get_version_string())),
				   this);
	version->setStyleSheet(QStringLiteral("color: %1;").arg(color::textMuted));
	version->setTextInteractionFlags(Qt::TextSelectableByMouse);
	root->addWidget(version);

	root->addSpacing(size::space2);
	auto *desc = new QLabel(T("About.Description"), this);
	desc->setWordWrap(true);
	root->addWidget(desc);

	auto *licence = new QLabel(T("About.Licence"), this);
	licence->setWordWrap(true);
	licence->setStyleSheet(QStringLiteral("color: %1;").arg(color::textMuted));
	root->addWidget(licence);

	// Links: open in the default browser only when clicked (the plugin itself never goes online).
	root->addSpacing(size::space2);
	const QString repo = QString::fromLatin1(repoUrl());
	const struct {
		const char *key;
		QString url;
	} links[] = {
		{"About.Link.Source", repo},
		{"About.Link.Guide", repo + QStringLiteral("/blob/main/docs/USER-GUIDE.md")},
		{"About.Link.Releases", repo + QStringLiteral("/releases")},
		{"About.Link.Issues", repo + QStringLiteral("/issues")},
		{"About.Link.Licence", repo + QStringLiteral("/blob/main/LICENSE")},
		{"About.Link.Notices", repo + QStringLiteral("/blob/main/THIRD-PARTY-NOTICES.md")},
	};
	for (const auto &l : links) {
		auto *a = new QLabel(QStringLiteral("<a href=\"%1\" style=\"color:%2; text-decoration:none;\">%3 ↗</a>")
					     .arg(l.url, QString::fromLatin1(color::accent), T(l.key).toHtmlEscaped()),
				     this);
		a->setTextFormat(Qt::RichText);
		a->setTextInteractionFlags(Qt::TextBrowserInteraction);
		a->setOpenExternalLinks(true);
		a->setToolTip(l.url);
		a->setCursor(Qt::PointingHandCursor);
		root->addWidget(a);
	}

	// Developer (same credit as Nameplate).
	root->addSpacing(size::space3);
	root->addWidget(heading(T("About.Developer.Heading")));
	const QString linkStyle = QStringLiteral("color:%1; text-decoration:none;").arg(QString::fromLatin1(color::accent));
	auto *dev = new QLabel(T("About.Developer").arg(
				       QStringLiteral("<a href=\"%1\" style=\"%2 font-weight:700;\">%3</a>")
					       .arg(QString::fromLatin1(organisationUrl()), linkStyle, QStringLiteral("NiPaKi IT Solutions"))),
			       this);
	dev->setTextFormat(Qt::RichText);
	dev->setWordWrap(true);
	dev->setTextInteractionFlags(Qt::TextBrowserInteraction);
	dev->setOpenExternalLinks(true);
	root->addWidget(dev);

	// Support (Ko-fi), as in Nameplate: optional, the plugin stays free either way.
	root->addSpacing(size::space3);
	root->addWidget(heading(T("About.Support.Heading")));
	auto *support = new QLabel(T("About.Support"), this);
	support->setWordWrap(true);
	root->addWidget(support);
	auto *kofi = new QPushButton(T("About.Support.Button"), this);
	kofi->setObjectName("kofi");
	kofi->setStyleSheet(QStringLiteral("QPushButton#kofi { background: %1; color: %2; border: none; border-radius: %3px;"
					   " font-weight: 800; padding: 0 16px; }")
				    .arg(QString::fromLatin1(color::accent), QString::fromLatin1(color::accentOn))
				    .arg(size::radius));
	kofi->setToolTip(QString::fromLatin1(supportUrl()));
	kofi->setCursor(Qt::PointingHandCursor);
	connect(kofi, &QPushButton::clicked, this, [] { QDesktopServices::openUrl(QUrl(QString::fromLatin1(supportUrl()))); });
	auto *kofiRow = new QHBoxLayout();
	kofiRow->addWidget(kofi);
	kofiRow->addStretch(1);
	root->addLayout(kofiRow);

	root->addSpacing(size::space3);
	auto *buttons = new QHBoxLayout();
	auto *copy = new QPushButton(T("About.CopyInfo"), this);
	copy->setToolTip(T("About.CopyInfo.Tip"));
	connect(copy, &QPushButton::clicked, this, [copy] {
		QApplication::clipboard()->setText(versionInfo());
		copy->setText(T("About.Copied"));
		QTimer::singleShot(2000, copy, [copy] { copy->setText(T("About.CopyInfo")); });
	});
	buttons->addWidget(copy);
	buttons->addStretch(1);
	auto *close = new QPushButton(T("About.Close"), this);
	close->setDefault(true);
	connect(close, &QPushButton::clicked, this, &QDialog::accept);
	buttons->addWidget(close);
	root->addLayout(buttons);

	uniformButtonHeights(this, size::buttonStandard);
	// 440 px wide: a strut sets the layout's minimum width (setFixedWidth was overridden by the
	// size constraint below), and the layout's minimum size is enforced so the wrapped
	// paragraphs get their full height and the bottom buttons are never cut off.
	root->addStrut(440 - 22 - 22);
	root->setSizeConstraint(QLayout::SetMinimumSize);
}

} // namespace rp::ui
