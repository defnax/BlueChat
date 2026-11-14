/*******************************************************************************
 * gui/BlueChatComposer.cpp                                                    *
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

#include "gui/BlueChatComposer.h"

#include <QImage>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>

#include "services/BlueChatMarkup.h"

static const int MonoProperty = QTextFormat::UserProperty + 1;

static inline QChar ctl(char c) { return QChar(ushort(uchar(c))); }

BlueChatComposer::BlueChatComposer(QWidget *parent) : QTextEdit(parent)
{
	setAcceptRichText(false);
	setTabChangesFocus(false);
	setPlaceholderText(tr("Write a message...  (Enter to send, Shift+Enter for a new line, Tab completes nicknames)"));
}

bool BlueChatComposer::isBlank() const
{
	return toPlainText().trimmed().isEmpty();
}

void BlueChatComposer::mergeFormat(const QTextCharFormat &fmt)
{
	QTextCursor c = textCursor();
	if (c.hasSelection()) c.mergeCharFormat(fmt);
	mergeCurrentCharFormat(fmt);
	setFocus();
}

void BlueChatComposer::toggleBold()
{
	QTextCharFormat f;
	f.setFontWeight(currentCharFormat().fontWeight() >= QFont::DemiBold ? QFont::Normal : QFont::Bold);
	mergeFormat(f);
}

void BlueChatComposer::toggleItalic()
{
	QTextCharFormat f;
	f.setFontItalic(!currentCharFormat().fontItalic());
	mergeFormat(f);
}

void BlueChatComposer::toggleUnderline()
{
	QTextCharFormat f;
	f.setFontUnderline(!currentCharFormat().fontUnderline());
	mergeFormat(f);
}

void BlueChatComposer::toggleStrike()
{
	QTextCharFormat f;
	f.setFontStrikeOut(!currentCharFormat().fontStrikeOut());
	mergeFormat(f);
}

void BlueChatComposer::toggleMono()
{
	const bool on = !currentCharFormat().boolProperty(MonoProperty);
	QTextCharFormat f;
	f.setProperty(MonoProperty, on);
	f.setFontFixedPitch(on);
	f.setFontFamily(on ? QStringLiteral("monospace") : font().family());
	mergeFormat(f);
}

void BlueChatComposer::setTextColor(const QColor &c)
{
	QTextCursor cur = textCursor();
	if (!c.isValid())
	{
		QTextCharFormat f = currentCharFormat();
		f.clearForeground();
		if (cur.hasSelection())
		{
			// mergeCharFormat cannot remove a property: rewrite the selection.
			QTextCharFormat sel = cur.charFormat();
			sel.clearForeground();
			cur.setCharFormat(sel);
		}
		setCurrentCharFormat(f);
		setFocus();
		return;
	}
	QTextCharFormat f;
	f.setForeground(c);
	mergeFormat(f);
}

void BlueChatComposer::setTextBackground(const QColor &c)
{
	QTextCursor cur = textCursor();
	if (!c.isValid())
	{
		QTextCharFormat f = currentCharFormat();
		f.clearBackground();
		if (cur.hasSelection())
		{
			QTextCharFormat sel = cur.charFormat();
			sel.clearBackground();
			cur.setCharFormat(sel);
		}
		setCurrentCharFormat(f);
		setFocus();
		return;
	}
	QTextCharFormat f;
	f.setBackground(c);
	mergeFormat(f);
}

void BlueChatComposer::clearFormatting()
{
	QTextCursor c = textCursor();
	if (c.hasSelection()) c.setCharFormat(QTextCharFormat());
	else
	{
		c.select(QTextCursor::Document);
		c.setCharFormat(QTextCharFormat());
	}
	setCurrentCharFormat(QTextCharFormat());
	setFocus();
}

/*****************************************************************************
 * Conversion to IRC formatted text
 *****************************************************************************/

namespace {

struct FmtState
{
	bool bold = false, italic = false, underline = false, strike = false, mono = false;
	QColor fg, bg;
};

QString two(int n) { return QString::number(n).rightJustified(2, QLatin1Char('0')); }

int paletteIndex(const QColor &c)
{
	for (int i = 0; i < BlueChat::PALETTE_SIZE; ++i)
		if (QColor(QString::fromLatin1(BlueChat::paletteColor(i))) == QColor(c.rgb())) return i;
	return -1;
}

QString colorCode(const QColor &fg, const QColor &bg)
{
	if (!fg.isValid() && !bg.isValid()) return QString(ctl(BlueChat::FMT_COLOR));
	const int fi = fg.isValid() ? paletteIndex(fg) : 99;
	const int bi = bg.isValid() ? paletteIndex(bg) : -2;
	if (fi >= 0 && bi != -1)
	{
		QString s = QString(ctl(BlueChat::FMT_COLOR)) + two(fi);
		if (bg.isValid()) s += QLatin1Char(',') + two(bi);
		return s;
	}
	// Free RGB colour: 0x04RRGGBB[,RRGGBB]
	const QColor f = fg.isValid() ? fg : QColor(Qt::black);
	QString s = QString(ctl(BlueChat::FMT_HEXCOLOR)) + f.name().mid(1).toUpper();
	if (bg.isValid()) s += QLatin1Char(',') + bg.name().mid(1).toUpper();
	return s;
}

} // namespace

QString BlueChatComposer::toIrcText() const
{
	QString out;
	FmtState cur;
	bool first = true;
	for (QTextBlock blk = document()->begin(); blk.isValid(); blk = blk.next())
	{
		if (!first) out += QLatin1Char('\n');
		first = false;
		for (QTextBlock::iterator it = blk.begin(); !it.atEnd(); ++it)
		{
			const QTextFragment frag = it.fragment();
			if (!frag.isValid()) continue;
			const QTextCharFormat cf = frag.charFormat();
			FmtState n;
			n.bold = cf.fontWeight() >= QFont::DemiBold;
			n.italic = cf.fontItalic();
			n.underline = cf.fontUnderline();
			n.strike = cf.fontStrikeOut();
			n.mono = cf.boolProperty(MonoProperty);
			if (mColorsAllowed)
			{
				if (cf.hasProperty(QTextFormat::ForegroundBrush) && cf.foreground().style() != Qt::NoBrush)
					n.fg = cf.foreground().color();
				if (cf.hasProperty(QTextFormat::BackgroundBrush) && cf.background().style() != Qt::NoBrush)
					n.bg = cf.background().color();
			}

			if (n.bold != cur.bold) out += ctl(BlueChat::FMT_BOLD);
			if (n.italic != cur.italic) out += ctl(BlueChat::FMT_ITALIC);
			if (n.underline != cur.underline) out += ctl(BlueChat::FMT_UNDERLINE);
			if (n.strike != cur.strike) out += ctl(BlueChat::FMT_STRIKE);
			if (n.mono != cur.mono) out += ctl(BlueChat::FMT_MONO);
			bool colorJustSet = false;
			if (n.fg != cur.fg || n.bg != cur.bg)
			{
				out += colorCode(n.fg, n.bg);
				colorJustSet = true;
			}

			QString text = frag.text();
			text.replace(QChar::LineSeparator, QLatin1Char('\n'));
			text.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
			text.replace(QChar::Nbsp, QLatin1Char(' '));
			// Never let the user smuggle raw control codes in.
			QString clean;
			clean.reserve(text.size());
			for (const QChar ch : text)
				if (ch.unicode() >= 0x20 || ch == QLatin1Char('\n') || ch == QLatin1Char('\t')) clean += ch;
			// A digit or comma right after a colour code would be read as part of it.
			if (colorJustSet && !clean.isEmpty() && (clean.at(0).isDigit() || clean.at(0) == QLatin1Char(',')))
				out += QString(ctl(BlueChat::FMT_BOLD)) + ctl(BlueChat::FMT_BOLD);
			out += clean;
			cur = n;
		}
	}
	return out;
}

/*****************************************************************************
 * Keys and paste
 *****************************************************************************/

void BlueChatComposer::keyPressEvent(QKeyEvent *e)
{
	const bool ctrl = e->modifiers() & Qt::ControlModifier;
	// Ctrl+Shift+C: insert a code block and put the cursor inside it.
	if (e->key() == Qt::Key_C && (e->modifiers() & Qt::ControlModifier) && (e->modifiers() & Qt::ShiftModifier))
	{
		insertCodeBlock();
		return;
	}
	// Inside an unclosed ``` block, Enter adds a line instead of sending.
	if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier)
	        && toPlainText().count(QStringLiteral("```")) % 2 == 1)
	{
		textCursor().insertText(QStringLiteral("\n"));
		return;
	}
	if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & Qt::ShiftModifier))
	{
		mCompleteIndex = -1;
		emit sendRequested();
		return;
	}
	if (e->key() == Qt::Key_Tab && e->modifiers() == Qt::NoModifier)
	{
		completeNick();
		return;
	}
	mCompleteIndex = -1;
	if (ctrl && e->key() == Qt::Key_B) { toggleBold(); return; }
	if (ctrl && e->key() == Qt::Key_I) { toggleItalic(); return; }
	if (ctrl && e->key() == Qt::Key_U) { toggleUnderline(); return; }
	if (ctrl && e->key() == Qt::Key_S && (e->modifiers() & Qt::ShiftModifier)) { toggleStrike(); return; }
	if (e->key() == Qt::Key_Up && document()->isEmpty())
	{
		emit historyUp();
		return;
	}
	QTextEdit::keyPressEvent(e);
	if (!e->text().isEmpty() && !document()->isEmpty()) emit typingActivity();
}

void BlueChatComposer::completeNick()
{
	QTextCursor c = textCursor();
	if (mCompleteIndex < 0)
	{
		QTextCursor w = c;
		w.movePosition(QTextCursor::StartOfWord, QTextCursor::KeepAnchor);
		mCompletePrefix = w.selectedText();
		if (mCompletePrefix.isEmpty()) return;
		mCompleteStart = w.selectionStart();
	}
	QStringList matches;
	for (const QString &n : mNicks)
		if (n.startsWith(mCompletePrefix, Qt::CaseInsensitive)) matches << n;
	if (matches.isEmpty()) { mCompleteIndex = -1; return; }
	mCompleteIndex = (mCompleteIndex + 1) % matches.size();
	c.setPosition(mCompleteStart);
	c.setPosition(textCursor().position(), QTextCursor::KeepAnchor);
	c.insertText(matches.at(mCompleteIndex) + (mCompleteStart == 0 ? QStringLiteral(": ") : QStringLiteral(" ")));
	setTextCursor(c);
}

bool BlueChatComposer::canInsertFromMimeData(const QMimeData *source) const
{
	return source->hasImage() || source->hasText() || QTextEdit::canInsertFromMimeData(source);
}

void BlueChatComposer::insertFromMimeData(const QMimeData *source)
{
	if (source->hasImage())
	{
		const QImage img = qvariant_cast<QImage>(source->imageData());
		if (!img.isNull()) { emit imagePasted(img); return; }
	}
	// Plain text only: pasted HTML formatting is never kept.
	if (source->hasText()) insertPlainText(source->text());
}

void BlueChatComposer::insertCodeBlock()
{
	QTextCursor c = textCursor();
	const QString selected = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
	const bool newLine = c.position() > 0 && !c.atBlockStart();
	c.insertText(QString(newLine ? "\n" : "") + QStringLiteral("```\n") + selected);
	const int inside = c.position();
	c.insertText(QStringLiteral("\n```"));
	c.setPosition(inside);
	setTextCursor(c);
	setFocus();
}

void BlueChatComposer::insertCode()
{
	QTextCursor c = textCursor();
	const QString t = c.selectedText();
	if (!t.isEmpty() && !t.contains(QChar::ParagraphSeparator) && t.size() <= 60)
	{
		c.insertText(QStringLiteral("`") + t + QStringLiteral("`"));
		setTextCursor(c);
		setFocus();
		return;
	}
	insertCodeBlock();
}

void BlueChatComposer::contextMenuEvent(QContextMenuEvent *e)
{
	QMenu *menu = createStandardContextMenu();
	menu->addSeparator();
	menu->addAction(tr("Insert code block (Ctrl+Shift+C)"), this, &BlueChatComposer::insertCodeBlock);
	menu->addAction(tr("Inline code"), this, [this]() {
		QTextCursor c = textCursor();
		const QString t = c.selectedText();
		c.insertText(QStringLiteral("`") + t + QStringLiteral("`"));
		if (t.isEmpty()) { c.movePosition(QTextCursor::Left); setTextCursor(c); }
	});
	menu->exec(e->globalPos());
	delete menu;
}
