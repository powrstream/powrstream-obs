/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "api.hpp"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <plugin-support.h>
#include <QUrl>

static const char *kClientID = "obs";

QString errorText(const QJsonDocument &body, const QString &fallback)
{
	const QJsonObject o = body.object();
	for (const char *k : {"error_description", "error"}) {
		const QString v = o.value(QLatin1String(k)).toString();
		if (!v.isEmpty())
			return v;
	}
	return fallback;
}

PowrstreamApi::PowrstreamApi(QObject *parent) : QObject(parent) {}

void PowrstreamApi::call(const QString &method, const QString &path, const QJsonObject &body, Done done)
{
	send(method, path, body, false, std::move(done));
}

void PowrstreamApi::send(const QString &method, const QString &path, const QJsonObject &body, bool retried, Done done)
{
	QNetworkRequest req(QUrl(base + path));
	req.setRawHeader("Authorization", "Bearer " + tokens.access.toUtf8());
	req.setRawHeader("Accept", "application/json");
	req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("powrstream-obs/") + PLUGIN_VERSION);
	QByteArray payload;
	if (method != QLatin1String("GET")) {
		req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
		payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
	}
	QNetworkReply *reply = net.sendCustomRequest(req, method.toLatin1(), payload);
	connect(reply, &QNetworkReply::finished, this, [this, reply, method, path, body, retried, done]() {
		reply->deleteLater();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		if (status == 401 && !retried && signedIn()) {
			refresh([this, method, path, body, done](bool ok) {
				if (ok)
					send(method, path, body, true, done);
				else
					done(401, QJsonDocument(),
					     QStringLiteral("Your Powrstream sign-in has expired: sign in again."));
			});
			return;
		}
		if (status == 0) {
			done(0, doc, QStringLiteral("Powrstream is not reachable: ") + reply->errorString());
			return;
		}
		done(status, doc,
		     status >= 400 ? errorText(doc, QStringLiteral("Powrstream answered %1").arg(status)) : QString());
	});
}

void PowrstreamApi::tokenRequest(const QJsonObject &body, std::function<void(bool, QString)> done)
{
	QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/auth/oauth/token")));
	req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("powrstream-obs/") + PLUGIN_VERSION);
	QNetworkReply *reply = net.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
	connect(reply, &QNetworkReply::finished, this, [this, reply, done]() {
		reply->deleteLater();
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QJsonDocument doc = QJsonDocument::fromJson(reply->readAll());
		if (status != 200) {
			done(false, status == 0 ? QStringLiteral("Powrstream is not reachable: ") + reply->errorString()
						: errorText(doc, QStringLiteral("The sign-in did not work.")));
			return;
		}
		const QJsonObject o = doc.object();
		tokens.access = o.value("access_token").toString();
		tokens.refresh = o.value("refresh_token").toString();
		tokens.account = o.value("account_id").toString();
		emit tokensChanged();
		done(true, QString());
	});
}

void PowrstreamApi::exchange(const QString &code, const QString &verifier, const QString &redirect,
			     std::function<void(bool, QString)> done)
{
	tokenRequest({{"grant_type", "authorization_code"},
		      {"client_id", kClientID},
		      {"code", code},
		      {"code_verifier", verifier},
		      {"redirect_uri", redirect}},
		     std::move(done));
}

void PowrstreamApi::refresh(std::function<void(bool)> done)
{
	tokenRequest({{"grant_type", "refresh_token"}, {"client_id", kClientID}, {"refresh_token", tokens.refresh}},
		     [this, done](bool ok, const QString &why) {
			     if (!ok) {
				     tokens = Tokens();
				     emit tokensChanged();
				     emit signedOut(why);
			     }
			     done(ok);
		     });
}

void PowrstreamApi::signOut()
{
	if (!tokens.refresh.isEmpty()) {
		QNetworkRequest req(QUrl(base + QStringLiteral("/api/v1/auth/oauth/revoke")));
		req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
		QNetworkReply *reply = net.post(
			req, QJsonDocument(QJsonObject{{"token", tokens.refresh}}).toJson(QJsonDocument::Compact));
		connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
	}
	tokens = Tokens();
	emit tokensChanged();
	emit signedOut(QString());
}
