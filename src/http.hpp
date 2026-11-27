/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

#include <functional>

// HTTPS through libcurl (OBS ships it on Windows, macOS and Linux have it): Qt's network module in OBS's Windows and
// macOS builds has no TLS backend ("TLS initialization failed").

struct HttpResponse {
	int status = 0; // 0: no answer (error says why)
	QByteArray body;
	QString error;
};

using HttpHeaders = QList<QPair<QByteArray, QByteArray>>;

// httpRequest runs one request on a worker thread; done runs on context's thread, and not at all once context is
// gone.
void httpRequest(QObject *context, const QByteArray &method, const QString &url, const HttpHeaders &headers,
		 const QByteArray &body, std::function<void(const HttpResponse &)> done);

// httpStart and httpStop set up and tear down libcurl and the worker threads (module load and unload).
void httpStart();
void httpStop();
