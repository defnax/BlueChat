/*******************************************************************************
 * gui/BlueChatSettings.cpp                                                    *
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

#include "gui/BlueChatSettings.h"

#include <QDir>
#include <QSettings>

#include <retroshare/rsinit.h>

QString BlueChatSettings::dataDir()
{
	const QString dir = QString::fromStdString(RsAccounts::AccountDirectory()) + "/BlueChat";
	QDir().mkpath(dir);
	return dir;
}

QString BlueChatSettings::stickersDir()
{
	const QString dir = dataDir() + "/stickers";
	QDir().mkpath(dir);
	return dir;
}

QVariant BlueChatSettings::value(const QString &key, const QVariant &def)
{
	QSettings s(dataDir() + "/gui.ini", QSettings::IniFormat);
	return s.value(key, def);
}

void BlueChatSettings::setValue(const QString &key, const QVariant &v)
{
	QSettings s(dataDir() + "/gui.ini", QSettings::IniFormat);
	s.setValue(key, v);
}

bool BlueChatSettings::showJoinPart() { return value("showJoinPart", true).toBool(); }
void BlueChatSettings::setShowJoinPart(bool on) { setValue("showJoinPart", on); }
bool BlueChatSettings::compactMode() { return value("compactMode", false).toBool(); }
void BlueChatSettings::setCompactMode(bool on) { setValue("compactMode", on); }
bool BlueChatSettings::showFormatBar() { return value("showFormatBar", false).toBool(); }
void BlueChatSettings::setShowFormatBar(bool on) { setValue("showFormatBar", on); }
QStringList BlueChatSettings::recentEmoji() { return value("recentEmoji", QStringList()).toStringList(); }

void BlueChatSettings::addRecentEmoji(const QString &emoji)
{
	QStringList l = recentEmoji();
	l.removeAll(emoji);
	l.prepend(emoji);
	while (l.size() > 32) l.removeLast();
	setValue("recentEmoji", l);
}

bool BlueChatSettings::alertOnMention() { return value("alertOnMention", true).toBool(); }
void BlueChatSettings::setAlertOnMention(bool on) { setValue("alertOnMention", on); }

double BlueChatSettings::chatFontSize() { return value("chatFontSize", 0.0).toDouble(); }
void BlueChatSettings::setChatFontSize(double pt) { setValue("chatFontSize", pt); }
