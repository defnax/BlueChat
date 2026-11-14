/*******************************************************************************
 * gui/BlueChatNotify.h                                                        *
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
/* Bridge from the service (RetroShare threads) to the GUI thread. */
#pragma once

#include <QObject>
#include <QString>

#include "interface/rsBlueChat.h"

class BlueChatNotify : public QObject, public BlueChatNotifyClient
{
	Q_OBJECT

public:
	explicit BlueChatNotify(QObject *parent = nullptr) : QObject(parent) {}

	// BlueChatNotifyClient: called from RetroShare threads, the signals are
	// delivered to GUI objects through queued connections.
	void bcRoomListChanged() override { emit roomListChanged(); }
	void bcRoomChanged(const std::string &roomId) override { emit roomChanged(q(roomId)); }
	void bcMembersChanged(const std::string &roomId) override { emit membersChanged(q(roomId)); }
	void bcMessage(const std::string &roomId, const std::string &msgId, bool mentionsMe) override
	{ emit messageReceived(q(roomId), q(msgId), mentionsMe); }
	void bcMessageUpdated(const std::string &roomId, const std::string &msgId) override
	{ emit messageUpdated(q(roomId), q(msgId)); }
	void bcEvent(const BlueChat::RoomEvent &event) override
	{ emit eventReceived(q(event.roomId), int(event.kind), q(BlueChat::describeEvent(event))); }
	void bcError(const std::string &roomId, int code, const std::string &text) override
	{ emit errorReceived(q(roomId), code, q(text)); }
	void bcTyping(const std::string &roomId, const std::string &id, const std::string &nick) override
	{ emit typing(q(roomId), q(id), q(nick)); }
	void bcInvite(const std::string &roomId) override { emit inviteReceived(q(roomId)); }
	void bcPublicRoomsChanged() override { emit publicRoomsChanged(); }

signals:
	void roomListChanged();
	void roomChanged(const QString &roomId);
	void membersChanged(const QString &roomId);
	void messageReceived(const QString &roomId, const QString &msgId, bool mentionsMe);
	void messageUpdated(const QString &roomId, const QString &msgId);
	void eventReceived(const QString &roomId, int kind, const QString &text);
	void errorReceived(const QString &roomId, int code, const QString &text);
	void typing(const QString &roomId, const QString &id, const QString &nick);
	void inviteReceived(const QString &roomId);
	void publicRoomsChanged();

private:
	static QString q(const std::string &s) { return QString::fromStdString(s); }
};
