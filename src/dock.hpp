/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#pragma once

#include "api.hpp"
#include "auth.hpp"
#include "chat.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QWidget>

#include <obs-frontend-api.h>

// PowrstreamDock is the plugin's dock: sign in, choose (or create) a channel, Go live (start the Powrstream channel,
// fill OBS's stream settings, start streaming), Stop (and the channel too, as chosen), and the chat overlay.
class PowrstreamDock : public QWidget {
	Q_OBJECT

public:
	explicit PowrstreamDock(QWidget *parent = nullptr);
	~PowrstreamDock() override;

	void frontendEvent(enum obs_frontend_event event);

private:
	void load();
	void save();
	void showState();
	void setStatus(const QString &text, bool error = false);

	void signIn();
	void loadChannels();
	void newChannel();
	void openChannelPage();
	void goLive();
	void waitReady();
	void fillOBS(const QJsonObject &ingest);
	void stopChannel();
	void stopClicked();
	void refreshStatus();
	void showChannelState(const QJsonObject &c);
	void addOverlay();
	void openChat();

	QString channelID() const;
	bool usingOurService() const;

	PowrstreamApi api;
	BrowserSignIn browser;

	QStackedWidget *pages;
	// Signed out.
	QPushButton *signInButton;
	QComboBox *server;
	// Signed in.
	QLabel *who;
	QComboBox *channels;
	QPushButton *refreshButton, *newButton, *pageButton;
	QPushButton *liveButton, *stopButton;
	QCheckBox *stopWithStream;
	QPushButton *overlayButton, *chatButton, *signOutButton;
	QLabel *status;
	ChatView *chat;
	// channelState: the chosen channel's own state at Powrstream (refreshed by statusTimer).
	QLabel *channelState;
	QTimer statusTimer;
	QString lastState; // observedState: stopped, starting, running, stopping, error
	// stopping: a stop was asked for and the channel has not stopped yet.
	bool stopping = false;

	QTimer poll;
	QDateTime pollUntil;
	// goingLive: the plugin is starting the channel and then OBS's stream (OBS's own events are ours).
	bool goingLive = false;
	// heldStart: OBS's Start Streaming was held to start the channel first (its "stopped" is not a stop).
	bool heldStart = false;
	// exiting: OBS is closing (no more requests).
	bool exiting = false;
	// readyAt: when the channel was last seen ready and OBS's settings filled for it.
	QDateTime readyAt;
	QString readyChannel;
	// filledServer: the server the plugin last put in OBS's stream settings (OBS does not keep the service's name, so
	// this is how the plugin knows OBS streams to Powrstream).
	QString filledServer;
	// startGeneration: guards the "OBS did not start" timeout of one Go live.
	int startGeneration = 0;
};
