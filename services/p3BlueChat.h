/*******************************************************************************
 * services/p3BlueChat.h                                                       *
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
 * BlueChat network service (mesh version, see BlueChatMesh.h).
 *
 * Rooms have no central host: room objects are flooded between the friends
 * that take part in the room, like chat lobbies, but everything is
 * encrypted with a room key and signed by its author. Each member replays
 * the signed moderation commands itself, so a room keeps working, and stays
 * moderated, while its owner is offline.
 *
 * Threading: recvItem() only queues data. Everything is processed from
 * tick() or from GUI calls under mMtx. Items are sent, the config saved and
 * the GUI notified after mMtx is released.
 */
#pragma once

#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "plugins/rspqiservice.h"
#include "util/rsthreads.h"
#include "serialiser/rstlvkeys.h"
#include <retroshare/rstypes.h>

#include "interface/rsBlueChat.h"
#include "services/BlueChatMesh.h"
#include "services/BlueChatProtocol.h"

class RsGixs;
class RsServiceControl;
class RsPluginHandler;

class p3BlueChat: public RsPQIService, public RsBlueChat
{
public:
	p3BlueChat(RsPluginHandler *handler);
	virtual ~p3BlueChat();

	void setGixs(RsGixs *gixs) { mGixs = gixs; }
	void shutdown();

	/***** p3Service *****/
	virtual int tick() override;
	virtual bool recvItem(RsItem *item) override;
	virtual RsServiceInfo getServiceInfo() override;

	/***** p3Config *****/
	virtual RsSerialiser *setupSerialiser() override;
	virtual bool saveList(bool &cleanup, std::list<RsItem*> &) override;
	virtual bool loadList(std::list<RsItem*> &load) override;
	virtual std::string configurationFileName() const { return "BlueChat.cfg"; }

	/***** RsBlueChat *****/
	virtual void setNotifyClient(BlueChatNotifyClient *client) override { mClient = client; }
	virtual bool createRoom(const BlueChatCreateParams &p, std::string &roomId, std::string &error) override;
	virtual bool joinRoom(const std::string &roomId, const RsGxsId &ownerId, const RsGxsId &ownId,
	                      const std::string &password, std::string &error,
	                      const std::string &nameHint = std::string()) override;
	virtual bool leaveRoom(const std::string &roomId) override;
	virtual bool deleteRoom(const std::string &roomId) override;
	virtual bool reconnectRoom(const std::string &roomId) override;
	virtual void setAutoJoin(const std::string &roomId, bool autoJoin) override;
	virtual void getRooms(std::list<BlueChatRoomInfo> &rooms) override;
	virtual bool getRoom(const std::string &roomId, BlueChatRoomInfo &info) override;
	virtual bool getMessages(const std::string &roomId, std::vector<BlueChatMessage> &msgs) override;
	virtual bool getMessage(const std::string &roomId, const std::string &msgId, BlueChatMessage &msg) override;
	virtual void markRead(const std::string &roomId) override;
	virtual void clearHistory(const std::string &roomId) override;
	virtual bool sendMessage(const std::string &roomId, BlueChat::MsgKind kind, const std::string &text,
	                         const std::string &blob, const std::string &mime, const std::string &replyTo,
	                         std::string &error) override;
	virtual bool sendAdmin(const BlueChat::AdminCommand &cmd, std::string &error) override;
	virtual void sendTyping(const std::string &roomId) override;
	virtual bool inviteToRoom(const std::string &roomId, const RsGxsId &who, std::string &error) override;
	virtual void getInvites(std::list<BlueChatInvite> &invites) override;
	virtual bool acceptInvite(const std::string &roomId, const std::string &password, std::string &error) override;
	virtual void declineInvite(const std::string &roomId) override;
	virtual void getPublicRooms(std::vector<BlueChat::PublicRoom> &rooms) override;
	virtual std::string roomLink(const std::string &roomId) override;
	virtual bool parseRoomLink(const std::string &link, std::string &roomId, RsGxsId &hostId, std::string &name) override;
	virtual bool keepHistory() override;
	virtual void setKeepHistory(bool keep) override;
	virtual RsGxsId defaultIdentity() override;
	virtual void setDefaultIdentity(const RsGxsId &id) override;

private:
	enum class Sig { Valid, Invalid, NoKey };

	struct PresenceInfo
	{
		std::string nick;
		uint64_t    lastSeen = 0;
		uint64_t    since = 0;
	};

	struct Room
	{
		std::string         roomId;
		RsGxsId             ownId;
		std::string         expectedOwner;    // from the link / invite, checked against the genesis
		std::string         password;
		bool                autoJoin = true;
		bool                removed = false;  // kicked, banned or closed
		std::string         removedText;
		uint64_t            joinedAt = 0;

		// keys we hold (keyId -> key) and keys authorized by the room
		std::map<std::string, BlueChat::RoomKey> keys;
		std::map<std::string, uint64_t>          authorized;
		std::set<std::string>                    committed;   // authorized keys whose id is a hash of the key

		// authority
		bool                 haveGenesis = false;
		bool                 waitingOwnerKey = false;
		BlueChat::Genesis    genesis;
		std::string          genesisRaw;
		std::map<std::string, BlueChat::AdminCommand> commands;   // cmdId ->
		std::map<std::string, std::string>            commandRaws;
		BlueChat::RoomState  state;
		bool                 closed = false;
		std::string          closedBy;
		std::set<std::string> deleted;

		// messages
		std::deque<BlueChatMessage>                   history;
		std::deque<std::pair<uint64_t, std::string> > messageRaws;  // for sync, oldest first
		std::vector<std::string>                      pendingRaws;  // not decryptable yet
		std::map<std::string, std::deque<uint64_t> >  flood;        // author -> post times

		std::map<std::string, PresenceInfo> presence;
		uint64_t lastPresenceSent = 0;
		uint64_t lastKeyRequest = 0;
		uint64_t lastSyncRequest = 0;
		uint64_t clearedAt = 0;      // "Clear history": older messages are not shown or synced again
		uint64_t lastTypingSent = 0;
		uint32_t unread = 0;
		uint32_t mentions = 0;
		uint64_t lastActivity = 0;
	};

	struct FriendState
	{
		std::set<std::string>  rooms;
		BlueChat::Reassembler  reasm;
		uint64_t               lastHello = 0;
	};

	struct PendingGrant
	{
		std::string roomId;
		RsGxsId     to;
		uint64_t    due = 0;
		uint64_t    expires = 0;
	};

	struct PendingInvite
	{
		BlueChat::InviteInfo info;
		RsGxsId              to;
		uint64_t             due = 0;
		uint64_t             expires = 0;
	};

	struct KnownPublicRoom
	{
		BlueChat::PublicRoom room;
		uint64_t             expires = 0;
	};

	/* ------------------------------------------------- processing (locked) */
	void locked_handleFrame(const RsPeerId &from, const std::string &frame);
	void locked_processEnvelope(const std::string &raw, const RsPeerId &from, bool fromSync, bool reprocess, bool trusted);
	bool locked_handleObject(Room &room, const BlueChat::Envelope &e, const std::string &raw, bool trusted);
	void locked_relay(const BlueChat::Envelope &e, const RsPeerId &except, bool toAllFriends);
	void locked_handleInvite(const BlueChat::Envelope &e);
	void locked_handleKeyRequest(Room &room, const BlueChat::KeyRequest &k);
	void locked_handleKeyGrant(Room &room, const BlueChat::KeyGrant &g);
	void locked_rebuild(Room &room, const std::string &newCmdId);
	void locked_reprocessPending(Room &room);
	void locked_addMessage(Room &room, BlueChatMessage m, bool notify);
	void locked_systemLine(Room &room, const std::string &text, uint64_t ts);
	void locked_updateStatus(Room &room);

	bool locked_publish(Room &room, BlueChat::ObjKind kind, const std::string &plain, std::string &error,
	                    const std::string &objId = std::string());
	bool locked_publishClear(Room &room, BlueChat::ObjKind kind, const std::string &payload);
	bool locked_issueCommand(Room &room, BlueChat::AdminCommand cmd, std::string &error);
	void locked_rotateKey(Room &room);
	void locked_sendKeyRequest(Room &room);
	void locked_sendPresence(Room &room, bool leaving);
	void locked_requestSync(Room &room, const RsPeerId &only = RsPeerId());
	void locked_sendHello(const RsPeerId &only = RsPeerId());
	bool locked_mayGrant(const Room &room, const BlueChat::KeyRequest &k, std::string &why);
	const BlueChat::RoomKey *locked_currentKey(const Room &room) const;
	bool locked_newKeyMissing(const Room &room) const;
	bool locked_keyAllowed(const Room &room, const BlueChat::RoomKey &k) const;
	std::string locked_sealFor(const Room &room, const std::string &actorId) const;
	std::vector<BlueChat::MemberInfo> locked_members(const Room &room) const;
	std::set<RsPeerId> locked_friendsInRoom(const std::string &roomId) const;
	void locked_fillInfo(const Room &room, BlueChatRoomInfo &info) const;
	bool locked_ownedByUs(const Room &room) const;   // the owner is one of our identities

	void locked_send(const RsPeerId &peer, const std::string &frame) { mOutbox.emplace_back(peer, frame); }
	void locked_notify(std::function<void(BlueChatNotifyClient*)> f) { mNotifications.push_back(std::move(f)); }
	void locked_requestKey(const RsGxsId &id);

	/* --------------------------------------------------------- crypto */
	bool seal(const BlueChat::RoomKey &key, BlueChat::Envelope &e, const std::string &plain);
	bool open(const BlueChat::RoomKey &key, const BlueChat::Envelope &e, std::string &plain);
	bool sign(const std::string &bytes, const RsGxsId &signer, std::string &signature, std::string &error);
	Sig  verify(const std::string &bytes, const std::string &signature, const std::string &signerId);
	std::string sha256hex(const std::string &s) const;
	std::string keyIdFor(const std::string &key) const;   // id that is a hash of the key
	std::string roomIdFor(const std::string &ownerId, const std::string &nonce) const;
	std::string hashKey(const std::string &roomId, const std::string &password) const;
	std::string randomBytes(size_t n) const;
	bool knownNick(const RsGxsId &id, std::string &nick) const;
	std::string newId(size_t bytes) const;
	std::string nickOf(const RsGxsId &id, const std::string &fallback = std::string()) const;
	// Public keys attached by members (Presence, KeyRequest, Genesis): no need to wait for GXS.
	std::string ownPublicKey(const RsGxsId &id);
	void learnKey(const std::string &blob, const std::string &claimedId);
	bool sealFor(const RsGxsId &to, const std::string &plain, std::string &sealed);
	void sendPendingInvites();
	static uint64_t now();

	void processInbox();
	void maintenance();
	void flushPending();

	/* ----------------------------------------------------------- state */
	RsMutex mMtx;
	std::map<std::string, Room>            mRooms;
	std::map<RsPeerId, FriendState>        mFriends;     // connected friends running BlueChat
	std::map<std::string, uint64_t>        mSeen;        // objId -> first seen
	std::map<std::string, BlueChatInvite>  mInvites;
	std::map<std::string, KnownPublicRoom> mPublicRooms;
	std::vector<PendingGrant>              mPendingGrants;
	std::vector<PendingInvite>             mPendingInvites;
	std::map<std::string, uint64_t>        mGrantSeen;   // roomId|toId -> last grant seen
	std::map<RsGxsId, uint64_t>            mKeyRequested;
	std::map<RsGxsId, RsTlvPublicRSAKey>   mKnownKeys;
	bool                                   mKeepHistory = true;
	bool                                   mLoading = false;
	RsGxsId                                mDefaultId;
	uint64_t                               mLastMaintenance = 0;
	uint64_t                               mLastFriendCheck = 0;
	uint64_t                               mLastAnnounce = 0;
	uint64_t                               mEventCounter = 0;

	std::vector<std::pair<RsPeerId, std::string> >             mOutbox;
	std::vector<std::function<void(BlueChatNotifyClient*)> >   mNotifications;
	bool                                                        mConfigDirty = false;
	bool                                                        mHistoryDirty = false;

	std::mutex                                       mInboxMtx;
	std::deque<std::pair<RsPeerId, std::string> >    mInbox;

	std::atomic<bool>                   mShutDown { false };
	RsGixs                              *mGixs = nullptr;
	RsServiceControl                    *mServiceControl = nullptr;
	std::atomic<BlueChatNotifyClient*>  mClient { nullptr };
};
