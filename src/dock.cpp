/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "dock.hpp"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QUrl>
#include <QVBoxLayout>

#include <obs-module.h>
#include <plugin-support.h>
#include <util/platform.h>

static const char *kServiceName = "Powrstream";

// Servers the dock can sign in to (the first is the default).
static const struct {
	const char *label, *url;
} kServers[] = {
	{"powr.stream", "https://powr.stream/live"},
	{"powr.stream (development)", "https://powr.stream/dev"},
};

static QString configFile()
{
	char *p = obs_module_config_path("powrstream.json");
	QString s = QString::fromUtf8(p);
	bfree(p);
	return s;
}

PowrstreamDock::PowrstreamDock(QWidget *parent) : QWidget(parent)
{
	auto *root = new QVBoxLayout(this);
	pages = new QStackedWidget(this);
	root->addWidget(pages);

	// Signed out.
	auto *out = new QWidget(pages);
	auto *ol = new QVBoxLayout(out);
	auto *intro = new QLabel(
		QStringLiteral(
			"Go live everywhere from OBS: sign in to Powrstream (or create your account) in your browser."),
		out);
	intro->setWordWrap(true);
	ol->addWidget(intro);
	signInButton = new QPushButton(QStringLiteral("Sign in to Powrstream"), out);
	ol->addWidget(signInButton);
	server = new QComboBox(out);
	for (const auto &s : kServers)
		server->addItem(QString::fromUtf8(s.label), QString::fromUtf8(s.url));
	ol->addWidget(server);
	ol->addStretch();
	pages->addWidget(out);

	// Signed in.
	auto *in = new QWidget(pages);
	auto *il = new QVBoxLayout(in);
	who = new QLabel(in);
	who->setWordWrap(true);
	il->addWidget(who);
	auto *row = new QHBoxLayout();
	channels = new QComboBox(in);
	channels->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	refreshButton = new QPushButton(QStringLiteral("↻"), in);
	refreshButton->setToolTip(QStringLiteral("Reload the channels"));
	row->addWidget(channels);
	row->addWidget(refreshButton);
	il->addLayout(row);
	auto *row2 = new QHBoxLayout();
	newButton = new QPushButton(QStringLiteral("New channel"), in);
	pageButton = new QPushButton(QStringLiteral("Destinations…"), in);
	pageButton->setToolTip(QStringLiteral("Open the channel in Powrstream to add or change where it streams"));
	row2->addWidget(newButton);
	row2->addWidget(pageButton);
	il->addLayout(row2);
	channelState = new QLabel(in);
	channelState->setWordWrap(true);
	channelState->setTextFormat(Qt::RichText);
	il->addWidget(channelState);
	auto *row3 = new QHBoxLayout();
	liveButton = new QPushButton(QStringLiteral("Go live"), in);
	stopButton = new QPushButton(QStringLiteral("Stop"), in);
	row3->addWidget(liveButton);
	row3->addWidget(stopButton);
	il->addLayout(row3);
	stopWithStream = new QCheckBox(QStringLiteral("Stop the Powrstream channel when I stop streaming"), in);
	stopWithStream->setChecked(true);
	il->addWidget(stopWithStream);
	auto *row4 = new QHBoxLayout();
	overlayButton = new QPushButton(QStringLiteral("Add chat to my scene"), in);
	chatButton = new QPushButton(QStringLiteral("Open chat"), in);
	row4->addWidget(overlayButton);
	row4->addWidget(chatButton);
	il->addLayout(row4);
	// The channel's chat, at the bottom (it takes the room left).
	chat = new ChatView(&api, in);
	il->addWidget(chat, 1);
	signOutButton = new QPushButton(QStringLiteral("Sign out"), in);
	signOutButton->setFlat(true);
	il->addWidget(signOutButton);
	pages->addWidget(in);

	status = new QLabel(this);
	status->setWordWrap(true);
	root->addWidget(status);

	connect(signInButton, &QPushButton::clicked, this, &PowrstreamDock::signIn);
	connect(refreshButton, &QPushButton::clicked, this, &PowrstreamDock::loadChannels);
	connect(newButton, &QPushButton::clicked, this, &PowrstreamDock::newChannel);
	connect(pageButton, &QPushButton::clicked, this, &PowrstreamDock::openChannelPage);
	connect(liveButton, &QPushButton::clicked, this, &PowrstreamDock::goLive);
	connect(stopButton, &QPushButton::clicked, this, &PowrstreamDock::stopClicked);
	connect(overlayButton, &QPushButton::clicked, this, &PowrstreamDock::addOverlay);
	connect(chatButton, &QPushButton::clicked, this, &PowrstreamDock::openChat);
	connect(signOutButton, &QPushButton::clicked, this, [this]() { api.signOut(); });
	connect(channels, &QComboBox::currentIndexChanged, this, [this]() {
		save();
		chat->setChannel(channelID());
		lastState.clear();
		channelState->clear();
		refreshStatus();
	});
	connect(&statusTimer, &QTimer::timeout, this, &PowrstreamDock::refreshStatus);
	statusTimer.start(15000);
	connect(stopWithStream, &QCheckBox::toggled, this, [this]() { save(); });
	connect(&api, &PowrstreamApi::tokensChanged, this, [this]() { save(); });
	connect(&api, &PowrstreamApi::signedOut, this, [this](const QString &why) {
		showState();
		if (!why.isEmpty())
			setStatus(why, true);
	});
	connect(&browser, &BrowserSignIn::code, this,
		[this](const QString &code, const QString &verifier, const QString &redirect) {
			setStatus(QStringLiteral("Signing in…"));
			api.exchange(code, verifier, redirect, [this](bool ok, const QString &why) {
				if (!ok) {
					setStatus(why, true);
					return;
				}
				setStatus(QString());
				showState();
				loadChannels();
			});
		});
	connect(&browser, &BrowserSignIn::failed, this, [this](const QString &why) { setStatus(why, true); });
	connect(&poll, &QTimer::timeout, this, &PowrstreamDock::waitReady);
	poll.setInterval(3000);

	load();
	showState();
	if (api.signedIn())
		loadChannels();
}

PowrstreamDock::~PowrstreamDock()
{
	// Saved on every change and on exit: nothing of OBS is called while the dock is destroyed.
	poll.stop();
	browser.cancel();
}

// ---- settings (the module's config folder) -------------------------------------------------

void PowrstreamDock::load()
{
	obs_data_t *d = obs_data_create_from_json_file_safe(configFile().toUtf8().constData(), "bak");
	if (!d)
		return;
	const QString base = QString::fromUtf8(obs_data_get_string(d, "base"));
	const int i = server->findData(base);
	if (i >= 0)
		server->setCurrentIndex(i);
	api.base = server->currentData().toString();
	api.tokens.refresh = QString::fromUtf8(obs_data_get_string(d, "refresh"));
	api.tokens.account = QString::fromUtf8(obs_data_get_string(d, "account"));
	readyChannel = QString::fromUtf8(obs_data_get_string(d, "channel"));
	filledServer = QString::fromUtf8(obs_data_get_string(d, "filled_server"));
	if (obs_data_has_user_value(d, "stop_with_stream"))
		stopWithStream->setChecked(obs_data_get_bool(d, "stop_with_stream"));
	obs_data_release(d);
}

void PowrstreamDock::save()
{
	obs_data_t *d = obs_data_create();
	obs_data_set_string(d, "base", api.base.toUtf8().constData());
	obs_data_set_string(d, "refresh", api.tokens.refresh.toUtf8().constData());
	obs_data_set_string(d, "account", api.tokens.account.toUtf8().constData());
	obs_data_set_string(d, "channel", channelID().toUtf8().constData());
	obs_data_set_bool(d, "stop_with_stream", stopWithStream->isChecked());
	obs_data_set_string(d, "filled_server", filledServer.toUtf8().constData());
	char *dir = obs_module_config_path("");
	os_mkdirs(dir);
	bfree(dir);
	obs_data_save_json_safe(d, configFile().toUtf8().constData(), "tmp", "bak");
	obs_data_release(d);
}

// ---- state -----------------------------------------------------------------------------------

void PowrstreamDock::showState()
{
	pages->setCurrentIndex(api.signedIn() ? 1 : 0);
	const bool picked = !channelID().isEmpty();
	// One start or stop at a time: Go live waits while the channel is stopping (or a stop was asked for).
	const bool transitioning = goingLive || stopping || lastState == QLatin1String("stopping");
	liveButton->setEnabled(picked && !transitioning && !obs_frontend_streaming_active());
	liveButton->setText(goingLive ? QStringLiteral("Starting…") : QStringLiteral("Go live"));
	pageButton->setEnabled(picked);
	overlayButton->setEnabled(picked);
	chatButton->setEnabled(picked);
	// Stop: OBS's stream (and then the channel, as chosen), or the channel alone when OBS is not streaming.
	const bool channelUp = lastState == QLatin1String("running") || lastState == QLatin1String("starting") ||
			       lastState == QLatin1String("error");
	stopButton->setEnabled(!stopping && lastState != QLatin1String("stopping") &&
			       (obs_frontend_streaming_active() || (picked && channelUp)));
	stopButton->setText(stopping || lastState == QLatin1String("stopping") ? QStringLiteral("Stopping…")
									       : QStringLiteral("Stop"));
}

void PowrstreamDock::setStatus(const QString &text, bool error)
{
	status->setText(text);
	status->setStyleSheet(error ? QStringLiteral("color: #e5534b") : QString());
}

QString PowrstreamDock::channelID() const
{
	return channels->currentData().toString();
}

bool PowrstreamDock::usingOurService() const
{
	obs_service_t *svc = obs_frontend_get_streaming_service();
	if (!svc)
		return false;
	if (strcmp(obs_service_get_name(svc), kServiceName) == 0)
		return true;
	// After a restart OBS names the service "default_service": recognise the server the plugin filled in.
	obs_data_t *s = obs_service_get_settings(svc);
	const QString server = QString::fromUtf8(obs_data_get_string(s, "server"));
	obs_data_release(s);
	return !filledServer.isEmpty() && server == filledServer;
}

// ---- signing in ------------------------------------------------------------------------------

void PowrstreamDock::signIn()
{
	api.base = server->currentData().toString();
	if (!browser.start(api.base)) {
		setStatus(QStringLiteral("Could not wait for the browser's answer (no free local port)."), true);
		return;
	}
	setStatus(QStringLiteral(
		"Continue in your browser: sign in (or create your account) and allow Powrstream for OBS."));
}

void PowrstreamDock::loadChannels()
{
	setStatus(QStringLiteral("Loading your channels…"));
	api.call("GET", "/api/v1/auth/session", {}, [this](int code, const QJsonDocument &doc, const QString &err) {
		if (code != 200) {
			setStatus(err, true);
			return;
		}
		const QJsonObject s = doc.object();
		const QJsonArray accounts = s.value("accounts").toArray();
		const QString account = accounts.isEmpty() ? QString()
							   : accounts.first().toObject().value("name").toString();
		who->setText(QStringLiteral("Signed in as %1%2")
				     .arg(s.value("user").toObject().value("email").toString(),
					  account.isEmpty() ? QString() : QStringLiteral(", account %1").arg(account)));
	});
	api.call("GET", "/api/v1/channels?account=" + api.tokens.account, {},
		 [this](int code, const QJsonDocument &doc, const QString &err) {
			 if (code != 200) {
				 setStatus(err, true);
				 return;
			 }
			 const QString keep = channelID().isEmpty() ? readyChannel : channelID();
			 channels->blockSignals(true);
			 channels->clear();
			 for (const QJsonValue v : doc.object().value("channels").toArray()) {
				 const QJsonObject c = v.toObject();
				 const QString state = c.value("observedState").toString();
				 channels->addItem(QStringLiteral("%1 (%2)").arg(c.value("name").toString(), state),
						   c.value("id").toString());
			 }
			 const int i = channels->findData(keep);
			 if (i >= 0)
				 channels->setCurrentIndex(i);
			 channels->blockSignals(false);
			 setStatus(channels->count() == 0 ? QStringLiteral("No channels yet: create one.") : QString());
			 save();
			 showState();
			 chat->setChannel(channelID());
			 refreshStatus();
		 });
}

void PowrstreamDock::newChannel()
{
	bool ok = false;
	const QString name = QInputDialog::getText(this, QStringLiteral("New Powrstream channel"),
						   QStringLiteral("Channel name"), QLineEdit::Normal,
						   QStringLiteral("My stream"), &ok)
				     .trimmed();
	if (!ok || name.isEmpty())
		return;
	api.call("POST", "/api/v1/channels",
		 {{"accountId", api.tokens.account}, {"name", name}, {"destinations", QJsonArray()}},
		 [this](int code, const QJsonDocument &doc, const QString &err) {
			 if (code / 100 != 2) {
				 setStatus(err, true);
				 return;
			 }
			 readyChannel = doc.object().value("id").toString();
			 setStatus(QStringLiteral(
				 "Channel created. Add where it streams (YouTube, Twitch…) with Destinations…"));
			 loadChannels();
		 });
}

void PowrstreamDock::openChannelPage()
{
	QDesktopServices::openUrl(QUrl(api.base + "/channels/" + channelID()));
}

void PowrstreamDock::openChat()
{
	QDesktopServices::openUrl(QUrl(api.base + "/channels/" + channelID() + "/chat"));
}

// ---- going live ----------------------------------------------------------------------------

void PowrstreamDock::goLive()
{
	const QString id = channelID();
	if (id.isEmpty() || goingLive)
		return;
	if (stopping || lastState == QLatin1String("stopping")) {
		setStatus(QStringLiteral("The channel is stopping: go live again once it has stopped."), true);
		return;
	}
	if (obs_frontend_streaming_active()) {
		setStatus(QStringLiteral("OBS is already streaming."));
		return;
	}
	goingLive = true;
	showState();
	setStatus(QStringLiteral("Checking the channel…"));
	api.call("GET", "/api/v1/channels/" + id, {},
		 [this, id](int code, const QJsonDocument &doc, const QString &err) {
			 if (code != 200) {
				 goingLive = false;
				 showState();
				 setStatus(err, true);
				 return;
			 }
			 const QJsonObject c = doc.object();
			 const QString state = c.value("observedState").toString();
			 if (state == QLatin1String("running") || state == QLatin1String("starting")) {
				 pollUntil = QDateTime::currentDateTime().addSecs(600);
				 waitReady();
				 poll.start();
				 return;
			 }
			 if (c.value("destinations").toArray().isEmpty()) {
				 goingLive = false;
				 showState();
				 setStatus(QStringLiteral(
						   "This channel has no destinations yet: add them with Destinations…"),
					   true);
				 return;
			 }
			 setStatus(QStringLiteral(
				 "Starting your Powrstream channel… (about a minute; it is billed while it runs)"));
			 api.call("POST", "/api/v1/channels/" + id + "/start", {},
				  [this](int code, const QJsonDocument &, const QString &err) {
					  if (code / 100 != 2) {
						  goingLive = false;
						  showState();
						  setStatus(err, true);
						  return;
					  }
					  pollUntil = QDateTime::currentDateTime().addSecs(600);
					  poll.start();
				  });
		 });
}

void PowrstreamDock::waitReady()
{
	const QString id = channelID();
	if (QDateTime::currentDateTime() > pollUntil) {
		poll.stop();
		goingLive = false;
		showState();
		setStatus(QStringLiteral("The channel did not get ready in 10 minutes: check it in Powrstream."), true);
		return;
	}
	api.call("GET", "/api/v1/channels/" + id, {}, [this, id](int code, const QJsonDocument &doc, const QString &err) {
		if (code != 200) {
			setStatus(err, true);
			return;
		}
		const QJsonObject c = doc.object();
		const QString state = c.value("observedState").toString();
		showChannelState(c);
		if (state == QLatin1String("error") || state == QLatin1String("stopped")) {
			poll.stop();
			goingLive = false;
			showState();
			setStatus(QStringLiteral("The channel could not start: %1")
					  .arg(c.value("session").toObject().value("detail").toString(state)),
				  true);
			return;
		}
		// Ready means running: the ingest address appears before the encoder takes video (AWS refuses it until then).
		if (state != QLatin1String("running") || !c.value("session").toObject().value("ingestReady").toBool()) {
			setStatus(QStringLiteral("Starting your Powrstream channel… (%1)").arg(state));
			return;
		}
		poll.stop();
		api.call("GET", "/api/v1/channels/" + id + "/ingest?key=obs", {},
			 [this, id](int code, const QJsonDocument &doc, const QString &err) {
				 if (code != 200) {
					 goingLive = false;
					 showState();
					 setStatus(err, true);
					 return;
				 }
				 fillOBS(doc.object());
				 readyAt = QDateTime::currentDateTime();
				 readyChannel = id;
				 save();
				 setStatus(QStringLiteral("Going live…"));
				 const int gen = ++startGeneration;
				 obs_frontend_streaming_start();
				 // If OBS neither starts nor stops within a minute, let the user try again.
				 QTimer::singleShot(60000, this, [this, gen]() {
					 if (goingLive && gen == startGeneration && !obs_frontend_streaming_active()) {
						 goingLive = false;
						 setStatus(QStringLiteral("OBS did not start streaming. Try again."),
							   true);
						 showState();
					 }
				 });
			 });
	});
}

void PowrstreamDock::fillOBS(const QJsonObject &ing)
{
	// RTMP: server and key; SRT: the full URL (passphrase or stream id included) as the server.
	const bool srt = ing.value("protocol").toString() == QLatin1String("srt");
	const QJsonArray servers = ing.value("servers").toArray();
	const QJsonArray urls = ing.value("ingestUrls").toArray();
	QString serverURL = servers.isEmpty() ? QString() : servers.first().toString();
	QString key = ing.value("streamKey").toString();
	if (srt && !urls.isEmpty()) {
		serverURL = urls.first().toString();
		key.clear();
	}
	filledServer = serverURL;
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "server", serverURL.toUtf8().constData());
	obs_data_set_string(settings, "key", key.toUtf8().constData());
	obs_data_set_bool(settings, "use_auth", false);
	obs_service_t *svc = obs_service_create("rtmp_custom", kServiceName, settings, nullptr);
	obs_frontend_set_streaming_service(svc);
	obs_frontend_save_streaming_service();
	obs_service_release(svc);
	obs_data_release(settings);
}

void PowrstreamDock::stopClicked()
{
	if (obs_frontend_streaming_active()) {
		obs_frontend_streaming_stop(); // the channel follows (OBS_FRONTEND_EVENT_STREAMING_STOPPED), as chosen
		return;
	}
	stopChannel();
}

void PowrstreamDock::stopChannel()
{
	const QString id = readyChannel.isEmpty() ? channelID() : readyChannel;
	if (id.isEmpty() || stopping)
		return;
	stopping = true;
	showState();
	setStatus(QStringLiteral("Stopping the Powrstream channel…"));
	api.call("POST", "/api/v1/channels/" + id + "/stop", {},
		 [this](int code, const QJsonDocument &doc, const QString &err) {
			 readyAt = QDateTime();
			 if (code / 100 != 2) {
				 stopping = false;
				 setStatus(err, true);
				 showState();
				 return;
			 }
			 showChannelState(doc.object());
			 setStatus(QStringLiteral("Stopping… the channel stops being billed once it has stopped."));
			 statusTimer.start(3000); // follow it until stopped
		 });
}

static QString stateLabel(const QString &s)
{
	if (s == QLatin1String("running"))
		return QStringLiteral("<b style='color:#3fb950'>● Live</b>");
	if (s == QLatin1String("starting"))
		return QStringLiteral("<b style='color:#d29922'>● Starting…</b>");
	if (s == QLatin1String("stopping"))
		return QStringLiteral("<b style='color:#d29922'>● Stopping…</b>");
	if (s == QLatin1String("error"))
		return QStringLiteral("<b style='color:#e5534b'>● Error</b>");
	if (s == QLatin1String("stopped"))
		return QStringLiteral("<b>○ Stopped</b>");
	return s.toHtmlEscaped();
}

void PowrstreamDock::showChannelState(const QJsonObject &c)
{
	const QString state = c.value("observedState").toString();
	const bool was = stopping;
	lastState = state;
	if (stopping && state == QLatin1String("stopped")) {
		stopping = false;
		setStatus(QStringLiteral("Stopped. The channel is no longer billed."));
	}
	// The destinations: how many are live, and the first problem.
	const QJsonArray dests = c.value("destinations").toArray();
	int live = 0;
	QString problem;
	for (const QJsonValue v : dests) {
		const QJsonObject d = v.toObject();
		if (!d.value("enabled").toBool(true))
			continue;
		const QString ds = d.value("observedState").toString();
		if (ds == QLatin1String("running") || ds == QLatin1String("live") || ds == QLatin1String("connected"))
			live++;
		else if (problem.isEmpty() && (ds == QLatin1String("error") || ds == QLatin1String("failing")))
			problem = d.value("name").toString() + ": " + d.value("observedDetail").toString(ds);
	}
	QString text = QStringLiteral("Channel: ") + stateLabel(state);
	if (state == QLatin1String("running") && !dests.isEmpty())
		text += QStringLiteral(" · %1 of %2 destinations live").arg(live).arg(dests.size());
	if (dests.isEmpty())
		text += QStringLiteral(" · no destinations yet");
	const QString detail = c.value("session").toObject().value("detail").toString();
	if (state == QLatin1String("error") && !detail.isEmpty())
		text += QStringLiteral("<br>") + detail.toHtmlEscaped();
	if (!problem.isEmpty())
		text += QStringLiteral("<br><span style='color:#e5534b'>") + problem.toHtmlEscaped() +
			QStringLiteral("</span>");
	channelState->setText(text);
	chat->setRunning(state == QLatin1String("running") || state == QLatin1String("starting"));
	// The channel's name in the list carries its state too.
	const int i = channels->findData(c.value("id").toString());
	if (i >= 0)
		channels->setItemText(i, QStringLiteral("%1 (%2)").arg(c.value("name").toString(), state));
	// Faster while it changes by itself.
	const bool moving = state == QLatin1String("starting") || state == QLatin1String("stopping") || was;
	statusTimer.setInterval(moving ? 3000 : 15000);
	showState();
}

void PowrstreamDock::refreshStatus()
{
	const QString id = channelID();
	if (!api.signedIn() || id.isEmpty() || exiting)
		return;
	api.call("GET", "/api/v1/channels/" + id, {}, [this, id](int code, const QJsonDocument &doc, const QString &) {
		if (code == 200 && id == channelID())
			showChannelState(doc.object());
	});
}

void PowrstreamDock::frontendEvent(enum obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTING:
		// OBS's own Start Streaming on the Powrstream settings, while the channel may not be running: hold it, start the
		// channel, then stream (fresh settings within 10 minutes are trusted).
		if (!goingLive && api.signedIn() && usingOurService() &&
		    (stopping || lastState == QLatin1String("stopping"))) {
			heldStart = true;
			QTimer::singleShot(0, this, [this]() {
				obs_frontend_streaming_stop();
				setStatus(
					QStringLiteral(
						"The Powrstream channel is still stopping: start streaming again once it has stopped."),
					true);
			});
			break;
		}
		if (!goingLive && api.signedIn() && usingOurService() && !channelID().isEmpty() &&
		    !(lastState == QLatin1String("running") && readyChannel == channelID() && readyAt.isValid() &&
		      readyAt.secsTo(QDateTime::currentDateTime()) < 600)) {
			heldStart = true;
			setStatus(QStringLiteral(
				"Starting the Powrstream channel first; OBS starts streaming once it is live."));
			QTimer::singleShot(0, this, [this]() {
				obs_frontend_streaming_stop();
				goLive();
			});
		}
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		goingLive = false;
		setStatus(QStringLiteral("Live through Powrstream."));
		refreshStatus();
		showState();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		if (heldStart) {
			heldStart = false; // our own hold, not a stop
			break;
		}
		if (exiting)
			break;
		if (goingLive) {
			// OBS stopped while the plugin was starting it: the connection failed (OBS says why).
			goingLive = false;
			setStatus(
				QStringLiteral(
					"OBS could not connect to the channel. Wait until it shows Live, then try again."),
				true);
			showState();
			break;
		}
		if (stopWithStream->isChecked() && api.signedIn() && usingOurService())
			stopChannel();
		showState();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		exiting = true;
		poll.stop();
		browser.cancel();
		save();
		break;
	default:
		break;
	}
}

// ---- chat overlay ------------------------------------------------------------------------------

void PowrstreamDock::addOverlay()
{
	const QString id = channelID();
	auto add = [this](const QString &url) {
		obs_source_t *scene = obs_frontend_get_current_scene();
		if (!scene) {
			setStatus(QStringLiteral("Choose a scene first."), true);
			return;
		}
		obs_data_t *s = obs_data_create();
		obs_data_set_string(s, "url", url.toUtf8().constData());
		obs_data_set_int(s, "width", 400);
		obs_data_set_int(s, "height", 600);
		obs_data_set_bool(s, "is_local_file", false);
		obs_source_t *src = obs_source_create("browser_source", "Powrstream chat", s, nullptr);
		if (!src) {
			setStatus(QStringLiteral("OBS's Browser source is not available."), true);
		} else {
			obs_scene_add(obs_scene_from_source(scene), src);
			obs_source_release(src);
			setStatus(QStringLiteral("Added \"Powrstream chat\" to the scene: move and resize it there."));
		}
		obs_data_release(s);
		obs_source_release(scene);
	};
	api.call("GET", "/api/v1/channels/" + id + "/chat/overlay", {},
		 [this, id, add](int code, const QJsonDocument &doc, const QString &err) {
			 if (code != 200) {
				 setStatus(err, true);
				 return;
			 }
			 if (doc.object().value("enabled").toBool()) {
				 add(doc.object().value("url").toString());
				 return;
			 }
			 api.call("POST", "/api/v1/channels/" + id + "/chat/overlay", {},
				  [this, add](int code, const QJsonDocument &doc, const QString &err) {
					  if (code != 200) {
						  setStatus(err, true);
						  return;
					  }
					  add(doc.object().value("url").toString());
				  });
		 });
}
