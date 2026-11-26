/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#pragma once

#include "api.hpp"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QPushButton>
#include <QSet>
#include <QTextBrowser>
#include <QTimer>
#include <QWidget>

// ChatView is the dock's chat: the channel's merged platform chat (newest at the bottom, Twitch emotes as images)
// and a line to answer on every open chat. It reads Powrstream's chat API as the signed-in app.
class ChatView : public QWidget {
	Q_OBJECT

public:
	ChatView(PowrstreamApi *api, QWidget *parent = nullptr);

	// setChannel follows another channel (clears the view); running says how often to look.
	void setChannel(const QString &id);
	void setRunning(bool running);

private:
	void poll();
	void render();
	void send();
	void loadImage(const QString &url);
	QString platformTag(const QString &platform);

	PowrstreamApi *api;
	QString channel;
	QTextBrowser *view;
	QLineEdit *input;
	QPushButton *sendButton;
	QTimer timer;
	qint64 cursor = 0;
	bool busy = false;
	bool canSend = false;
	QList<QJsonObject> messages;
	QNetworkAccessManager images;
	QSet<QString> loading, loaded;
};
