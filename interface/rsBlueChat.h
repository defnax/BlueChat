/*******************************************************************************
 * interface/rsBlueChat.h                                                      *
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
/* Public interface of the BlueChat service, used by the GUI. No Qt here. */
#pragma once

#include <cstdint>
#include <list>
#include <set>
#include <string>
#include <vector>

#include <retroshare/rstypes.h>
#include <retroshare/rsgxsifacetypes.h>

#include "services/BlueChatProtocol.h"

enum class BlueChatRoomStatus : uint8_t
{
	Hosting,      // unused since the mesh version (kept for compatibility)
	Connecting,   // asking the members for the room key / loading the room
	Joined,       // we have the room key and state
	Offline,      // none of our friends in the room is online
	Rejected,     // unused
	Removed       // kicked, banned or room closed
};

enum class BlueChatVerify : uint8_t
{
	Pending,      // our own message, not echoed by the host yet
	HostVerified, // not verified yet: the author identity key is not loaded
	Valid,        // we verified the author signature ourselves
	Invalid       // signature does not match: never shown as authentic
};

struct BlueChatMessage
{
	BlueChat::ChatMessage msg;
	BlueChatVerify        verify = BlueChatVerify::HostVerified;
	bool                  deleted = false;
	bool                  mentionsMe = false;
	bool                  local = false;    // written by one of our identities
};

struct BlueChatRoomInfo
{
	std::string                     roomId;
	RsGxsId                         ownId;       // identity we use in this room
	bool                            hosted = false;   // we are the owner
	bool                            mine = false;     // owned by one of our identities, maybe not the one we use here
	BlueChatRoomStatus              status = BlueChatRoomStatus::Connecting;
	std::string                     statusText;
	BlueChat::RoomState             state;       // public copy for members
	BlueChat::Role                  myRole = BlueChat::Role::Member;
	std::vector<BlueChat::MemberInfo> members;
	uint32_t                        unread = 0;
	uint32_t                        mentions = 0;
	bool                            autoJoin = true;
	uint64_t                        lastActivity = 0;
};

struct BlueChatInvite
{
	BlueChat::InviteInfo info;
	RsGxsId              toId;        // our identity that was invited
	uint64_t             received = 0;
};

struct BlueChatCreateParams
{
	std::string          name;
	std::string          topic;
	std::string          welcome;
	RsGxsId              ownerId;
	uint32_t             features = BlueChat::FEAT_DEFAULT;
	uint32_t             modes = BlueChat::MODE_DEFAULT;
	std::string          password;     // non empty -> +k
	uint32_t             userLimit = 0;
	uint32_t             slowMode = 0;
	std::set<RsGxsId>    moderators;
	std::set<RsGxsId>    invites;
};

// Implemented by the GUI. Called from RetroShare threads, never with the
// service mutex held: the implementation must only queue work to the GUI
// thread (the Qt bridge uses queued signals).
class BlueChatNotifyClient
{
public:
	virtual ~BlueChatNotifyClient() {}
	virtual void bcRoomListChanged() = 0;
	virtual void bcRoomChanged(const std::string &roomId) = 0;
	virtual void bcMembersChanged(const std::string &roomId) = 0;
	virtual void bcMessage(const std::string &roomId, const std::string &msgId, bool mentionsMe) = 0;
	virtual void bcMessageUpdated(const std::string &roomId, const std::string &msgId) = 0;
	virtual void bcEvent(const BlueChat::RoomEvent &event) = 0;
	virtual void bcError(const std::string &roomId, int code, const std::string &text) = 0;
	virtual void bcTyping(const std::string &roomId, const std::string &id, const std::string &nick) = 0;
	virtual void bcInvite(const std::string &roomId) = 0;
	virtual void bcPublicRoomsChanged() = 0;
};

class RsBlueChat;
extern RsBlueChat *rsBlueChat;

class RsBlueChat
{
public:
	virtual ~RsBlueChat() {}

	virtual void setNotifyClient(BlueChatNotifyClient *client) = 0;

	// Rooms
	virtual bool createRoom(const BlueChatCreateParams &p, std::string &roomId, std::string &error) = 0;
	virtual bool joinRoom(const std::string &roomId, const RsGxsId &hostId, const RsGxsId &ownId,
	                      const std::string &password, std::string &error,
	                      const std::string &nameHint = std::string()) = 0;
	virtual bool leaveRoom(const std::string &roomId) = 0;           // member: leave; owner: stop hosting
	virtual bool deleteRoom(const std::string &roomId) = 0;          // owner: close for everybody
	virtual bool reconnectRoom(const std::string &roomId) = 0;
	virtual void setAutoJoin(const std::string &roomId, bool autoJoin) = 0;

	virtual void getRooms(std::list<BlueChatRoomInfo> &rooms) = 0;
	virtual bool getRoom(const std::string &roomId, BlueChatRoomInfo &info) = 0;
	virtual bool getMessages(const std::string &roomId, std::vector<BlueChatMessage> &msgs) = 0;
	virtual bool getMessage(const std::string &roomId, const std::string &msgId, BlueChatMessage &msg) = 0;
	virtual void markRead(const std::string &roomId) = 0;
	virtual void clearHistory(const std::string &roomId) = 0;

	// Talking
	virtual bool sendMessage(const std::string &roomId, BlueChat::MsgKind kind, const std::string &text,
	                         const std::string &blob, const std::string &mime, const std::string &replyTo,
	                         std::string &error) = 0;
	virtual bool sendAdmin(const BlueChat::AdminCommand &cmd, std::string &error) = 0;
	virtual void sendTyping(const std::string &roomId) = 0;

	// Invitations
	virtual bool inviteToRoom(const std::string &roomId, const RsGxsId &who, std::string &error) = 0;
	virtual void getInvites(std::list<BlueChatInvite> &invites) = 0;
	virtual bool acceptInvite(const std::string &roomId, const std::string &password, std::string &error) = 0;
	virtual void declineInvite(const std::string &roomId) = 0;

	// Rooms with +L announced by friends
	virtual void getPublicRooms(std::vector<BlueChat::PublicRoom> &rooms) = 0;

	// "bluechat:<roomId>@<hostId>?n=<name>" links to share a room.
	virtual std::string roomLink(const std::string &roomId) = 0;
	virtual bool parseRoomLink(const std::string &link, std::string &roomId, RsGxsId &hostId, std::string &name) = 0;

	// Settings
	virtual bool keepHistory() = 0;
	virtual void setKeepHistory(bool keep) = 0;
	virtual RsGxsId defaultIdentity() = 0;
	virtual void setDefaultIdentity(const RsGxsId &id) = 0;
};
