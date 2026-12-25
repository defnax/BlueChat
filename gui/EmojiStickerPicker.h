/*******************************************************************************
 * gui/EmojiStickerPicker.h                                                    *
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
/* Emoji picker (categories, search, recently used, quick reactions) and stickers. */
#pragma once

#include <QDialog>
#include <QIcon>
#include <QStringList>

class QToolButton;
namespace Ui { class EmojiStickerPicker; }

class EmojiStickerPicker : public QDialog
{
	Q_OBJECT

public:
	EmojiStickerPicker(QWidget *parent, bool emoji, bool stickers);
	~EmojiStickerPicker() override;

	void popup(const QPoint &globalPos);

	// Language of the emoji names and search keywords (RetroShare language code).
	static void setLanguage(const QString &languageCode);

signals:
	void emojiSelected(const QString &text);
	void stickerSelected(const QString &path, const QString &name);

private slots:
	void showCategory(const QString &category);
	void search(const QString &text);
	void loadPack(int index);

private:
	void fillList(const QStringList &emoji);
	void choose(const QString &emoji);
	QFont emojiFont(qreal scale) const;
	QIcon emojiIcon(const QString &emoji) const;

	Ui::EmojiStickerPicker *ui;
	QString mCategory;
};
