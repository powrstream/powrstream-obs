/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include <functional>

// Tokens of the app's sign-in (OAuth for native apps): a short-lived access token, a rotating refresh token, and
// the account they were granted for.
struct Tokens {
	QString access;
	QString refresh;
	QString account;
};

// PowrstreamApi calls Powrstream's HTTP API as the signed-in app, refreshing the access token when it expires.
class PowrstreamApi : public QObject {
	Q_OBJECT

public:
	using Done = std::function<void(int status, const QJsonDocument &body, const QString &error)>;

	explicit PowrstreamApi(QObject *parent = nullptr);

	// base is the app's address, e.g. https://powr.stream/live (the API is under base + "/api/v1").
	QString base = QStringLiteral("https://powr.stream/live");
	Tokens tokens;

	bool signedIn() const { return !tokens.refresh.isEmpty(); }

	// call sends one request; a 401 refreshes the tokens once and retries.
	void call(const QString &method, const QString &path, const QJsonObject &body, Done done);

	// exchange turns the browser's code into tokens (PKCE).
	void exchange(const QString &code, const QString &verifier, const QString &redirect,
		      std::function<void(bool, QString)> done);

	// signOut revokes the sign-in at Powrstream and forgets the tokens.
	void signOut();

signals:
	void tokensChanged();
	void signedOut(const QString &why);

private:
	void send(const QString &method, const QString &path, const QJsonObject &body, bool retried, Done done);
	void refresh(std::function<void(bool)> done);
	void tokenRequest(const QJsonObject &body, std::function<void(bool, QString)> done);

	QNetworkAccessManager net;
};

// errorText is the API's error message, or a fallback.
QString errorText(const QJsonDocument &body, const QString &fallback);
