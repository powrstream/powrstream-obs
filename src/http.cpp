/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "http.hpp"

#include <QMetaObject>
#include <QPointer>
#include <QThreadPool>

#include <curl/curl.h>
#include <plugin-support.h>

static QThreadPool *pool = nullptr;

void httpStart()
{
	curl_global_init(CURL_GLOBAL_DEFAULT);
	pool = new QThreadPool();
	pool->setMaxThreadCount(4);
}

void httpStop()
{
	if (!pool)
		return;
	// Requests still running finish (they time out within 20 s); none starts. The module's code must not run after
	// it is unloaded.
	pool->clear();
	pool->waitForDone(25000);
	delete pool;
	pool = nullptr;
	curl_global_cleanup();
}

static size_t collect(char *data, size_t size, size_t n, void *out)
{
	static_cast<QByteArray *>(out)->append(data, qsizetype(size * n));
	return size * n;
}

void httpRequest(QObject *context, const QByteArray &method, const QString &url, const HttpHeaders &headers,
		 const QByteArray &body, std::function<void(const HttpResponse &)> done)
{
	if (!pool)
		return;
	QPointer<QObject> ctx(context);
	const QByteArray u = url.toUtf8();
	pool->start([ctx, method, u, headers, body, done]() {
		HttpResponse r;
		CURL *c = curl_easy_init();
		if (!c) {
			r.error = QStringLiteral("could not start a request");
		} else {
			char err[CURL_ERROR_SIZE] = {0};
			struct curl_slist *list = nullptr;
			for (const auto &h : headers)
				list = curl_slist_append(list, (h.first + ": " + h.second).constData());
			const QByteArray agent = QByteArray("powrstream-obs/") + PLUGIN_VERSION;
			curl_easy_setopt(c, CURLOPT_URL, u.constData());
			curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method.constData());
			curl_easy_setopt(c, CURLOPT_HTTPHEADER, list);
			curl_easy_setopt(c, CURLOPT_USERAGENT, agent.constData());
			curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, collect);
			curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.body);
			curl_easy_setopt(c, CURLOPT_ERRORBUFFER, err);
			curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
			curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
			curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
			curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
			if (method != "GET") {
				curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.constData());
				curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, long(body.size()));
			}
			const CURLcode rc = curl_easy_perform(c);
			if (rc == CURLE_OK) {
				long status = 0;
				curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
				r.status = int(status);
			} else {
				r.error = QString::fromUtf8(err[0] ? err : curl_easy_strerror(rc));
			}
			curl_slist_free_all(list);
			curl_easy_cleanup(c);
		}
		if (ctx)
			QMetaObject::invokeMethod(
				ctx,
				[ctx, done, r]() {
					if (ctx)
						done(r);
				},
				Qt::QueuedConnection);
	});
}
