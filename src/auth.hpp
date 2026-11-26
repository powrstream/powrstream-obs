/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#pragma once

#include <QObject>
#include <QString>
#include <QTcpServer>

// BrowserSignIn opens the system browser on Powrstream's consent page (/connect) and waits on a loopback address
// for the answer (OAuth 2.0 for native apps, RFC 8252, with PKCE). Every Powrstream sign-in method works, and a new
// user can create their account there.
class BrowserSignIn : public QObject {
	Q_OBJECT

public:
	explicit BrowserSignIn(QObject *parent = nullptr);

	// start listens on 127.0.0.1 (a free port) and opens the browser; false when no port is free.
	bool start(const QString &base);
	void cancel();

signals:
	void code(const QString &code, const QString &verifier, const QString &redirect);
	void failed(const QString &why);

private:
	void onConnection();

	QTcpServer server;
	QString verifier, state, redirect;
	// answered: the browser's answer was taken (a second request, or a split read, is ignored).
	bool answered = false;
};
