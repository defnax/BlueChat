/*******************************************************************************
 * gui/BlueChatSafe.h                                                          *
 *                                                                             *
 * Copyright (C) 2026 RetroShare Team <retroshare.project@gmail.com>           *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Affero General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Affero General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Affero General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/

/* Showing data of other people: plain text message boxes, and pictures of known formats only. */
#pragma once

#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QMessageBox>

namespace BlueChatSafe {

// QMessageBox guesses the text format: a room called "<img src=...>" would load
// that file. Use this one when the text holds a name, a reason or an error.
inline QMessageBox::StandardButton plainBox(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
                                            QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                                            QMessageBox::StandardButton defaultButton = QMessageBox::NoButton)
{
	QMessageBox box(icon, title, text, buttons, parent);
	box.setTextFormat(Qt::PlainText);
	box.setDefaultButton(defaultButton);
	return QMessageBox::StandardButton(box.exec());
}

// Format by content, never by what the sender says. Empty: not one of ours.
// SVG is left out on purpose, it can load other files.
inline QByteArray imageFormat(const QByteArray &d)
{
	if (d.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8))) return "png";
	if (d.startsWith("\xff\xd8\xff")) return "jpeg";
	if (d.startsWith("GIF87a") || d.startsWith("GIF89a")) return "gif";
	if (d.size() > 12 && d.startsWith("RIFF") && d.mid(8, 4) == "WEBP") return "webp";
	return QByteArray();
}

// Small files can hold huge pictures: 16 megapixels are plenty for a chat.
inline QImage readImage(QByteArray data, QByteArray *format = nullptr)
{
	static const qint64 MAX_PIXELS = 16 * 1000 * 1000;
	const QByteArray f = imageFormat(data);
	if (format) *format = f;
	if (f.isEmpty()) return QImage();
	QBuffer buffer(&data);
	buffer.open(QIODevice::ReadOnly);
	QImageReader reader(&buffer, f);
	reader.setAutoDetectImageFormat(false);
	const QSize size = reader.size();
	if (!size.isValid() || qint64(size.width()) * size.height() > MAX_PIXELS) return QImage();
	return reader.read();
}

} // namespace BlueChatSafe
