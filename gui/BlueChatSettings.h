/*******************************************************************************
 * gui/BlueChatSettings.h                                                      *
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
/* GUI preferences, stored per RetroShare account in <account>/BlueChat/gui.ini */
#pragma once

#include <QString>
#include <QStringList>
#include <QVariant>

class BlueChatSettings
{
public:
	static bool showJoinPart();
	static void setShowJoinPart(bool on);
	static bool compactMode();
	static void setCompactMode(bool on);
	static bool showFormatBar();
	static void setShowFormatBar(bool on);
	static QStringList recentEmoji();
	static void addRecentEmoji(const QString &emoji);
	// Chat text size in points, changed with Ctrl+mouse wheel. 0 = default
	// (1.2 x the RetroShare window font).
	static double chatFontSize();
	static void setChatFontSize(double pt);
	static bool alertOnMention();
	static void setAlertOnMention(bool on);

	// Folder with sticker packs: <account>/BlueChat/stickers/<pack>/*.png|svg|webp|gif
	static QString stickersDir();
	static QString dataDir();

private:
	static QVariant value(const QString &key, const QVariant &def);
	static void setValue(const QString &key, const QVariant &v);
};
