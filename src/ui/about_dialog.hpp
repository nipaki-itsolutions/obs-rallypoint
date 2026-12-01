// About Rallypoint: version, licence and links (source code, user guide, updates, issues).
#pragma once

#include <QDialog>

namespace rp::ui {

class AboutDialog : public QDialog {
	Q_OBJECT
public:
	explicit AboutDialog(QWidget *parent = nullptr);

	// Project home on GitHub; every other link is built from it.
	static const char *repoUrl();
	// Optional support link (Ko-fi), shared with Nameplate.
	static const char *supportUrl();
	// Developer (GitHub organisation).
	static const char *organisationUrl();
	// "Rallypoint 0.1.0 · OBS 33.0.3 · Windows 10 …" — pasted into bug reports.
	static QString versionInfo();
};

} // namespace rp::ui
