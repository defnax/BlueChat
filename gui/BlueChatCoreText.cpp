/*******************************************************************************
 * gui/BlueChatCoreText.cpp                                                    *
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

#include "gui/BlueChatCoreText.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

using namespace BlueChat;

QString BlueChatCore::role(Role r)
{
	switch (r)
	{
	case Role::Owner:     return tr("Owner");
	case Role::Admin:     return tr("Admin");
	case Role::Moderator: return tr("Moderator");
	case Role::Voice:     return tr("Voice");
	case Role::Member:    break;
	}
	return tr("Member");
}

// One English feature name of describeFeatures() -> translated.
static QString featureName(const QString &f)
{
	if (f == "files")            return BlueChatCore::tr("files");
	if (f == "pictures")         return BlueChatCore::tr("pictures");
	if (f == "RetroShare links") return BlueChatCore::tr("RetroShare links");
	if (f == "key links")        return BlueChatCore::tr("key links");
	if (f == "http links")       return BlueChatCore::tr("http links");
	if (f == "stickers")         return BlueChatCore::tr("stickers");
	if (f == "markup")           return BlueChatCore::tr("markup");
	if (f == "colors")           return BlueChatCore::tr("colors");
	if (f == "emoji")            return BlueChatCore::tr("emoji");
	if (f == "plain text only")  return BlueChatCore::tr("plain text only");
	return f;
}

static QString featureList(const QString &english)
{
	QStringList out;
	for (const QString &f : english.split(", "))
		if (!f.isEmpty()) out << featureName(f);
	return out.join(BlueChatCore::tr(", ", "list separator"));
}

QString BlueChatCore::features(uint32_t f)
{
	return featureList(QString::fromStdString(describeFeatures(f)));
}

QString BlueChatCore::duration(uint64_t s)
{
	// Short units: no plural forms needed in any language.
	if (s == 0) return tr("permanently");
	if (s % 86400 == 0) return tr("%1 d", "days").arg(s / 86400);
	if (s % 3600 == 0)  return tr("%1 h", "hours").arg(s / 3600);
	if (s % 60 == 0)    return tr("%1 min", "minutes").arg(s / 60);
	return tr("%1 s", "seconds").arg(s);
}

// formatDuration() output ("permanently", "2 days", "1 hour"...) -> translated.
static QString durationText(const QString &english)
{
	if (english == "permanently") return BlueChatCore::duration(0);
	static const QRegularExpression re("^(\\d+) (day|days|hour|hours|minute|minutes|seconds)$");
	const QRegularExpressionMatch m = re.match(english);
	if (!m.hasMatch()) return english;
	const uint64_t n = m.captured(1).toULongLong();
	const QString u = m.captured(2);
	const uint64_t mult = u.startsWith("day") ? 86400 : u.startsWith("hour") ? 3600 : u.startsWith("minute") ? 60 : 1;
	return BlueChatCore::duration(n * mult);
}

static QString roleText(const QString &english)
{
	if (english == "a regular member") return BlueChatCore::tr("a regular member");
	if (english == "Owner")     return BlueChatCore::role(Role::Owner);
	if (english == "Admin")     return BlueChatCore::role(Role::Admin);
	if (english == "Moderator") return BlueChatCore::role(Role::Moderator);
	if (english == "Voice")     return BlueChatCore::role(Role::Voice);
	if (english == "Member")    return BlueChatCore::role(Role::Member);
	return english;
}

// " (reason)" part of an event, kept as written by the moderator.
static QString why(const QString &reason)
{
	return reason.isEmpty() ? QString() : BlueChatCore::tr(" (%1)", "reason").arg(reason);
}

QString BlueChatCore::text(const std::string &english)
{
	return text(QString::fromStdString(english));
}

QString BlueChatCore::text(const QString &e)
{
	if (e.isEmpty()) return e;

	// Fixed texts.
	static QHash<QString, QString> fixed;
	if (fixed.isEmpty())
	{
		const char *list[] = {
		    QT_TR_NOOP("Room created. It lives on the computers of its members and keeps working while you are offline."),
		    QT_TR_NOOP("None of your online friends is in this room: your messages are delivered when one connects."),
		    QT_TR_NOOP("Waiting for a friend who is in this room to come online..."),
		    QT_TR_NOOP("Asking the members for the room key..."),
		    QT_TR_NOOP("Waiting for the owner's identity key to check the room..."),
		    QT_TR_NOOP("Loading the room..."),
		    QT_TR_NOOP("Connecting..."),
		    QT_TR_NOOP("Identity service not available"),
		    QT_TR_NOOP("Could not serialise the signature"),
		    QT_TR_NOOP("You do not have the room key yet."),
		    QT_TR_NOOP("Encryption failed."),
		    QT_TR_NOOP("The room state is not loaded yet."),
		    QT_TR_NOOP("Permission denied."),
		    QT_TR_NOOP("Please give the room a name."),
		    QT_TR_NOOP("Please choose one of your identities as owner."),
		    QT_TR_NOOP("Invalid room link."),
		    QT_TR_NOOP("Please choose one of your identities."),
		    QT_TR_NOOP("Unknown room."),
		    QT_TR_NOOP("Not connected to the room yet."),
		    QT_TR_NOOP("You are muted in this room."),
		    QT_TR_NOOP("The room is moderated (+m): only voiced members can talk."),
		    QT_TR_NOOP("You may not talk in this room."),
		    QT_TR_NOOP("Colors are disabled in this room (+c)."),
		    QT_TR_NOOP("Only moderators can send notices."),
		    QT_TR_NOOP("Picture too big."),
		    QT_TR_NOOP("This invitation expired."),
		    QT_TR_NOOP("Slow mode disabled"),
		    QT_TR_NOOP("Invitation removed"),
		    QT_TR_NOOP("Welcome message removed"),
		    QT_TR_NOOP("Welcome message updated"),
		    QT_TR_NOOP("The room key was renewed"),
		    QT_TR_NOOP("A message was deleted"),
		    QT_TR_NOOP("The room is closed."),
		    QT_TR_NOOP("Malformed command."),
		    QT_TR_NOOP("Banned identities cannot moderate."),
		    QT_TR_NOOP("Unknown identity."),
		    QT_TR_NOOP("The owner cannot be targeted."),
		    QT_TR_NOOP("The room name cannot be empty."),
		    QT_TR_NOOP("This identity is not banned."),
		    QT_TR_NOOP("This identity is not muted."),
		    QT_TR_NOOP("Bad key id."),
		};
		for (const char *s : list) fixed.insert(QString::fromUtf8(s), tr(s));
	}
	auto f = fixed.constFind(e);
	if (f != fixed.constEnd()) return f.value();

	// Texts with names, durations, reasons. Order matters: the most specific first.
	static const QString dur = "(permanently|\\d+ (?:day|days|hour|hours|minute|minutes|seconds))";
	static const QString reason = "(?: \\((.*)\\))?";
	struct Rule { QRegularExpression re; int id; };
	static const Rule rules[] = {
		{ QRegularExpression("^(.+) joined the room$"), 1 },
		{ QRegularExpression("^(.+?) left the room" + reason + "$"), 2 },
		{ QRegularExpression("^(.+) was kicked by (.+?)" + reason + "$"), 3 },
		{ QRegularExpression("^(.+) was banned " + dur + " by (.+?)" + reason + "$"), 4 },
		{ QRegularExpression("^(.+) was unbanned by (.+)$"), 5 },
		{ QRegularExpression("^(.+) cleared the topic$"), 6 },
		{ QRegularExpression("^(.+?) changed the topic to: (.*)$"), 7 },
		{ QRegularExpression("^(.+?) renamed the room to (.*)$"), 8 },
		{ QRegularExpression("^(.+?) sets mode (.*)$"), 9 },
		{ QRegularExpression("^(.+?) changed the chat features: (.*)$"), 10 },
		{ QRegularExpression("^(.+) was muted for " + dur + " by (.+)$"), 11 },
		{ QRegularExpression("^(.+) was muted by (.+)$"), 12 },
		{ QRegularExpression("^(.+) was unmuted by (.+)$"), 13 },
		{ QRegularExpression("^(.+?) made (.+) (Owner|Admin|Moderator|Voice|a regular member)$"), 14 },
		{ QRegularExpression("^The room was closed by (.+?)" + reason + "$"), 15 },
		{ QRegularExpression("^You were banned by (.+?)(?:: (.*))?$"), 16 },
		{ QRegularExpression("^You were kicked by (.+?)(?:: (.*))?$"), 17 },
		{ QRegularExpression("^Slow mode set to " + dur + "$"), 18 },
		{ QRegularExpression("^Not allowed in this room: (.*)\\.$"), 19 },
		{ QRegularExpression("^Message too long \\(max (\\d+) bytes\\)\\.$"), 20 },
		{ QRegularExpression("^Could not sign with your identity \\(error (-?\\d+)\\)$"), 21 },
		{ QRegularExpression("^Permission denied for the role (Owner|Admin|Moderator|Voice|Member)\\.$"), 23 },
		{ QRegularExpression("^(.+?) invited (.+)$"), 22 },
	};
	for (const Rule &r : rules)
	{
		const QRegularExpressionMatch m = r.re.match(e);
		if (!m.hasMatch()) continue;
		auto c = [&m](int i) { return m.captured(i); };
		switch (r.id)
		{
		case 1:  return tr("%1 joined the room").arg(c(1));
		case 2:  return tr("%1 left the room").arg(c(1)) + why(c(2));
		case 3:  return tr("%1 was kicked by %2").arg(c(1), c(2)) + why(c(3));
		case 4:  return (c(2) == "permanently" ? tr("%1 was banned permanently by %2").arg(c(1), c(3))
		                                       : tr("%1 was banned for %2 by %3").arg(c(1), durationText(c(2)), c(3))) + why(c(4));
		case 5:  return tr("%1 was unbanned by %2").arg(c(1), c(2));
		case 6:  return tr("%1 cleared the topic").arg(c(1));
		case 7:  return tr("%1 changed the topic to: %2").arg(c(1), c(2));
		case 8:  return tr("%1 renamed the room to %2").arg(c(1), c(2));
		case 9:  return tr("%1 sets mode %2").arg(c(1), c(2));
		case 10: return tr("%1 changed the chat features: %2").arg(c(1), featureList(c(2)));
		case 11: return tr("%1 was muted for %2 by %3").arg(c(1), durationText(c(2)), c(3));
		case 12: return tr("%1 was muted by %2").arg(c(1), c(2));
		case 13: return tr("%1 was unmuted by %2").arg(c(1), c(2));
		case 14: return c(3) == "a regular member" ? tr("%1 made %2 a regular member").arg(c(1), c(2))
		                                           : tr("%1 made %2 %3").arg(c(1), c(2), roleText(c(3)));
		case 15: return tr("The room was closed by %1").arg(c(1)) + why(c(2));
		case 16: return c(2).isEmpty() ? tr("You were banned by %1").arg(c(1))
		                               : tr("You were banned by %1: %2").arg(c(1), c(2));
		case 17: return c(2).isEmpty() ? tr("You were kicked by %1").arg(c(1))
		                               : tr("You were kicked by %1: %2").arg(c(1), c(2));
		case 18: return tr("Slow mode set to %1").arg(durationText(c(1)));
		case 19: return tr("Not allowed in this room: %1.").arg(featureList(c(1)));
		case 20: return tr("Message too long (max %1 bytes).").arg(c(1));
		case 21: return tr("Could not sign with your identity (error %1)").arg(c(1));
		case 22: return tr("%1 invited %2").arg(c(1), c(2));
		case 23: return tr("Permission denied for the role %1.").arg(roleText(c(1)));
		}
	}
	return e;
}
