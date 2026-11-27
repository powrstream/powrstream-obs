/*
Powrstream for OBS
Copyright (C) 2026 Powrstream

This program is free software; you can redistribute it and/or modify it under the terms of the GNU General Public
License as published by the Free Software Foundation; either version 2 of the License, or (at your option) any later
version. See LICENSE.
*/
#include "chat.hpp"

#include <QHBoxLayout>
#include <QImage>
#include <QNetworkReply>
#include <QScrollBar>
#include <QTextDocument>
#include <QUrl>
#include <QVBoxLayout>

static const int kKeep = 200;

ChatView::ChatView(PowrstreamApi *a, QWidget *parent) : QWidget(parent), api(a)
{
	auto *l = new QVBoxLayout(this);
	l->setContentsMargins(0, 0, 0, 0);
	view = new QTextBrowser(this);
	view->setOpenLinks(false);
	view->setMinimumHeight(160);
	view->setPlaceholderText(QStringLiteral("While the channel runs, its chats show here, merged."));
	l->addWidget(view);
	auto *row = new QHBoxLayout();
	input = new QLineEdit(this);
	input->setPlaceholderText(QStringLiteral("Write to your viewers"));
	input->setMaxLength(500);
	sendButton = new QPushButton(QStringLiteral("Send"), this);
	row->addWidget(input);
	row->addWidget(sendButton);
	l->addLayout(row);
	connect(sendButton, &QPushButton::clicked, this, &ChatView::send);
	connect(input, &QLineEdit::returnPressed, this, &ChatView::send);
	connect(&timer, &QTimer::timeout, this, &ChatView::poll);
	timer.start(15000);
	input->setEnabled(false);
	sendButton->setEnabled(false);
}

void ChatView::setChannel(const QString &id)
{
	if (id == channel)
		return;
	channel = id;
	cursor = 0;
	messages.clear();
	view->clear();
	poll();
}

void ChatView::setRunning(bool running)
{
	const int every = running ? 2000 : 15000;
	if (timer.interval() != every) {
		timer.start(every);
		if (running)
			poll();
	}
}

void ChatView::poll()
{
	if (busy || channel.isEmpty() || !api->signedIn())
		return;
	busy = true;
	const QString id = channel;
	api->call("GET", "/api/v1/channels/" + id + "/chat", {},
		  [this, id](int code, const QJsonDocument &doc, const QString &) {
			  if (code == 200 && id == channel) {
				  bool open = false;
				  for (const QJsonValue v : doc.object().value("sessions").toArray())
					  open = open || v.toObject().value("open").toBool();
				  canSend = doc.object().value("canSend").toBool() && open;
				  input->setEnabled(canSend);
				  sendButton->setEnabled(canSend);
				  input->setPlaceholderText(
					  canSend ? QStringLiteral("Write to your viewers")
						  : QStringLiteral("You can answer while the channel runs"));
			  }
			  api->call("GET",
				    QStringLiteral("/api/v1/channels/%1/chat/messages?after=%2").arg(id).arg(cursor),
				    {}, [this, id](int code, const QJsonDocument &doc, const QString &) {
					    busy = false;
					    if (code != 200 || id != channel)
						    return;
					    const QJsonObject o = doc.object();
					    const QJsonArray list = o.value("messages").toArray();
					    if (list.isEmpty())
						    return;
					    for (const QJsonValue v : list)
						    messages.append(v.toObject());
					    while (messages.size() > kKeep)
						    messages.removeFirst();
					    cursor = qMax(cursor, qint64(o.value("cursor").toDouble()));
					    render();
				    });
		  });
}

// The platforms with an icon in the app (base + /destinations/{platform}.svg), as the overlay uses them.
static const char *kIcons[] = {"youtube", "twitch", "facebook", "telegram"};

QString ChatView::platformTag(const QString &p)
{
	for (const char *i : kIcons) {
		if (p != QLatin1String(i))
			continue;
		const QString url = api->base + QStringLiteral("/destinations/") + p + QStringLiteral(".svg");
		if (loaded.contains(url))
			return QStringLiteral("<img src=\"%1\" width=\"16\" height=\"16\" title=\"%2\"> ")
				.arg(url.toHtmlEscaped(), p.toHtmlEscaped());
		loadImage(url); // shown as a label until it arrives
		break;
	}
	struct Tag {
		const char *id, *label, *color;
	};
	static const Tag tags[] = {{"twitch", "TW", "#9146FF"},
				   {"youtube", "YT", "#FF0033"},
				   {"kick", "KI", "#53FC18"},
				   {"facebook", "FB", "#1877F2"}};
	for (const auto &t : tags)
		if (p == QLatin1String(t.id))
			return QStringLiteral("<span style='color:%1;font-weight:700'>%2</span> ").arg(t.color, t.label);
	return QStringLiteral("<span style='font-weight:700'>%1</span> ").arg(p.left(2).toUpper().toHtmlEscaped());
}

void ChatView::render()
{
	QScrollBar *bar = view->verticalScrollBar();
	const bool atBottom = bar->value() >= bar->maximum() - 4;
	QString html;
	for (const QJsonObject &m : messages) {
		QString name = m.value("author_name").toString();
		if (name.isEmpty())
			name = m.value("author_login").toString();
		const QString color = m.value("color").toString();
		QString body;
		const QJsonArray parts = m.value("parts").toArray();
		if (parts.isEmpty()) {
			body = m.value("text").toString().toHtmlEscaped();
		} else {
			for (const QJsonValue pv : parts) {
				const QJsonObject p = pv.toObject();
				const QString url = p.value("url").toString();
				if (p.value("type").toString() == QLatin1String("emote") &&
				    url.startsWith(QLatin1String("https://static-cdn.jtvnw.net/"))) {
					if (loaded.contains(url)) {
						body += QStringLiteral("<img src=\"%1\" height=\"22\" title=\"%2\">")
								.arg(url.toHtmlEscaped(),
								     p.value("text").toString().toHtmlEscaped());
					} else {
						loadImage(url);
						body += p.value("text").toString().toHtmlEscaped();
					}
				} else {
					body += p.value("text").toString().toHtmlEscaped();
				}
			}
		}
		html += QStringLiteral("<div style='margin:2px 0'>%1<b%2>%3</b>%4: %5</div>")
				.arg(platformTag(m.value("platform").toString()),
				     color.startsWith('#')
					     ? QStringLiteral(" style='color:%1'").arg(color.toHtmlEscaped())
					     : QString(),
				     name.toHtmlEscaped(),
				     m.value("ours").toBool() ? QStringLiteral(" <i>(you)</i>") : QString(), body);
	}
	view->setHtml(html);
	if (atBottom)
		bar->setValue(bar->maximum());
}

void ChatView::loadImage(const QString &url)
{
	if (loading.contains(url) || loaded.contains(url))
		return;
	loading.insert(url);
	QNetworkReply *reply = images.get(QNetworkRequest(QUrl(url)));
	connect(reply, &QNetworkReply::finished, this, [this, reply, url]() {
		reply->deleteLater();
		loading.remove(url);
		QImage img;
		// SVG icons are drawn at 32 px (sharp at the 16 px shown, on high-DPI screens too).
		const QByteArray data = reply->readAll();
		const bool svg = url.endsWith(QLatin1String(".svg"));
		if (svg && img.loadFromData(data, "SVG"))
			img = img.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		if (reply->error() == QNetworkReply::NoError && (!img.isNull() || img.loadFromData(data))) {
			view->document()->addResource(QTextDocument::ImageResource, QUrl(url), img);
			loaded.insert(url);
			render();
		}
	});
}

void ChatView::send()
{
	const QString text = input->text().trimmed();
	if (text.isEmpty() || !canSend || channel.isEmpty())
		return;
	sendButton->setEnabled(false);
	api->call("POST", "/api/v1/channels/" + channel + "/chat/messages", {{"text", text}},
		  [this](int code, const QJsonDocument &doc, const QString &err) {
			  sendButton->setEnabled(canSend);
			  if (code != 200) {
				  input->setToolTip(err);
				  input->setStyleSheet(QStringLiteral("border:1px solid #e5534b"));
				  return;
			  }
			  QStringList problems;
			  bool sent = false;
			  for (const QJsonValue v : doc.object().value("results").toArray()) {
				  const QJsonObject r = v.toObject();
				  if (r.value("status").toString() == QLatin1String("sent"))
					  sent = true;
				  else
					  problems << r.value("label").toString() + ": " +
							      r.value("error").toString(r.value("status").toString());
			  }
			  input->setStyleSheet(problems.isEmpty() ? QString()
								  : QStringLiteral("border:1px solid #d29922"));
			  input->setToolTip(problems.join('\n'));
			  if (sent)
				  input->clear();
			  poll();
		  });
}
