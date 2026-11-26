/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "auth.hpp"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QRandomGenerator>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

static QString randomString(int bytes)
{
	QByteArray b(bytes, Qt::Uninitialized);
	QRandomGenerator *g = QRandomGenerator::system();
	for (int i = 0; i < bytes; i++)
		b[i] = char(g->bounded(256));
	return QString::fromLatin1(b.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

BrowserSignIn::BrowserSignIn(QObject *parent) : QObject(parent)
{
	connect(&server, &QTcpServer::newConnection, this, &BrowserSignIn::onConnection);
}

bool BrowserSignIn::start(const QString &base)
{
	cancel();
	if (!server.listen(QHostAddress::LocalHost, 0))
		return false;
	verifier = randomString(48);
	state = randomString(16);
	redirect = QStringLiteral("http://127.0.0.1:%1/callback").arg(server.serverPort());
	const QByteArray challenge =
		QCryptographicHash::hash(verifier.toLatin1(), QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	QUrl url(base + QStringLiteral("/connect"));
	QUrlQuery q;
	q.addQueryItem("client_id", "obs");
	q.addQueryItem("redirect_uri", redirect);
	q.addQueryItem("code_challenge", QString::fromLatin1(challenge));
	q.addQueryItem("code_challenge_method", "S256");
	q.addQueryItem("state", state);
	url.setQuery(q);
	QDesktopServices::openUrl(url);
	// Give up after 15 minutes (the consent page keeps the request 30).
	QTimer::singleShot(15 * 60 * 1000, this, [this]() {
		if (server.isListening()) {
			cancel();
			emit failed(QStringLiteral("The sign-in took too long. Try again."));
		}
	});
	return true;
}

void BrowserSignIn::cancel()
{
	if (server.isListening())
		server.close();
}

static void answer(QTcpSocket *s, bool ok, const QString &msg)
{
	const QByteArray html = QStringLiteral("<!doctype html><html><head><meta charset=\"utf-8\"><title>Powrstream</title>"
					       "<style>body{font:16px system-ui,sans-serif;display:flex;align-items:center;justify-content:center;"
					       "height:100vh;margin:0;background:#f5f6f8;color:#1b1f24}main{max-width:26rem;padding:28px;background:#fff;"
					       "border-radius:12px;border:1px solid #e1e4e8}h1{font-size:20px;color:%1}</style></head><body><main>"
					       "<h1>%2</h1><p>%3</p></main></body></html>")
				       .arg(ok ? "#15803d" : "#c62828", ok ? "You're signed in" : "The sign-in didn't finish", msg.toHtmlEscaped())
				       .toUtf8();
	s->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
		 QByteArray::number(html.size()) + "\r\n\r\n" + html);
	s->flush();
	s->disconnectFromHost();
}

void BrowserSignIn::onConnection()
{
	while (QTcpSocket *s = server.nextPendingConnection()) {
		connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
		connect(s, &QTcpSocket::readyRead, this, [this, s]() {
			const QByteArray head = s->readAll();
			const QList<QByteArray> line = head.left(head.indexOf("\r\n")).split(' ');
			if (line.size() < 2 || line[0] != "GET") {
				s->disconnectFromHost();
				return;
			}
			const QUrl url(QStringLiteral("http://127.0.0.1") + QString::fromLatin1(line[1]));
			if (url.path() != QLatin1String("/callback")) {
				s->write("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
				s->disconnectFromHost();
				return;
			}
			const QUrlQuery q(url);
			if (q.queryItemValue("state") != state) {
				answer(s, false, QStringLiteral("This answer is not for this sign-in. Start again from OBS."));
				return;
			}
			const QString err = q.queryItemValue("error");
			const QString c = q.queryItemValue("code");
			cancel();
			if (!err.isEmpty() || c.isEmpty()) {
				answer(s, false, QStringLiteral("The connection was cancelled. You can close this tab and try again from OBS."));
				emit failed(QStringLiteral("The sign-in was cancelled."));
				return;
			}
			answer(s, true, QStringLiteral("Go back to OBS: the Powrstream dock is signed in. You can close this tab."));
			emit code(c, verifier, redirect);
		});
	}
}
