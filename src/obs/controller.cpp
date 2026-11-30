#include "controller.hpp"

#include "model/overlay_state.hpp"
#include "model/serialize.hpp"
#include "persist/file_io.hpp"
#include "strings.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QHostAddress>
#include <QPointer>
#include <QUdpSocket>
#include <QMetaObject>
#include <QNetworkInterface>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace fs = std::filesystem;

namespace rp {

namespace {

std::string phoneSignature(const Settings &s); // defined with the server helpers below

fs::path moduleConfigPath(const char *file)
{
	char *p = obs_module_config_path(file);
	fs::path out = p ? fs::u8path(p) : fs::path(file);
	bfree(p);
	return out;
}

LogTexts localizedLogTexts()
{
	auto t = [](const char *key) { return std::string(obs_module_text(key)); };
	LogTexts x;
	x.point = t("LogText.Point");
	x.pointCourtChange = t("LogText.PointCourtChange");
	x.pointTechnicalTimeout = t("LogText.PointTechnicalTimeout");
	x.removePoint = t("LogText.RemovePoint");
	x.setWon = t("LogText.SetWon");
	x.setEndedManually = t("LogText.SetEndedManually");
	x.matchWon = t("LogText.MatchWon");
	x.timeout = t("LogText.Timeout");
	x.cancelTimeout = t("LogText.CancelTimeout");
	x.serve = t("LogText.Serve");
	x.toss = t("LogText.Toss");
	x.swapSides = t("LogText.SwapSides");
	x.reset = t("LogText.Reset");
	x.load = t("LogText.Load");
	x.undo = t("LogText.Undo");
	x.server = t("LogText.Server");
	return x;
}

// Seconds of output time for an active streaming/recording output, or -1.
double outputSeconds(obs_output_t *out)
{
	if (!out)
		return -1;
	double t = -1;
	if (obs_output_active(out)) {
		obs_video_info ovi{};
		if (obs_get_video_info(&ovi) && ovi.fps_num > 0)
			t = static_cast<double>(obs_output_get_total_frames(out)) * ovi.fps_den / ovi.fps_num;
	}
	obs_output_release(out);
	return t;
}

const char *const kVisKeys[] = {"onAir",      "scoreboard",  "setScores",   "fullScoreboard", "autoBanner",
				"timeoutTag", "eventLogos", "rotateLogos", "logoCard",       "serverTag"};

bool *visField(Visibility &v, const QString &key)
{
	if (key == "onAir") return &v.onAir;
	if (key == "scoreboard") return &v.scoreboard;
	if (key == "setScores") return &v.setScores;
	if (key == "fullScoreboard") return &v.fullScoreboard;
	if (key == "autoBanner") return &v.autoBanner;
	if (key == "timeoutTag") return &v.timeoutTag;
	if (key == "eventLogos") return &v.eventLogos;
	if (key == "rotateLogos") return &v.rotateLogos;
	if (key == "logoCard") return &v.logoCard;
	if (key == "serverTag") return &v.serverTag;
	return nullptr;
}

} // namespace

Controller::Controller(QObject *parent) : QObject(parent)
{
	const fs::path prefs = moduleConfigPath("prefs.json");
	std::error_code ec;
	fs::create_directories(prefs.parent_path(), ec);
	loadPrefs();
	prefsSaver_ = std::make_unique<Autosaver>(prefs);
}

Controller::~Controller()
{
	shutdown();
}

void Controller::shutdown()
{
	shuttingDown_ = true;
	joinIo(); // an export / import in progress finishes writing before OBS unloads us
	const bool wasRunning = server_.running();
	server_.setActionHandler({});
	server_.setClientsHandler({});
	server_.stop();
	if (wasRunning)
		blog(LOG_INFO, "[rallypoint] overlay server stopped");
	flush();
}

bool Controller::open(const fs::path &eventFile, QString *error)
{
	auto onSaveError = saveErrorHandler();

	std::string err;
	session_ = Session::open(eventFile, &err, onSaveError);
	bool ok = static_cast<bool>(session_);
	if (!ok) {
		// Never overwrite a file we couldn't read: score into a sibling file instead.
		blog(LOG_ERROR, "[rallypoint] cannot open event file '%s': %s", eventFile.u8string().c_str(),
		     err.c_str());
		const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
		const fs::path fallback = eventFile.parent_path() / ("event-recovered-" + std::to_string(stamp) + ".json");
		session_ = std::make_unique<Session>(makeDefaultEvent(), fallback, onSaveError);
		session_->save();
		if (error)
			*error = QString::fromStdString(err);
	}
	session_->setLogTexts(localizedLogTexts());
	session_->setClock(makeClock());

	// Every change in the session or the graphics settings is pushed to the overlays.
	connect(this, &Controller::stateChanged, this, &Controller::publish, Qt::UniqueConnection);
	connect(this, &Controller::graphicsChanged, this, &Controller::publish, Qt::UniqueConnection);
	QString serverError;
	const bool srvOk = startServer(&serverError);
	if (!srvOk)
		blog(LOG_WARNING, "[rallypoint] overlay server not started: %s", serverError.toUtf8().constData());

	emit stateChanged();
	emit graphicsChanged();
	return ok;
}

Autosaver::ErrorFn Controller::saveErrorHandler()
{
	return [this](const std::string &msg) {
		// Called on the autosave thread: hop to the UI thread.
		const QString m = QString::fromStdString(msg);
		QMetaObject::invokeMethod(this, [this, m]() { emit saveFailed(m); }, Qt::QueuedConnection);
	};
}

// --- Export / import --------------------------------------------------------------------

void Controller::joinIo()
{
	if (io_.joinable())
		io_.join();
}

bool Controller::runIo(std::function<std::function<void()>()> work)
{
	if (ioBusy_ || shuttingDown_)
		return false;
	joinIo(); // the previous job has finished (ioBusy_ is false): returns at once
	ioBusy_ = true;
	QPointer<Controller> self(this);
	io_ = std::thread([self, work = std::move(work)]() {
		std::function<void()> done = work();
		// QCoreApplication as context: it lives on the UI thread for as long as OBS runs.
		QMetaObject::invokeMethod(
			QCoreApplication::instance(),
			[self, done = std::move(done)]() {
				if (!self)
					return;
				self->ioBusy_ = false;
				if (!self->shuttingDown_ && done)
					done();
			},
			Qt::QueuedConnection);
	});
	return true;
}

void Controller::exportEvent(const QString &file)
{
	if (!session_)
		return;
	const Event event = session_->event();
	const fs::path dir = session_->eventDir();
	const fs::path out = fs::u8path(file.toStdString());
	const bool started = runIo([this, event, dir, out]() -> std::function<void()> {
		std::vector<std::string> missing;
		std::string err;
		const auto text = buildEventPackage(event, dir, &missing, &err);
		const bool ok = text && writeFileAtomic(out, *text, &err);
		const int logos = static_cast<int>(referencedAssets(event).size() - missing.size());
		const int lost = static_cast<int>(missing.size());
		const QString why = QString::fromStdString(err);
		return [this, ok, logos, lost, why]() {
			QString msg = ok ? T("Transfer.Exported").arg(logos) : T("Transfer.ExportFailed").arg(why);
			if (ok && lost > 0)
				msg += QStringLiteral(" ") + T("Transfer.MissingLogos").arg(lost);
			emit exportFinished(ok, msg);
		};
	});
	if (!started)
		emit exportFinished(false, T("Transfer.Busy"));
}

void Controller::prepareImport(const QString &file)
{
	const fs::path in = fs::u8path(file.toStdString());
	const bool started = runIo([this, in]() -> std::function<void()> {
		std::string err;
		std::error_code ec;
		std::shared_ptr<EventPackage> pkg;
		const auto size = fs::file_size(in, ec);
		if (ec) {
			err = ec.message();
		} else if (size > kPackageMaxBytes) {
			err = "the file is larger than 100 MB";
		} else if (auto text = readFile(in, &err)) {
			if (auto p = parseEventPackage(*text, &err))
				pkg = std::make_shared<EventPackage>(std::move(*p));
		}
		const QString why = QString::fromStdString(err);
		return [this, pkg, why]() {
			pendingImport_ = pkg;
			if (!pkg) {
				emit importFinished(false, T("Transfer.ImportFailed").arg(why));
				return;
			}
			emit importReady(QString::fromStdString(pkg->event.title), static_cast<int>(pkg->event.matches.size()),
					 static_cast<int>(pkg->assets.size()), pkg->phoneScoringWasOn);
		};
	});
	if (!started)
		emit importFinished(false, T("Transfer.Busy"));
}

void Controller::cancelImport()
{
	pendingImport_.reset();
}

void Controller::confirmImport()
{
	if (!pendingImport_ || !session_)
		return;
	std::shared_ptr<EventPackage> pkg = std::move(pendingImport_);
	const fs::path dir = session_->eventDir();
	const std::string current = session_->serialize();
	const std::string stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString();
	const bool started = runIo([this, pkg, dir, current, stamp]() -> std::function<void()> {
		std::string err;
		const auto backup = backupEvent(dir, current, stamp, &err);
		const bool ok = backup && writePackageAssets(*pkg, dir, &err);
		const QString why = QString::fromStdString(err);
		return [this, pkg, ok, why, backup, current]() {
			if (!ok) {
				emit importFinished(false, T("Transfer.ImportFailed").arg(why));
				return;
			}
			// Anything scored while the backup was written goes into the backup as well.
			const std::string latest = session_->serialize();
			const fs::path file = session_->eventFile();
			session_.reset(); // joins its autosaver: nothing else writes event.json now
			auto s = std::make_unique<Session>(std::move(pkg->event), file, saveErrorHandler());
			s->save();
			adoptSession(std::move(s));
			const fs::path backupDir = *backup;
			if (latest != current)
				runIo([latest, backupDir]() -> std::function<void()> {
					writeFileAtomic(backupDir / "event.json", latest);
					return {};
				});
			emit importFinished(true, T("Transfer.Imported").arg(QString::fromStdString(backupDir.u8string())));
		};
	});
	if (!started)
		emit importFinished(false, T("Transfer.Busy"));
}

void Controller::adoptSession(std::unique_ptr<Session> s)
{
	session_ = std::move(s);
	session_->setLogTexts(localizedLogTexts());
	session_->setClock(makeClock());
	server_.setEventDir(session_->eventDir());
	if (phoneSignature(session_->event().settings) != serverSignature_)
		startServer();
	setCurrentScene(currentScene_);
	emit stateChanged();
	emit graphicsChanged();
}

// --- Overlay server ---------------------------------------------------------------------

namespace {

fs::path moduleDataDir(const char *sub)
{
	const char *base = obs_get_module_data_path(obs_current_module());
	return base ? fs::u8path(base) / sub : fs::path(sub);
}

std::string phoneSignature(const Settings &s)
{
	return (s.phoneScoring.enabled ? "1:" : "0:") + s.phoneScoring.pin;
}

} // namespace

bool Controller::startServer(QString *error)
{
	ServerConfig cfg;
	cfg.themesDir = moduleDataDir("themes");
	cfg.phoneDir = moduleDataDir("phone");
	cfg.eventDir = session_->eventDir();
	const Settings &st = session_->event().settings;
	cfg.phoneEnabled = st.phoneScoring.enabled;
	cfg.pin = st.phoneScoring.pin;
	serverSignature_ = phoneSignature(st);

	server_.setActionHandler([this](const Json &msg) {
		// Server thread → UI thread. Dropped automatically if the controller is gone.
		QMetaObject::invokeMethod(
			this,
			[this, msg]() {
				QString why;
				if (!handleRemote(msg, &why))
					blog(LOG_INFO, "[rallypoint] remote action rejected: %s", why.toUtf8().constData());
			},
			Qt::QueuedConnection);
	});
	server_.setClientsHandler([this](int overlays) {
		QMetaObject::invokeMethod(
			this,
			[this, overlays]() {
				peakOverlays_ = std::max(peakOverlays_, overlays);
				const bool lost = peakOverlays_ > 0 && overlays == 0;
				if (lost != overlayLost_) {
					overlayLost_ = lost;
					emit serverStatusChanged();
				}
			},
			Qt::QueuedConnection);
	});

	std::string err;
	const bool ok = server_.start(cfg, &err);
	if (ok) {
		blog(LOG_INFO, "[rallypoint] overlay server on %s:%d%s", server_.host().c_str(), server_.port(),
		     cfg.phoneEnabled ? " (phone scoring on, LAN)" : "");
		publish();
	} else if (error) {
		*error = QString::fromStdString(err);
	}
	emit serverStatusChanged();
	return ok;
}

QString Controller::overlayUrl(const QString &view) const
{
	return QString::fromStdString(server_.overlayUrl(view.toStdString()));
}

QStringList Controller::phoneUrls() const
{
	if (!server_.running() || !session_->event().settings.phoneScoring.enabled)
		return {};

	// The address Windows uses for this PC's normal network: ask the routing table which local
	// address a connection to the internet would use. A UDP "connect" only picks the route,
	// it sends nothing (192.0.2.1 is a documentation address that is never contacted anyway).
	QString routed;
	{
		QUdpSocket probe;
		probe.connectToHost(QHostAddress(QStringLiteral("192.0.2.1")), 9);
		if (probe.waitForConnected(200))
			routed = probe.localAddress().toString();
		probe.abort();
	}

	auto isPrivate = [](quint32 v) { return (v >> 24) == 10 || (v >> 16) == 0xC0A8 || (v >> 20) == 0xAC1; };
	// Adapters a phone can never reach: virtual switches (Hyper-V / WSL / Docker), VM host-only
	// networks, VPN tunnels.
	auto isVirtual = [](const QNetworkInterface &nif) {
		if (nif.type() == QNetworkInterface::Virtual || nif.type() == QNetworkInterface::Loopback)
			return true;
		const QString n = nif.humanReadableName().toLower();
		static const char *const kVirtual[] = {"vethernet", "hyper-v", "wsl",     "virtualbox", "vmware", "vmnet",
						       "docker",    "tailscale", "zerotier", "vpn",        "tap-",   "loopback"};
		for (const char *k : kVirtual)
			if (n.contains(QLatin1String(k)))
				return true;
		return false;
	};

	struct Candidate {
		QString ip;
		int rank; // lower = better
	};
	std::vector<Candidate> found;
	for (const QNetworkInterface &nif : QNetworkInterface::allInterfaces()) {
		const auto flags = nif.flags();
		if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
		    (flags & QNetworkInterface::IsLoopBack))
			continue;
		const bool virt = isVirtual(nif);
		for (const QNetworkAddressEntry &e : nif.addressEntries()) {
			const QHostAddress addr = e.ip();
			if (addr.protocol() != QAbstractSocket::IPv4Protocol || !isPrivate(addr.toIPv4Address()))
				continue;
			const QString ip = addr.toString();
			int rank = 2;                     // a real adapter
			if (ip == routed)
				rank = 0;                 // the PC's main network: best guess for the phone
			else if (ip.startsWith(QLatin1String("192.168.137.")))
				rank = 3;                 // Windows mobile hotspot: only if the phone uses it
			if (virt)
				rank = 9;                 // never reachable from a phone
			found.push_back({ip, rank});
		}
	}
	std::stable_sort(found.begin(), found.end(), [](const Candidate &x, const Candidate &y) { return x.rank < y.rank; });

	QStringList urls;
	for (const Candidate &c : found)
		if (c.rank < 9)
			urls << QStringLiteral("http://%1:%2/phone").arg(c.ip).arg(server_.port());
	return urls;
}

QString Controller::phoneUrl() const
{
	const QStringList urls = phoneUrls();
	return urls.isEmpty() ? QString() : urls.front();
}

Json Controller::currentState() const
{
	Visibility v = vis_;
	if (sceneHidden_)
		v.onAir = false; // masks every graphic; the dock's ON AIR toggle is untouched
	Json st = overlayState(session_->event(), session_->engine(), v);
	Json &m = st["match"];
	m.set("technicalTimeout", ttoActive_);
	return st;
}

void Controller::publish()
{
	if (!session_)
		return;
	const Json st = currentState();
	server_.publishState(st);
	emit published(QString::fromStdString(st.dump()));
}

void Controller::publishEngineEvents(const Result &r)
{
	for (const auto &ev : r.events)
		server_.publishEvent(eventMessage(ev, session_->engine().info()));
}

bool Controller::handleRemote(const Json &msg, QString *why)
{
	auto fail = [why](const QString &text) {
		if (why)
			*why = text;
		return false;
	};
	const std::string name = msg["action"].asString();
	if (auto action = actionFromJson(msg)) {
		const Result r = apply(*action);
		return r.ok ? true : fail(rejectText(r.reason));
	}
	if (name == "point" || name == "removePoint" || name == "setServe" || name == "timeout" || name == "setServer")
		return fail(QStringLiteral("%1 needs \"team\": \"A\"|\"B\" (or \"side\": \"left\"|\"right\")")
				    .arg(QString::fromStdString(name)));
	if (name == "loadNextMatch") {
		const Result r = loadNextMatch();
		return r.ok ? true : fail(rejectText(r.reason));
	}
	if (name == "setVisible") {
		const QString key = QString::fromStdString(msg["graphic"].asString());
		if (!msg["visible"].isBool() || key.isEmpty())
			return fail(QStringLiteral("setVisible needs graphic and visible"));
		static const char *const keys[] = {"onAir",      "scoreboard", "setScores",   "fullScoreboard", "autoBanner",
						   "timeoutTag", "eventLogos", "rotateLogos", "logoCard",       "serverTag"};
		if (std::none_of(std::begin(keys), std::end(keys), [&](const char *k) { return key == k; }))
			return fail(QStringLiteral("unknown graphic"));
		setVisible(key, msg["visible"].asBool());
		return true;
	}
	if (name == "setScale") {
		if (!msg["value"].isNumber())
			return fail(QStringLiteral("setScale needs value"));
		setScale(msg["value"].asNumber());
		return true;
	}
	if (name == "setTheme") {
		setTheme(QString::fromStdString(msg["id"].asString()));
		return true;
	}
	return fail(QStringLiteral("unknown action"));
}

MatchEngine::Clock Controller::makeClock()
{
	double base = 0;
	for (const auto &e : session_->engine().log())
		base = std::max(base, e.t);
	const auto start = std::chrono::steady_clock::now();
	return [base, start]() {
		LogTime lt;
		double t = -1;
		if (obs_frontend_streaming_active())
			t = outputSeconds(obs_frontend_get_streaming_output());
		if (t < 0 && obs_frontend_recording_active())
			t = outputSeconds(obs_frontend_get_recording_output());
		if (t < 0)
			t = base + std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
		lt.t = t;
		lt.wall = isoUtcNow();
		return lt;
	};
}

TeamId Controller::teamAt(Side side) const
{
	const TeamId left = state().leftTeam;
	return side == Side::Left ? left : other(left);
}

Result Controller::apply(const Action &action)
{
	const Result r = session_->apply(action);
	if (r.ok && action.type == ActionType::SetServer) {
		vis_.serverTagShowId += 1; // picking a server shows the tag (points never do)
		vis_.serverTagHeld = false;
	}
	if (r.ok)
		afterAccepted(r);
	else
		emit rejected(rejectText(r.reason));
	return r;
}

Result Controller::applySide(ActionType type, Side side)
{
	Action a;
	a.type = type;
	a.team = teamAt(side);
	return apply(a);
}

Result Controller::loadNextMatch()
{
	const Result r = session_->loadNextMatch();
	if (r.ok)
		afterAccepted(r);
	else
		emit rejected(rejectText(r.reason));
	return r;
}

Result Controller::loadMatch(const QString &id)
{
	const Result r = session_->loadMatch(id.toStdString());
	if (r.ok)
		afterAccepted(r);
	else
		emit rejected(rejectText(r.reason));
	return r;
}

bool Controller::editEvent(const std::function<void(Event &)> &edit)
{
	const bool ok = session_->editEvent(edit);
	if (ok) {
		server_.setEventDir(session_->eventDir());
		setCurrentScene(currentScene_);
		if (phoneSignature(session_->event().settings) != serverSignature_)
			startServer();
		emit stateChanged();
		emit graphicsChanged();
	}
	return ok;
}

void Controller::afterAccepted(const Result &r)
{
	publishEngineEvents(r);
	ttoActive_ = false;
	for (const auto &ev : r.events) {
		if (ev.name == EventName::TechnicalTimeout)
			ttoActive_ = true;
		emit engineEvent(static_cast<int>(ev.name), ev.team ? static_cast<int>(*ev.team) : -1);
	}
	emit stateChanged();
}

void Controller::resolveResume(bool resume)
{
	if (!session_)
		return;
	session_->clearResumePrompt();
	if (!resume)
		apply(Action::resetMatch()); // still undoable
}

// --- Graphics -------------------------------------------------------------------

void Controller::setVisible(const QString &key, bool visible)
{
	bool *f = visField(vis_, key);
	if (!f || *f == visible)
		return;
	*f = visible;
	savePrefs();
	emit graphicsChanged();
}

void Controller::toggleOnAir()
{
	setVisible("onAir", !vis_.onAir);
}

void Controller::setScale(double scale)
{
	const double v = std::clamp(std::round(scale * 20.0) / 20.0, 0.5, 1.5);
	if (std::abs(session_->event().settings.scale - v) < 1e-9)
		return;
	editEvent([v](Event &e) { e.settings.scale = v; });
}

void Controller::stepScale(int deltaPercent)
{
	setScale(session_->event().settings.scale + deltaPercent / 100.0);
}

void Controller::setTheme(const QString &id)
{
	static const char *const kThemes[] = {"broadcast-dark", "broadcast-light", "team-colours",
					      "minimal-bar",    "arena-gold",      "classic-led"};
	const std::string s = id.toStdString();
	if (std::none_of(std::begin(kThemes), std::end(kThemes), [&](const char *t) { return s == t; }))
		return;
	if (session_->event().settings.theme == s)
		return;
	editEvent([s](Event &e) { e.settings.theme = s; });
}

void Controller::setCurrentScene(const QString &name)
{
	currentScene_ = name;
	bool hidden = false;
	for (const auto &sc : session_->event().settings.hideOnScenes)
		hidden |= QString::fromStdString(sc) == name;
	if (hidden == sceneHidden_)
		return;
	sceneHidden_ = hidden;
	emit graphicsChanged();
}

void Controller::setView(const QString &view)
{
	const std::string s = view == "endline" ? "endline" : "side";
	if (session_->event().settings.view == s)
		return;
	editEvent([s](Event &e) { e.settings.view = s; });
}

// --- Dock state -----------------------------------------------------------------

void Controller::setLocked(bool locked)
{
	if (locked_ == locked)
		return;
	locked_ = locked;
	savePrefs();
	emit dockStateChanged();
}

void Controller::setLastTab(int tab)
{
	if (lastTab_ == tab)
		return;
	lastTab_ = tab;
	savePrefs();
}

void Controller::flush()
{
	if (session_)
		session_->flush();
	if (prefsSaver_)
		prefsSaver_->flush();
}

QString Controller::rejectText(Reject r)
{
	return T((std::string("Reject.") + str(r)).c_str());
}

// --- Prefs (plugin config, not the event file) ----------------------------------

void Controller::loadPrefs()
{
	const auto text = readFile(moduleConfigPath("prefs.json"));
	if (!text)
		return;
	const auto j = Json::parse(*text);
	if (!j)
		return;
	const Json &v = (*j)["visibility"];
	for (const char *key : kVisKeys)
		if (bool *f = visField(vis_, key))
			*f = v[key].asBool(*f);
	locked_ = (*j)["locked"].asBool(false);
	lastTab_ = std::clamp((*j)["lastTab"].asInt(0), 0, 3);
	const int secs = v["serverTagSeconds"].asInt(0);
	vis_.serverTagSeconds = secs <= 0 ? 0 : std::clamp(secs, 3, 30);
	vis_.logoScale = std::clamp(std::round(v["logoScale"].asNumber(1.0) * 20.0) / 20.0, 0.5, 2.0);
}

void Controller::showServerTag()
{
	vis_.serverTag = true;
	vis_.serverTagShowId += 1;
	vis_.serverTagHeld = false;
	savePrefs();
	emit graphicsChanged();
}

void Controller::hideServerTag()
{
	vis_.serverTagHideId += 1;
	vis_.serverTagHeld = true;
	emit graphicsChanged();
}

void Controller::setServerTagSeconds(int seconds)
{
	const int s = seconds <= 0 ? 0 : std::clamp(seconds, 3, 30);
	if (vis_.serverTagSeconds == s)
		return;
	vis_.serverTagSeconds = s;
	savePrefs();
	emit graphicsChanged();
}

void Controller::setLogoScale(double scale)
{
	const double s = std::clamp(std::round(scale * 20.0) / 20.0, 0.5, 2.0);
	if (std::abs(vis_.logoScale - s) < 1e-9)
		return;
	vis_.logoScale = s;
	savePrefs();
	emit graphicsChanged();
}

void Controller::savePrefs()
{
	if (!prefsSaver_)
		return;
	Json j = Json::object();
	Json v = Json::object();
	for (const char *key : kVisKeys)
		if (bool *f = visField(vis_, key))
			v.set(key, *f);
	v.set("serverTagSeconds", vis_.serverTagSeconds);
	v.set("logoScale", vis_.logoScale);
	j.set("visibility", std::move(v));
	j.set("locked", locked_);
	j.set("lastTab", lastTab_);
	prefsSaver_->submit(j.dump(2));
}

} // namespace rp
