/*******************************************************************************
 * gui/BlueChatComposer.h                                                      *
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
/*
 * Message editor. The user sees WYSIWYG formatting (bold, colours...);
 * toIrcText() converts it to plain text with IRC control codes for the wire,
 * never HTML.
 */
#pragma once

#include <QTextEdit>
#include <QStringList>

class QImage;

class BlueChatComposer : public QTextEdit
{
	Q_OBJECT

public:
	explicit BlueChatComposer(QWidget *parent = nullptr);

	QString toIrcText() const;
	bool isBlank() const;

	void setNickCompletions(const QStringList &nicks) { mNicks = nicks; }
	void setColorsAllowed(bool allowed) { mColorsAllowed = allowed; }

public slots:
	void toggleBold();
	void toggleItalic();
	void toggleUnderline();
	void toggleStrike();
	void toggleMono();
	void setTextColor(const QColor &c);        // invalid colour = default
	void setTextBackground(const QColor &c);   // invalid colour = none
	void clearFormatting();
	void insertCodeBlock();
	void insertCode();      // inline code for a short selection, block otherwise

signals:
	void sendRequested();
	void imagePasted(const QImage &image);
	void typingActivity();
	void historyUp();

protected:
	void keyPressEvent(QKeyEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;
	bool canInsertFromMimeData(const QMimeData *source) const override;
	void insertFromMimeData(const QMimeData *source) override;

private:
	void completeNick();
	void mergeFormat(const QTextCharFormat &fmt);

	QStringList mNicks;
	bool mColorsAllowed = true;
	QString mCompletePrefix;
	int mCompleteIndex = -1;
	int mCompleteStart = -1;
};
