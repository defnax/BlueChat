/*******************************************************************************
 * services/p3BlueChat.cc                                                      *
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

#include "services/p3BlueChat.h"
#include "services/rsBlueChatItems.h"
#include "services/BlueChatMarkup.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iostream>

#include "crypto/chacha20.h"
#include "gxs/rsgixs.h"
#include "gxs/gxssecurity.h"
#include "rsitems/rsconfigitems.h"
#include "serialiser/rstlvkeys.h"
#include "util/rsdir.h"
#include "util/rsrandom.h"
#include <retroshare/rsidentity.h>
#include <retroshare/rspeers.h>
#include <retroshare/rsplugin.h>
#include <retroshare/rsreputations.h>
#include <retroshare/rsservicecontrol.h>

using namespace BlueChat;

RsBlueChat *rsBlueChat = nullptr;

static const uint64_t PRESENCE_INTERVAL   = 120;   // "I am here", encrypted
static const uint64_t PRESENCE_TIMEOUT    = 330;   // member shown as gone after this
static const uint64_t KEY_REQUEST_RETRY   = 30;
static const uint64_t SYNC_RETRY          = 120;
static const uint64_t HELLO_INTERVAL      = 300;
static const uint64_t ANNOUNCE_INTERVAL   = 120;
static const uint64_t PUBLIC_ROOM_TTL     = 600;
static const uint64_t SEEN_TTL            = 3600;
static const uint64_t GRANT_DELAY_MAX     = 4;     // spread so only one member answers
static const uint64_t GRANT_TTL           = 120;
static const uint64_t TYPING_INTERVAL     = 3;
static const uint32_t FLOOD_COUNT         = 8;
static const uint64_t FLOOD_WINDOW        = 10;
static const size_t   MAX_PENDING_RAWS    = 300;
static const size_t   MAX_SEEN            = 50000;
static const size_t   SYNC_BYTES          = 1500 * 1024;
static const size_t   STORED_RAW_BYTES    = 6 * 1024 * 1024;
static const size_t   MAX_INBOX           = 4096;

uint64_t p3BlueChat::now() { return uint64_t(time(nullptr)); }

/*****************************************************************************
 * Plumbing
 *****************************************************************************/

p3BlueChat::p3BlueChat(RsPluginHandler *handler)
    : RsPQIService(RS_SERVICE_TYPE_BLUECHAT_PLUGIN, 0, handler), mMtx("p3BlueChat"),
      mServiceControl(handler ? handler->getServiceControl() : nullptr)
{
	addSerialType(new RsBlueChatSerialiser());
}

p3BlueChat::~p3BlueChat() {}

RsServiceInfo p3BlueChat::getServiceInfo()
{
	return RsServiceInfo(RS_SERVICE_TYPE_BLUECHAT_PLUGIN, "BlueChat", 2, 0, 2, 0);
}

RsSerialiser *p3BlueChat::setupSerialiser()
{
	RsSerialiser *s = new RsSerialiser();
	s->addSerialType(new RsBlueChatSerialiser());
	s->addSerialType(new RsGeneralConfigSerialiser());
	return s;
}

void p3BlueChat::shutdown()
{
	mShutDown = true;
	mClient = nullptr;
}

bool p3BlueChat::recvItem(RsItem *item)
{
	RsBlueChatDataItem *d = dynamic_cast<RsBlueChatDataItem*>(item);
	if (d && !mShutDown)
	{
		std::lock_guard<std::mutex> lock(mInboxMtx);
		if (mInbox.size() < MAX_INBOX) mInbox.emplace_back(d->PeerId(), std::move(d->payload));
	}
	delete item;
	return true;
}

/*****************************************************************************
 * Crypto helpers
 *****************************************************************************/

std::string p3BlueChat::randomBytes(size_t n) const
{
	std::string b(n, '\0');
	RsRandom::random_bytes(reinterpret_cast<uint8_t*>(&b[0]), uint32_t(n));
	return b;
}

std::string p3BlueChat::newId(size_t bytes) const { return toHex(randomBytes(bytes)); }

std::string p3BlueChat::sha256hex(const std::string &s) const
{
	return RsDirUtil::sha256sum(reinterpret_cast<const uint8_t*>(s.data()), uint32_t(s.size())).toStdString();
}

std::string p3BlueChat::roomIdFor(const std::string &ownerId, const std::string &nonce) const
{
	return sha256hex("BlueChat/room/v2/" + ownerId + "/" + nonce).substr(0, 32);
}

std::string p3BlueChat::hashKey(const std::string &roomId, const std::string &password) const
{
	return sha256hex("BlueChat/key/" + roomId + "/" + password);
}

std::string p3BlueChat::keyIdFor(const std::string &key) const
{
	return sha256hex("BlueChat/keyid/v1/" + key).substr(0, 16);
}

bool p3BlueChat::seal(const RoomKey &key, Envelope &e, const std::string &plain)
{
	if (key.key.size() != KEY_SIZE || plain.empty()) return false;
	e.keyId = key.keyId;
	e.nonce = randomBytes(NONCE_SIZE);
	std::string data = plain;
	std::string aad = e.aad();
	uint8_t k[KEY_SIZE], n[NONCE_SIZE], tag[TAG_SIZE];
	memcpy(k, key.key.data(), KEY_SIZE);
	memcpy(n, e.nonce.data(), NONCE_SIZE);
	librs::crypto::AEAD_chacha20_poly1305(k, n, reinterpret_cast<uint8_t*>(&data[0]), uint32_t(data.size()),
	                                      reinterpret_cast<uint8_t*>(&aad[0]), uint32_t(aad.size()), tag, true);
	e.body = data + std::string(reinterpret_cast<const char*>(tag), TAG_SIZE);
	return true;
}

bool p3BlueChat::open(const RoomKey &key, const Envelope &e, std::string &plain)
{
	if (key.key.size() != KEY_SIZE || e.body.size() <= TAG_SIZE || e.nonce.size() != NONCE_SIZE) return false;
	plain = e.body.substr(0, e.body.size() - TAG_SIZE);
	std::string aad = e.aad();
	uint8_t k[KEY_SIZE], n[NONCE_SIZE], tag[TAG_SIZE];
	memcpy(k, key.key.data(), KEY_SIZE);
	memcpy(n, e.nonce.data(), NONCE_SIZE);
	memcpy(tag, e.body.data() + e.body.size() - TAG_SIZE, TAG_SIZE);
	return librs::crypto::AEAD_chacha20_poly1305(k, n, reinterpret_cast<uint8_t*>(&plain[0]), uint32_t(plain.size()),
	                                             reinterpret_cast<uint8_t*>(&aad[0]), uint32_t(aad.size()), tag, false);
}

bool p3BlueChat::sign(const std::string &bytes, const RsGxsId &signer, std::string &signature, std::string &error)
{
	if (!mGixs) { error = "Identity service not available"; return false; }
	RsTlvKeySignature sig;
	uint32_t err = 0;
	if (!mGixs->signData(reinterpret_cast<const uint8_t*>(bytes.data()), uint32_t(bytes.size()), signer, sig, err))
	{
		error = "Could not sign with your identity (error " + std::to_string(err) + ")";
		return false;
	}
	const uint32_t size = sig.TlvSize();
	std::string buf(size, '\0');
	uint32_t offset = 0;
	if (!sig.SetTlv(&buf[0], size, &offset)) { error = "Could not serialise the signature"; return false; }
	signature = buf;
	return true;
}

p3BlueChat::Sig p3BlueChat::verify(const std::string &bytes, const std::string &signature, const std::string &signerId)
{
	if (!mGixs || signature.empty() || !isHexId(signerId, 32)) return Sig::Invalid;
	std::vector<uint8_t> buf(signature.begin(), signature.end());
	RsTlvKeySignature sig;
	uint32_t offset = 0;
	if (!sig.GetTlv(buf.data(), uint32_t(buf.size()), &offset)) return Sig::Invalid;
	if (sig.keyId.toStdString() != signerId) return Sig::Invalid;
	uint32_t err = 0;
	const RsIdentityUsage use(static_cast<RsServiceType>(RS_SERVICE_TYPE_BLUECHAT_PLUGIN),
	                          RsIdentityUsage::CHAT_LOBBY_MSG_VALIDATION);
	if (mGixs->validateData(reinterpret_cast<const uint8_t*>(bytes.data()), uint32_t(bytes.size()), sig, false, use, err))
		return Sig::Valid;
	if (err == RsGixs::RS_GIXS_ERROR_KEY_NOT_AVAILABLE)
	{
		// Not in the GXS cache yet: use the public key the member attached (checked against its id).
		auto known = mKnownKeys.find(sig.keyId);
		if (known != mKnownKeys.end())
			return GxsSecurity::validateSignature(bytes.data(), uint32_t(bytes.size()), known->second, sig) ? Sig::Valid : Sig::Invalid;
		locked_requestKey(sig.keyId);
		return Sig::NoKey;
	}
	return Sig::Invalid;
}

std::string p3BlueChat::ownPublicKey(const RsGxsId &id)
{
	RsTlvPublicRSAKey key;
	if (!mGixs || !mGixs->getKey(id, key))
	{
		auto known = mKnownKeys.find(id);
		if (known == mKnownKeys.end()) return std::string();
		key = known->second;
	}
	const uint32_t size = key.TlvSize();
	std::string buf(size, '\0');
	uint32_t offset = 0;
	if (!key.SetTlv(&buf[0], size, &offset)) return std::string();
	return buf;
}

void p3BlueChat::learnKey(const std::string &blob, const std::string &claimedId)
{
	if (blob.empty() || !isHexId(claimedId, 32)) return;
	const RsGxsId id(claimedId);
	if (mKnownKeys.count(id)) return;
	std::vector<uint8_t> buf(blob.begin(), blob.end());
	RsTlvPublicRSAKey key;
	uint32_t offset = 0;
	if (!key.GetTlv(buf.data(), uint32_t(buf.size()), &offset)) return;
	// The identity id is the fingerprint of its key: nobody can attach a key for someone else's id.
	if (key.keyId != id || !GxsSecurity::checkPublicKey(key) || !GxsSecurity::checkFingerprint(key)) return;
	if (mKnownKeys.size() > 4096) mKnownKeys.clear();
	mKnownKeys[id] = key;
}

bool p3BlueChat::sealFor(const RsGxsId &to, const std::string &plain, std::string &sealed)
{
	uint8_t *out = nullptr;
	uint32_t outSize = 0, err = 0;
	bool ok = mGixs && mGixs->encryptData(reinterpret_cast<const uint8_t*>(plain.data()), uint32_t(plain.size()),
	                                      out, outSize, to, err, false);
	if (!ok)
	{
		RsTlvPublicRSAKey key;
		{
			RS_STACK_MUTEX(mMtx);
			auto known = mKnownKeys.find(to);
			if (known == mKnownKeys.end()) return false;
			key = known->second;
		}
		ok = GxsSecurity::encrypt(out, outSize, reinterpret_cast<const uint8_t*>(plain.data()), uint32_t(plain.size()), key);
	}
	if (!ok) return false;
	sealed.assign(reinterpret_cast<const char*>(out), outSize);
	free(out);
	return true;
}

void p3BlueChat::locked_requestKey(const RsGxsId &id)
{
	if (!mGixs || id.isNull()) return;
	const uint64_t t = now();
	uint64_t &last = mKeyRequested[id];
	if (last && t < last + 60) return;
	last = t;
	std::list<RsPeerId> peers;
	if (rsPeers) rsPeers->getOnlineList(peers);
	mGixs->requestKey(id, peers, RsIdentityUsage(static_cast<RsServiceType>(RS_SERVICE_TYPE_BLUECHAT_PLUGIN),
	                                              RsIdentityUsage::CHAT_LOBBY_MSG_VALIDATION));
}

// Nickname of the identity itself: what a member claims in a message is not checked.
bool p3BlueChat::knownNick(const RsGxsId &id, std::string &nick) const
{
	RsIdentityDetails d;
	if (!rsIdentity || !rsIdentity->getIdDetails(id, d) || d.mNickname.empty()) return false;
	nick = sanitizeLine(d.mNickname, 64);
	return !nick.empty();
}

std::string p3BlueChat::nickOf(const RsGxsId &id, const std::string &fallback) const
{
	std::string nick;
	if (knownNick(id, nick)) return nick;
	// Identity not loaded yet: show that the claimed nickname is not confirmed.
	const std::string f = sanitizeLine(fallback, 32);
	if (!f.empty()) return f + " (" + id.toStdString().substr(0, 6) + "?)";
	return "anon-" + id.toStdString().substr(0, 6);
}

/*****************************************************************************
 * Tick
 *****************************************************************************/

int p3BlueChat::tick()
{
	if (mShutDown) return 0;
	processInbox();
	const uint64_t t = now();
	if (t != mLastMaintenance)
	{
		mLastMaintenance = t;
		maintenance();
	}
	flushPending();
	return 0;
}

void p3BlueChat::processInbox()
{
	std::deque<std::pair<RsPeerId, std::string> > in;
	{
		std::lock_guard<std::mutex> lock(mInboxMtx);
		in.swap(mInbox);
	}
	for (auto &i : in)
	{
		RS_STACK_MUTEX(mMtx);
		Reader r(i.second);
		WireType t;
		if (!readWireHeader(r, t)) continue;
		if (t == WireType::Fragment)
		{
			Fragment f;
			std::string whole;
			if (!decodeFragmentFrame(r, f) || !mFriends[i.first].reasm.add(f, now(), whole)) continue;
			Reader r2(whole);
			WireType inner;
			if (!readWireHeader(r2, inner) || inner == WireType::Fragment) continue;
			locked_handleFrame(i.first, whole);
		}
		else
			locked_handleFrame(i.first, i.second);
	}
}

void p3BlueChat::flushPending()
{
	std::vector<std::pair<RsPeerId, std::string> > out;
	std::vector<std::function<void(BlueChatNotifyClient*)> > notes;
	bool config, history;
	{
		RS_STACK_MUTEX(mMtx);
		out.swap(mOutbox);
		notes.swap(mNotifications);
		config = mConfigDirty;
		history = mHistoryDirty;
		mConfigDirty = mHistoryDirty = false;
	}
	for (const auto &o : out)
		for (const std::string &piece : fragmentWire(o.second, RsRandom::random_u64()))
		{
			RsBlueChatDataItem *item = new RsBlueChatDataItem();
			item->payload = piece;
			item->PeerId(o.first);
			sendItem(item);
		}
	if (config) IndicateConfigChanged(RsConfigMgr::CheckPriority::SAVE_OFTEN);
	else if (history) IndicateConfigChanged(RsConfigMgr::CheckPriority::SAVE_LESS);

	BlueChatNotifyClient *client = mClient;
	if (client && !mShutDown)
		for (auto &n : notes) n(client);
}

/*****************************************************************************
 * Friend frames
 *****************************************************************************/

std::set<RsPeerId> p3BlueChat::locked_friendsInRoom(const std::string &roomId) const
{
	std::set<RsPeerId> out;
	for (const auto &f : mFriends)
		if (f.second.rooms.count(roomId)) out.insert(f.first);
	return out;
}

void p3BlueChat::locked_sendHello(const RsPeerId &only)
{
	std::vector<std::string> ids;
	for (const auto &r : mRooms)
		if (!r.second.removed && !r.second.closed) ids.push_back(r.first);
	const std::string frame = encodeHello(ids);
	for (auto &f : mFriends)
	{
		if (!only.isNull() && f.first != only) continue;
		locked_send(f.first, frame);
		f.second.lastHello = now();
	}
}

void p3BlueChat::locked_handleFrame(const RsPeerId &from, const std::string &frame)
{
	Reader r(frame);
	WireType type;
	if (!readWireHeader(r, type)) return;
	switch (type)
	{
	case WireType::Hello:
	{
		std::vector<std::string> ids;
		if (!decodeHello(r, ids)) return;
		FriendState &f = mFriends[from];
		const std::set<std::string> before = f.rooms;
		f.rooms = std::set<std::string>(ids.begin(), ids.end());
		for (const std::string &id : ids)
		{
			if (before.count(id)) continue;
			auto room = mRooms.find(id);
			if (room == mRooms.end() || room->second.removed) continue;
			// A friend appeared in one of our rooms: catch up through it.
			locked_requestSync(room->second, from);
			if (!locked_currentKey(room->second) || !room->second.haveGenesis) room->second.lastKeyRequest = 0;
			locked_notify([id](BlueChatNotifyClient *c) { c->bcRoomListChanged(); c->bcRoomChanged(id); });
		}
		return;
	}
	case WireType::Object:
	{
		std::string raw;
		if (decodeObjectFrame(r, raw)) locked_processEnvelope(raw, from, false, false, false);
		return;
	}
	case WireType::SyncRequest:
	{
		SyncRequest req;
		if (!decode(r, req)) return;
		auto it = mRooms.find(req.roomId);
		if (it == mRooms.end() || !it->second.haveGenesis) return;
		const Room &room = it->second;
		SyncReply rep;
		rep.roomId = req.roomId;
		size_t bytes = 0;
		if (req.wantState)
		{
			rep.envelopes.push_back(room.genesisRaw);
			bytes += room.genesisRaw.size();
			for (const auto &c : room.commandRaws) { rep.envelopes.push_back(c.second); bytes += c.second.size(); }
		}
		std::vector<std::string> msgs;
		for (auto m = room.messageRaws.rbegin(); m != room.messageRaws.rend() && msgs.size() < MAX_BACKLOG; ++m)
		{
			if (m->first <= req.since) break;
			bytes += m->second.size();
			if (bytes > SYNC_BYTES) break;
			msgs.push_back(m->second);
		}
		rep.envelopes.insert(rep.envelopes.end(), msgs.rbegin(), msgs.rend());
		locked_send(from, encode(rep));
		return;
	}
	case WireType::SyncReply:
	{
		SyncReply rep;
		if (!decode(r, rep) || !mRooms.count(rep.roomId)) return;
		for (const std::string &raw : rep.envelopes) locked_processEnvelope(raw, from, true, false, false);
		return;
	}
	case WireType::PublicRooms:
	{
		std::vector<PublicRoom> list;
		if (!decodePublicRoomsFrame(r, list)) return;
		const uint64_t t = now();
		bool changed = false;
		for (PublicRoom &p : list)
		{
			if (!isHexId(p.roomId, 32) || !isHexId(p.hostId, 32) || mRooms.count(p.roomId)) continue;
			p.name = sanitizeLine(p.name, MAX_NAME_LEN);
			p.topic = sanitizeLine(stripFormatting(p.topic), 256);
			if (p.name.empty()) continue;
			p.hops = uint8_t(std::min<int>(p.hops + 1, 3));
			auto it = mPublicRooms.find(p.roomId);
			if (it == mPublicRooms.end() && mPublicRooms.size() >= 512) continue;
			KnownPublicRoom &k = mPublicRooms[p.roomId];
			k.room = p;
			k.expires = t + PUBLIC_ROOM_TTL;
			changed = true;
		}
		if (changed) locked_notify([](BlueChatNotifyClient *c) { c->bcPublicRoomsChanged(); });
		return;
	}
	case WireType::Fragment:
		return;
	}
}

void p3BlueChat::locked_relay(const Envelope &e, const RsPeerId &except, bool toAllFriends)
{
	Envelope copy = e;
	copy.hops = uint8_t(e.hops + 1);
	const std::string frame = encodeObjectFrame(encodeEnvelope(copy));
	for (const auto &f : mFriends)
	{
		if (f.first == except) continue;
		if (!toAllFriends && !f.second.rooms.count(e.roomId)) continue;
		locked_send(f.first, frame);
	}
}

void p3BlueChat::locked_processEnvelope(const std::string &raw, const RsPeerId &from, bool fromSync, bool reprocess, bool trusted)
{
	Envelope e;
	if (!decodeEnvelope(raw, e)) return;
	const uint64_t t = now();
	if (!reprocess)
	{
		if (mSeen.count(e.objId)) return;
		if (mSeen.size() < MAX_SEEN) mSeen[e.objId] = t;
	}
	if (e.ts > t + 3600) return;     // from the future: drop

	if (e.kind == ObjKind::Invite)
	{
		locked_handleInvite(e);
		if (!fromSync && !reprocess && e.hops < INVITE_MAX_HOPS) locked_relay(e, from, true);
		return;
	}

	auto it = mRooms.find(e.roomId);
	if (it == mRooms.end()) return;   // not in this room: we do not relay it
	const bool ok = locked_handleObject(it->second, e, raw, trusted);
	// Forged, damaged or sealed with another key: the real object with this id must still get through.
	if (!ok && !reprocess) mSeen.erase(e.objId);
	if (ok && !fromSync && !reprocess && e.hops < MESH_MAX_HOPS) locked_relay(e, from, false);
}

/*****************************************************************************
 * Room objects
 *****************************************************************************/

bool p3BlueChat::locked_handleObject(Room &room, const Envelope &e, const std::string &raw, bool trusted)
{
	const uint64_t t = now();

	if (!isEncrypted(e.kind))
	{
		if (e.kind == ObjKind::KeyRequest)
		{
			KeyRequest k;
			if (!decode(e.body, k) || k.roomId != room.roomId || !isHexId(k.requesterId, 32)) return false;
			learnKey(k.pubKey, k.requesterId);
			if (verify(k.signedBytes(), k.signature, k.requesterId) == Sig::Invalid) return false;
			locked_handleKeyRequest(room, k);
			return true;
		}
		if (e.kind == ObjKind::KeyGrant)
		{
			KeyGrant g;
			if (!decode(e.body, g) || g.roomId != room.roomId || !isHexId(g.toId, 32) || !isHexId(g.fromId, 32)) return false;
			learnKey(g.fromKey, g.fromId);
			if (!room.expectedOwner.empty()) learnKey(g.ownerKey, room.expectedOwner);
			if (verify(g.signedBytes(), g.signature, g.fromId) == Sig::Invalid) return false;
			locked_handleKeyGrant(room, g);
			return true;
		}
		return false;
	}

	// Encrypted objects
	auto key = room.keys.find(e.keyId);
	if (key == room.keys.end())
	{
		// Cannot read it (yet): keep it, ask for the key, still relay it.
		if (room.pendingRaws.size() < MAX_PENDING_RAWS) room.pendingRaws.push_back(raw);
		if (t > room.lastKeyRequest + KEY_REQUEST_RETRY) locked_sendKeyRequest(room);
		return true;
	}
	std::string plain;
	if (!open(key->second, e, plain)) return false;   // forged or corrupted

	switch (e.kind)
	{
	case ObjKind::Genesis:
	{
		Genesis g;
		if (!decode(plain, g) || g.state.roomId != room.roomId || g.firstKeyId != e.keyId) return false;
		if (roomIdFor(g.state.hostId, g.nonce) != room.roomId) return false;
		if (!room.expectedOwner.empty() && room.expectedOwner != g.state.hostId) return false;
		learnKey(g.ownerKey, g.state.hostId);
		if (!trusted)
		{
			const Sig s = verify(g.signedBytes(), g.signature, g.state.hostId);
			if (s == Sig::Invalid) return false;
			if (s == Sig::NoKey)
			{
				room.waitingOwnerKey = true;
				if (room.pendingRaws.size() < MAX_PENDING_RAWS) room.pendingRaws.push_back(raw);
				return true;
			}
		}
		if (room.haveGenesis) return true;
		room.waitingOwnerKey = false;
		room.haveGenesis = true;
		room.genesis = g;
		room.genesisRaw = raw;
		room.expectedOwner = g.state.hostId;
		locked_rebuild(room, std::string());
		locked_reprocessPending(room);
		mConfigDirty = true;
		return true;
	}
	case ObjKind::Control:
	{
		AdminCommand c;
		if (!decodeCommand(plain, c) || c.roomId != room.roomId || c.cmdId != e.objId) return false;
		if (c.ts > t + COMMAND_MAX_AHEAD) return false;   // would win over every later command
		c.digest = fromHex(sha256hex(c.signedBytes())).substr(0, DIGEST_SIZE);
		if (!trusted)
		{
			const Sig s = verify(c.signedBytes(), c.signature, c.actorId);
			if (s == Sig::Invalid) return false;
			if (s == Sig::NoKey)
			{
				if (room.pendingRaws.size() < MAX_PENDING_RAWS) room.pendingRaws.push_back(raw);
				return true;
			}
		}
		if (room.commands.count(c.cmdId) || room.commands.size() >= 5000) return true;
		room.commands[c.cmdId] = c;
		room.commandRaws[c.cmdId] = raw;
		if (room.haveGenesis) locked_rebuild(room, mLoading ? std::string() : c.cmdId);
		mConfigDirty = true;
		return true;
	}
	case ObjKind::Message:
	{
		ChatMessage m;
		if (!decodeMessage(plain, m) || m.roomId != room.roomId || m.msgId != e.objId || !isHexId(m.authorId, 32)) return false;
		BlueChatMessage bm;
		bm.msg = m;
		bm.msg.authorNick = nickOf(RsGxsId(m.authorId), m.authorNick);
		bm.msg.hostTs = e.ts;
		if (trusted) bm.verify = BlueChatVerify::Valid;
		else
		{
			const Sig s = verify(m.signedBytes(), m.signature, m.authorId);
			if (s == Sig::Invalid) return false;
			bm.verify = s == Sig::Valid ? BlueChatVerify::Valid : BlueChatVerify::HostVerified;
		}
		bm.local = rsIdentity && rsIdentity->isOwnId(RsGxsId(m.authorId));

		// Every member enforces the room rules itself.
		if (room.haveGenesis && !trusted && !bm.local)
		{
			const RoomState &s = room.state;
			if (!canPost(s, m.authorId, e.ts)) return true;   // relayed, not shown
			if (m.text.size() > MAX_MESSAGE_LEN) return true;
			const uint32_t need = requiredFeatures(m.text);
			if ((need & ~s.features) || ((need & FEAT_COLORS) && s.hasMode(MODE_NO_COLORS))) return true;
			if (m.kind == MsgKind::Picture && !s.hasFeature(FEAT_PICTURES)) return true;
			if (m.kind == MsgKind::Sticker && !s.hasFeature(FEAT_STICKERS)) return true;
			if (m.kind == MsgKind::File && !s.hasFeature(FEAT_FILES)) return true;
			if (m.kind == MsgKind::Notice && s.roleOf(m.authorId) < Role::Moderator) return true;
			if (s.roleOf(m.authorId) < Role::Moderator)
			{
				std::deque<uint64_t> &f = room.flood[m.authorId];
				while (!f.empty() && f.front() + FLOOD_WINDOW < t) f.pop_front();
				if (f.size() >= FLOOD_COUNT) return true;
				f.push_back(t);
			}
		}
		if (room.deleted.count(m.msgId)) { bm.deleted = true; bm.msg.text.clear(); bm.msg.blob.clear(); }

		// Cleared by the user: don't bring older messages back (sync, relays).
		if (room.clearedAt && bm.msg.hostTs <= room.clearedAt) return true;
		room.messageRaws.emplace_back(e.ts, raw);
		while (room.messageRaws.size() > MAX_HISTORY) room.messageRaws.pop_front();
		locked_addMessage(room, bm, !trusted || bm.local);
		return true;
	}
	case ObjKind::Presence:
	{
		Presence p;
		if (!decode(plain, p) || p.roomId != room.roomId || !isHexId(p.id, 32)) return false;
		learnKey(p.pubKey, p.id);
		if (!trusted && verify(p.signedBytes(), p.signature, p.id) == Sig::Invalid) return false;
		if (e.ts + PRESENCE_TIMEOUT < t) return true;
		if (room.haveGenesis && room.state.isBanned(p.id, t)) return true;
		const bool known = room.presence.count(p.id) != 0;
		if (p.flags & 1)
		{
			if (known)
			{
				const std::string nick = room.presence[p.id].nick;
				room.presence.erase(p.id);
				locked_systemLine(room, nick + " left the room", e.ts);
			}
		}
		else
		{
			PresenceInfo &pi = room.presence[p.id];
			pi.nick = nickOf(RsGxsId(p.id), p.nick);
			pi.lastSeen = std::max(pi.lastSeen, e.ts);
			if (!known)
			{
				pi.since = e.ts;
				// Say hello back within a few seconds (instead of up to 2 minutes).
				if (p.id != room.ownId.toStdString() && room.lastPresenceSent + 20 < t)
					room.lastPresenceSent = t - PRESENCE_INTERVAL + 1 + RsRandom::random_u32() % 4;
				if (p.id != room.ownId.toStdString() && t < e.ts + 60)
					locked_systemLine(room, pi.nick + " joined the room", e.ts);
			}
		}
		const std::string id = room.roomId;
		locked_notify([id](BlueChatNotifyClient *c) { c->bcMembersChanged(id); });
		return true;
	}
	case ObjKind::Typing:
	{
		std::string who;
		if (!decodeTyping(plain, who)) return false;
		auto p = room.presence.find(who);
		if (p == room.presence.end() || who == room.ownId.toStdString()) return true;
		const std::string id = room.roomId, nick = p->second.nick;
		locked_notify([id, who, nick](BlueChatNotifyClient *c) { c->bcTyping(id, who, nick); });
		return true;
	}
	default:
		return false;
	}
}

void p3BlueChat::locked_reprocessPending(Room &room)
{
	std::vector<std::string> pending;
	pending.swap(room.pendingRaws);
	// Genesis first, then commands, then the rest.
	std::stable_sort(pending.begin(), pending.end(), [](const std::string &a, const std::string &b) {
		Envelope ea, eb;
		decodeEnvelope(a, ea);
		decodeEnvelope(b, eb);
		return uint8_t(ea.kind) < uint8_t(eb.kind);
	});
	for (const std::string &raw : pending) locked_processEnvelope(raw, RsPeerId(), true, true, false);
}

void p3BlueChat::locked_rebuild(Room &room, const std::string &newCmdId)
{
	std::vector<AdminCommand> cmds;
	cmds.reserve(room.commands.size());
	for (const auto &c : room.commands) cmds.push_back(c.second);
	const ReplayResult r = replay(room.genesis, cmds);
	room.state = r.state;
	room.authorized = r.authorizedKeys;
	room.committed = r.committedKeys;
	for (auto k = room.keys.begin(); k != room.keys.end();)
		if (!locked_keyAllowed(room, k->second)) { k = room.keys.erase(k); room.lastKeyRequest = 0; } else ++k;
	room.closed = r.closed;
	room.closedBy = r.closedBy;
	const uint64_t t = now();
	const std::string own = room.ownId.toStdString();

	for (const DeleteRequest &d : r.deletes)
	{
		for (BlueChatMessage &m : room.history)
		{
			if (m.msg.msgId != d.msgId || m.msg.authorId.empty()) continue;
			const Role authorRole = room.state.roleOf(m.msg.authorId);
			if (d.actor == m.msg.authorId || (d.actorRole >= Role::Moderator && d.actorRole > authorRole))
			{
				room.deleted.insert(d.msgId);
				if (!m.deleted)
				{
					m.deleted = true;
					m.msg.text.clear();
					m.msg.blob.clear();
					const std::string id = room.roomId, msgId = d.msgId;
					locked_notify([id, msgId](BlueChatNotifyClient *c) { c->bcMessageUpdated(id, msgId); });
				}
			}
		}
	}

	// Were we removed?
	const bool wasRemoved = room.removed;
	if (room.closed) { room.removed = true; room.removedText = "The room was closed by " + nickOf(RsGxsId(room.closedBy)); }
	else if (room.state.isBanned(own, t))
	{
		const BanEntry &b = room.state.bans.at(own);
		room.removed = true;
		room.removedText = "You were banned by " + nickOf(RsGxsId(b.by)) + (b.reason.empty() ? std::string() : ": " + b.reason);
	}
	else
		for (const Kick &k : r.kicks)
			if (k.target == own && k.ts > room.joinedAt && k.ts + 3600 > t)
			{
				room.removed = true;
				room.removedText = "You were kicked by " + nickOf(RsGxsId(k.actor)) + (k.reason.empty() ? std::string() : ": " + k.reason);
			}
	for (const Kick &k : r.kicks)
		if (k.ts + 600 > t && k.target != own) room.presence.erase(k.target);
	for (const auto &b : room.state.bans)
		if (b.first != own) room.presence.erase(b.first);

	if (!newCmdId.empty() && r.applied.count(newCmdId))
	{
		const AdminCommand &c = room.commands[newCmdId];
		RoomEvent ev = eventFor(c, room.state);
		ev.actorNick = nickOf(RsGxsId(c.actorId));
		if (!c.target.empty())
			ev.targetNick = room.presence.count(c.target) ? room.presence[c.target].nick : nickOf(RsGxsId(c.target));
		const bool silent = c.op == AdminOp::DeleteMsg || c.op == AdminOp::RotateKey
		        || (isSeal(c) && c.num2 == SEAL_SILENT);
		if (!silent) locked_systemLine(room, describeEvent(ev), c.ts);
		locked_notify([ev](BlueChatNotifyClient *cl) { cl->bcEvent(ev); });
	}
	if (room.removed && !wasRemoved) locked_systemLine(room, room.removedText, t);

	const std::string id = room.roomId;
	locked_notify([id](BlueChatNotifyClient *c) { c->bcRoomListChanged(); c->bcRoomChanged(id); c->bcMembersChanged(id); });
}

/*****************************************************************************
 * Keys
 *****************************************************************************/

// A key whose id is a hash of the key can't be replaced with another one.
bool p3BlueChat::locked_keyAllowed(const Room &room, const RoomKey &k) const
{
	return !room.committed.count(k.keyId) || keyIdFor(k.key) == k.keyId;
}

// The key was renewed while we were away: without the new one we would keep
// writing with the old key, which a banned identity still has.
bool p3BlueChat::locked_newKeyMissing(const Room &room) const
{
	std::string newest;
	uint64_t ts = 0;
	for (const auto &a : room.authorized)
		if (newest.empty() || a.second > ts || (a.second == ts && a.first > newest)) { newest = a.first; ts = a.second; }
	return !newest.empty() && !room.keys.count(newest);
}

const RoomKey *p3BlueChat::locked_currentKey(const Room &room) const
{
	const RoomKey *best = nullptr;
	uint64_t bestTs = 0;
	for (const auto &k : room.keys)
	{
		auto a = room.authorized.find(k.first);
		if (room.haveGenesis && a == room.authorized.end()) continue;
		const uint64_t ts = a == room.authorized.end() ? k.second.ts : a->second;
		if (!best || ts > bestTs || (ts == bestTs && k.first > best->keyId)) { best = &k.second; bestTs = ts; }
	}
	return best;
}

void p3BlueChat::locked_sendKeyRequest(Room &room)
{
	room.lastKeyRequest = now();
	if (room.removed) return;
	KeyRequest k;
	k.roomId = room.roomId;
	k.requesterId = room.ownId.toStdString();
	k.nick = nickOf(room.ownId);
	k.ts = now();
	if (!room.password.empty())
		k.proof = sha256hex(passwordProofInput(hashKey(room.roomId, room.password), k.requesterId));
	// Until the room is loaded nothing proves that our keys are the real ones: ask for all.
	if (room.haveGenesis)
		for (const auto &key : room.keys) k.knownKeys.push_back(key.first);
	k.pubKey = ownPublicKey(room.ownId);
	std::string err;
	if (!sign(k.signedBytes(), room.ownId, k.signature, err)) return;
	locked_publishClear(room, ObjKind::KeyRequest, encode(k));
}

bool p3BlueChat::locked_mayGrant(const Room &room, const KeyRequest &k, std::string &why)
{
	const RoomState &s = room.state;
	const uint64_t t = now();
	if (!room.haveGenesis || room.closed || room.removed || !locked_currentKey(room)) { why = "not ready"; return false; }
	const Role role = s.roleOf(k.requesterId);
	if (s.isBanned(k.requesterId, t)) { why = "banned"; return false; }
	if (s.hasMode(MODE_INVITE_ONLY) && role < Role::Voice && !s.invited.count(k.requesterId)) { why = "invite only"; return false; }
	if (s.hasMode(MODE_KEY) && role < Role::Moderator
	        && k.proof != sha256hex(passwordProofInput(s.keyHash, k.requesterId))) { why = "bad password"; return false; }
	if (s.userLimit && role < Role::Moderator && !room.presence.count(k.requesterId) && room.presence.size() >= s.userLimit)
	{ why = "full"; return false; }
	if (s.hasMode(MODE_PGP_SIGNED))
	{
		RsIdentityDetails d;
		if (!rsIdentity || !rsIdentity->getIdDetails(RsGxsId(k.requesterId), d) || !(d.mFlags & RS_IDENTITY_FLAGS_PGP_LINKED))
		{ why = "not PGP signed"; return false; }
	}
	if (s.hasMode(MODE_NO_BAD_REP) && rsReputations)
	{
		const RsReputationLevel lvl = rsReputations->overallReputationLevel(RsGxsId(k.requesterId));
		if (lvl == RsReputationLevel::LOCALLY_NEGATIVE || lvl == RsReputationLevel::REMOTELY_NEGATIVE) { why = "bad reputation"; return false; }
	}
	return true;
}

void p3BlueChat::locked_handleKeyRequest(Room &room, const KeyRequest &k)
{
	if (k.requesterId == room.ownId.toStdString() || (rsIdentity && rsIdentity->isOwnId(RsGxsId(k.requesterId)))) return;
	std::string why;
	if (!locked_mayGrant(room, k, why)) return;
	// Does the requester miss one of the authorized keys we hold?
	bool missing = false;
	for (const auto &a : room.authorized)
		if (room.keys.count(a.first) && std::find(k.knownKeys.begin(), k.knownKeys.end(), a.first) == k.knownKeys.end())
			missing = true;
	if (!missing) return;
	const uint64_t t = now();
	for (const PendingGrant &p : mPendingGrants)
		if (p.roomId == room.roomId && p.to == RsGxsId(k.requesterId)) return;
	auto seen = mGrantSeen.find(room.roomId + "|" + k.requesterId);
	if (seen != mGrantSeen.end() && seen->second + 20 > t) return;
	PendingGrant g;
	g.roomId = room.roomId;
	g.to = RsGxsId(k.requesterId);
	// Members wait a random time: the first one answers, the others see its
	// grant and drop theirs. Moderators answer first.
	g.due = t + (room.state.roleOf(room.ownId.toStdString()) >= Role::Moderator ? 0 : 1 + RsRandom::random_u32() % GRANT_DELAY_MAX);
	g.expires = t + GRANT_TTL;
	mPendingGrants.push_back(g);
}

void p3BlueChat::locked_handleKeyGrant(Room &room, const KeyGrant &g)
{
	if (room.state.isBanned(g.fromId, now())) return;
	// Another member answered already. Only trust members for that: a stranger
	// could keep newcomers out with useless grants.
	if (room.presence.count(g.fromId))
	{
		mGrantSeen[room.roomId + "|" + g.toId] = now();
		for (auto it = mPendingGrants.begin(); it != mPendingGrants.end();)
			if (it->roomId == room.roomId && it->to.toStdString() == g.toId) it = mPendingGrants.erase(it); else ++it;
	}

	if (g.toId != room.ownId.toStdString() || !mGixs) return;
	uint8_t *clear = nullptr;
	uint32_t clearSize = 0, err = 0;
	if (!mGixs->decryptData(reinterpret_cast<const uint8_t*>(g.sealed.data()), uint32_t(g.sealed.size()),
	                        clear, clearSize, room.ownId, err, true))
		return;
	const std::string plain(reinterpret_cast<const char*>(clear), clearSize);
	free(clear);
	GrantSecret secret;
	if (!decode(plain, secret) || secret.roomId != room.roomId) return;
	bool added = false;
	for (const RoomKey &k : secret.keys)
	{
		if (!locked_keyAllowed(room, k)) continue;
		auto have = room.keys.find(k.keyId);
		if (have == room.keys.end())
		{
			if (room.keys.size() >= 512) continue;
		}
		else
		{
			if (have->second.key == k.key) continue;
			// Two keys with the same id: the one that matches its id wins. With
			// neither (rooms of older versions), replace it only while the room
			// can't be loaded with the key we have.
			if (keyIdFor(have->second.key) == k.keyId) continue;
			if (keyIdFor(k.key) != k.keyId && room.haveGenesis) continue;
		}
		room.keys[k.keyId] = k;
		added = true;
	}
	if (!added) return;
	mConfigDirty = true;
	locked_reprocessPending(room);
	if (!room.haveGenesis || room.history.empty()) locked_requestSync(room);
	locked_sendPresence(room, false);
	const std::string id = room.roomId;
	locked_notify([id](BlueChatNotifyClient *c) { c->bcRoomListChanged(); c->bcRoomChanged(id); });
}

// Seal over the commands of an identity that is about to lose its power.
std::string p3BlueChat::locked_sealFor(const Room &room, const std::string &actorId) const
{
	std::vector<std::string> digests;
	for (const auto &c : room.commands)
		if (c.second.actorId == actorId) digests.push_back(c.second.digest);
	return makeSeal(digests);
}

void p3BlueChat::locked_rotateKey(Room &room)
{
	RoomKey k;
	k.key = randomBytes(KEY_SIZE);
	k.keyId = keyIdFor(k.key);
	k.ts = now();
	AdminCommand c;
	c.op = AdminOp::RotateKey;
	c.arg = k.keyId;
	c.num = KEY_ID_COMMITTED;
	std::string err;
	// The authorization is published with the old key so that every member
	// learns that a new key exists; only the members it is granted to get it.
	if (!locked_issueCommand(room, c, err)) return;
	room.keys[k.keyId] = k;
	const uint64_t t = now();
	for (const auto &p : room.presence)
	{
		if (p.first == room.ownId.toStdString() || room.state.isBanned(p.first, t)) continue;
		PendingGrant g;
		g.roomId = room.roomId;
		g.to = RsGxsId(p.first);
		g.due = t;
		g.expires = t + GRANT_TTL;
		mPendingGrants.push_back(g);
	}
	mConfigDirty = true;
}

/*****************************************************************************
 * Publishing
 *****************************************************************************/

bool p3BlueChat::locked_publish(Room &room, ObjKind kind, const std::string &plain, std::string &error, const std::string &objId)
{
	const RoomKey *key = locked_currentKey(room);
	if (!key) { error = "You do not have the room key yet."; return false; }
	Envelope e;
	e.roomId = room.roomId;
	e.objId = objId.empty() ? newId(8) : objId;
	e.kind = kind;
	e.ts = now();
	if (!seal(*key, e, plain)) { error = "Encryption failed."; return false; }
	locked_processEnvelope(encodeEnvelope(e), RsPeerId(), false, false, true);
	return true;
}

bool p3BlueChat::locked_publishClear(Room &room, ObjKind kind, const std::string &payload)
{
	Envelope e;
	e.roomId = room.roomId;
	e.objId = newId(8);
	e.kind = kind;
	e.ts = now();
	e.body = payload;
	if (mSeen.size() < MAX_SEEN) mSeen[e.objId] = e.ts;
	if (kind == ObjKind::KeyGrant)
	{
		KeyGrant g;
		if (decode(payload, g)) mGrantSeen[room.roomId + "|" + g.toId] = e.ts;
	}
	locked_relay(e, RsPeerId(), kind == ObjKind::Invite);
	return true;
}

bool p3BlueChat::locked_issueCommand(Room &room, AdminCommand c, std::string &error)
{
	if (!room.haveGenesis) { error = "The room state is not loaded yet."; return false; }
	c.roomId = room.roomId;
	c.cmdId = newId(8);
	c.actorId = room.ownId.toStdString();
	c.ts = now();
	// Check locally first, with the same rules every member applies.
	if (c.op == AdminOp::DeleteMsg)
	{
		bool allowed = false;
		const Role me = room.state.roleOf(c.actorId);
		for (const BlueChatMessage &m : room.history)
			if (m.msg.msgId == c.arg && !m.msg.authorId.empty())
				allowed = m.msg.authorId == c.actorId || (me >= Role::Moderator && me > room.state.roleOf(m.msg.authorId));
		if (!allowed) { error = "Permission denied."; return false; }
	}
	else
	{
		ReplayResult probe;
		probe.state = room.state;
		probe.closed = room.closed;
		if (!applyCommand(probe, c, &error)) return false;
	}
	if (!sign(c.signedBytes(), room.ownId, c.signature, error)) return false;
	return locked_publish(room, ObjKind::Control, encodeCommand(c), error, c.cmdId);
}

void p3BlueChat::locked_sendPresence(Room &room, bool leaving)
{
	if (!locked_currentKey(room) || !room.haveGenesis || (room.removed && !leaving)) return;
	room.lastPresenceSent = now();
	Presence p;
	p.roomId = room.roomId;
	p.id = room.ownId.toStdString();
	p.nick = nickOf(room.ownId);
	p.ts = now();
	p.flags = leaving ? 1 : 0;
	p.pubKey = ownPublicKey(room.ownId);
	std::string err;
	if (!sign(p.signedBytes(), room.ownId, p.signature, err)) return;
	locked_publish(room, ObjKind::Presence, encode(p), err);
}

void p3BlueChat::locked_requestSync(Room &room, const RsPeerId &only)
{
	room.lastSyncRequest = now();
	SyncRequest req;
	req.roomId = room.roomId;
	for (const BlueChatMessage &m : room.history)
		if (!m.msg.authorId.empty()) req.since = std::max(req.since, m.msg.hostTs);
	req.since = std::max(req.since, room.clearedAt);   // don't ask again for cleared messages
	req.wantState = true;
	const std::string frame = encode(req);
	for (const RsPeerId &p : locked_friendsInRoom(room.roomId))
		if (only.isNull() || p == only) locked_send(p, frame);
}

/*****************************************************************************
 * Messages and status
 *****************************************************************************/

void p3BlueChat::locked_addMessage(Room &room, BlueChatMessage m, bool notify)
{
	for (BlueChatMessage &h : room.history)
		if (h.msg.msgId == m.msg.msgId)
		{
			if (h.verify == BlueChatVerify::HostVerified && m.verify == BlueChatVerify::Valid)
			{
				h.verify = BlueChatVerify::Valid;
				const std::string id = room.roomId, msgId = m.msg.msgId;
				locked_notify([id, msgId](BlueChatNotifyClient *c) { c->bcMessageUpdated(id, msgId); });
			}
			return;
		}
	const bool system = m.msg.authorId.empty();
	if (!system && room.clearedAt && m.msg.hostTs <= room.clearedAt) return;
	if (!system && !m.local)
	{
		RenderOptions o;
		o.ownNick = nickOf(room.ownId);
		o.features = room.state.features;
		renderToHtml(m.msg.text, o, &m.mentionsMe);
		if (notify)
		{
			++room.unread;
			if (m.mentionsMe) ++room.mentions;
		}
	}
	// Keep the history ordered by time (synced messages arrive late).
	auto pos = room.history.end();
	while (pos != room.history.begin() && (pos - 1)->msg.hostTs > m.msg.hostTs) --pos;
	const bool atEnd = pos == room.history.end();
	room.history.insert(pos, m);
	while (room.history.size() > MAX_HISTORY) room.history.pop_front();
	room.lastActivity = std::max(room.lastActivity, m.msg.hostTs);
	if (!system) mHistoryDirty = true;
	if (!notify) return;
	const std::string id = room.roomId, msgId = m.msg.msgId;
	const bool mention = m.mentionsMe;
	if (atEnd) locked_notify([id, msgId, mention](BlueChatNotifyClient *c) { c->bcMessage(id, msgId, mention); });
	else locked_notify([id, msgId](BlueChatNotifyClient *c) { c->bcMessageUpdated(id, msgId); });
}

void p3BlueChat::locked_systemLine(Room &room, const std::string &text, uint64_t ts)
{
	BlueChatMessage m;
	m.msg.roomId = room.roomId;
	m.msg.msgId = "sys" + std::to_string(++mEventCounter);
	m.msg.kind = MsgKind::Notice;
	m.msg.text = text;
	m.msg.ts = m.msg.hostTs = ts;
	m.verify = BlueChatVerify::Valid;
	locked_addMessage(room, m, true);
}

void p3BlueChat::locked_updateStatus(Room &)
{
	// The status is computed on demand in locked_fillInfo().
}

std::vector<MemberInfo> p3BlueChat::locked_members(const Room &room) const
{
	std::vector<MemberInfo> list;
	const uint64_t t = now();
	const std::string own = room.ownId.toStdString();
	bool self = false;
	for (const auto &p : room.presence)
	{
		if (p.second.lastSeen + PRESENCE_TIMEOUT < t && p.first != own) continue;
		MemberInfo i;
		i.id = p.first;
		i.nick = p.second.nick;
		i.role = room.state.roleOf(p.first);
		i.muted = room.state.isMuted(p.first, t) || (room.state.hasMode(MODE_MODERATED) && i.role < Role::Voice);
		i.joined = p.second.since;
		list.push_back(i);
		if (p.first == own) self = true;
	}
	if (!self && !room.removed && room.haveGenesis && locked_currentKey(room))
	{
		MemberInfo i;
		i.id = own;
		i.nick = nickOf(room.ownId);
		i.role = room.state.roleOf(own);
		i.joined = room.joinedAt;
		list.push_back(i);
	}
	return list;
}

void p3BlueChat::locked_fillInfo(const Room &room, BlueChatRoomInfo &i) const
{
	i.roomId = room.roomId;
	i.ownId = room.ownId;
	i.state = room.state;
	if (!room.haveGenesis) { i.state.roomId = room.roomId; i.state.hostId = room.expectedOwner; }
	i.hosted = room.haveGenesis && room.state.hostId == room.ownId.toStdString();   // we are the owner
	i.mine = i.hosted || locked_ownedByUs(room);
	i.myRole = room.state.roleOf(room.ownId.toStdString());
	i.members = locked_members(room);
	i.unread = room.unread;
	i.mentions = room.mentions;
	i.autoJoin = room.autoJoin;
	i.lastActivity = room.lastActivity;

	const bool haveKey = locked_currentKey(room) != nullptr;
	const size_t friends = locked_friendsInRoom(room.roomId).size();
	if (room.removed) { i.status = BlueChatRoomStatus::Removed; i.statusText = room.removedText; }
	else if (haveKey && room.haveGenesis)
	{
		i.status = BlueChatRoomStatus::Joined;
		if (friends == 0)
			i.statusText = "None of your online friends is in this room: your messages are delivered when one connects.";
	}
	else if (friends == 0)
	{
		i.status = BlueChatRoomStatus::Offline;
		i.statusText = "Waiting for a friend who is in this room to come online...";
	}
	else
	{
		i.status = BlueChatRoomStatus::Connecting;
		i.statusText = !haveKey ? "Asking the members for the room key..."
		             : room.waitingOwnerKey ? "Waiting for the owner's identity key to check the room..."
		             : "Loading the room...";
	}
}

/*****************************************************************************
 * Invites
 *****************************************************************************/

void p3BlueChat::locked_handleInvite(const Envelope &e)
{
	SealedInvite s;
	if (!decode(e.body, s) || !isHexId(s.toId, 32) || !mGixs) return;
	const RsGxsId to(s.toId);
	if (!rsIdentity || !rsIdentity->isOwnId(to)) return;
	uint8_t *clear = nullptr;
	uint32_t size = 0, err = 0;
	if (!mGixs->decryptData(reinterpret_cast<const uint8_t*>(s.sealed.data()), uint32_t(s.sealed.size()), clear, size, to, err, true))
		return;
	const std::string plain(reinterpret_cast<const char*>(clear), size);
	free(clear);
	InviteInfo inv;
	if (!decodeInvite(plain, inv) || inv.roomId != e.roomId || !isHexId(inv.hostId, 32)) return;
	auto room = mRooms.find(inv.roomId);
	if (room != mRooms.end() && !room->second.removed) return;
	inv.name = sanitizeLine(inv.name, MAX_NAME_LEN);
	inv.topic = utf8Truncate(inv.topic, MAX_TOPIC_LEN);
	inv.inviterNick = sanitizeLine(inv.inviterNick, 64);
	if (mInvites.size() > 100 && !mInvites.count(inv.roomId)) return;
	BlueChatInvite &bi = mInvites[inv.roomId];
	bi.info = inv;
	bi.toId = to;
	bi.received = now();
	const std::string id = inv.roomId;
	locked_notify([id](BlueChatNotifyClient *c) { c->bcInvite(id); });
}

/*****************************************************************************
 * Maintenance
 *****************************************************************************/

void p3BlueChat::maintenance()
{
	std::set<RsPeerId> connected;
	const uint64_t t = now();
	const bool checkFriends = t >= mLastFriendCheck + 2;
	if (checkFriends)
	{
		mLastFriendCheck = t;
		if (mServiceControl) mServiceControl->getPeersConnected(getServiceInfo().mServiceType, connected);
	}

	std::vector<PendingGrant> dueGrants;
	{
		RS_STACK_MUTEX(mMtx);
		if (checkFriends)
		{
			bool changed = false;
			for (auto it = mFriends.begin(); it != mFriends.end();)
				if (!connected.count(it->first)) { it = mFriends.erase(it); changed = true; } else ++it;
			for (const RsPeerId &p : connected)
				if (!mFriends.count(p)) { mFriends[p]; locked_sendHello(p); changed = true; }
			for (auto &f : mFriends)
			{
				if (t > f.second.lastHello + HELLO_INTERVAL) locked_sendHello(f.first);
				f.second.reasm.expire(t);
			}
			if (changed) locked_notify([](BlueChatNotifyClient *c) { c->bcRoomListChanged(); });
		}

		for (auto &it : mRooms)
		{
			Room &room = it.second;
			if (room.removed || room.closed) continue;
			if (t % 5 == 0)
			{
				// Objects waiting for an author key or the genesis: try again.
				if (!room.pendingRaws.empty() && !room.keys.empty()) locked_reprocessPending(room);
				// Messages shown before their author key was loaded: verify them now.
				for (BlueChatMessage &m : room.history)
				{
					if (m.verify != BlueChatVerify::HostVerified || m.msg.hostTs + 1800 < t) continue;
					const Sig sig = verify(m.msg.signedBytes(), m.msg.signature, m.msg.authorId);
					if (sig == Sig::NoKey) continue;
					m.verify = sig == Sig::Valid ? BlueChatVerify::Valid : BlueChatVerify::Invalid;
					const std::string id = room.roomId, msgId = m.msg.msgId;
					locked_notify([id, msgId](BlueChatNotifyClient *c) { c->bcMessageUpdated(id, msgId); });
				}
			}
			if (!room.autoJoin) continue;
			const bool haveKey = locked_currentKey(room) != nullptr;
			if (locked_friendsInRoom(room.roomId).empty()) continue;
			if ((!haveKey || !room.haveGenesis || !room.pendingRaws.empty() || locked_newKeyMissing(room))
			        && t > room.lastKeyRequest + KEY_REQUEST_RETRY)
				locked_sendKeyRequest(room);
			if (!room.haveGenesis && haveKey && t > room.lastSyncRequest + SYNC_RETRY / 4)
				locked_requestSync(room);
			if (haveKey && room.haveGenesis && t > room.lastPresenceSent + PRESENCE_INTERVAL)
				locked_sendPresence(room, false);
			bool gone = false;
			for (auto p = room.presence.begin(); p != room.presence.end();)
				if (p->first != room.ownId.toStdString() && p->second.lastSeen + PRESENCE_TIMEOUT < t)
				{ p = room.presence.erase(p); gone = true; }
				else ++p;
			if (gone)
			{
				const std::string id = room.roomId;
				locked_notify([id](BlueChatNotifyClient *c) { c->bcMembersChanged(id); });
			}
		}

		for (auto it = mPendingGrants.begin(); it != mPendingGrants.end();)
		{
			if (t > it->expires) { it = mPendingGrants.erase(it); continue; }
			if (t >= it->due) { dueGrants.push_back(*it); it = mPendingGrants.erase(it); continue; }
			++it;
		}

		if (t % 60 == 0)
		{
			for (auto it = mSeen.begin(); it != mSeen.end();)
				if (it->second + SEEN_TTL < t) it = mSeen.erase(it); else ++it;
			for (auto it = mGrantSeen.begin(); it != mGrantSeen.end();)
				if (it->second + 600 < t) it = mGrantSeen.erase(it); else ++it;
			for (auto it = mKeyRequested.begin(); it != mKeyRequested.end();)
				if (it->second + 600 < t) it = mKeyRequested.erase(it); else ++it;
			bool pubChanged = false;
			for (auto it = mPublicRooms.begin(); it != mPublicRooms.end();)
				if (it->second.expires < t) { it = mPublicRooms.erase(it); pubChanged = true; } else ++it;
			if (pubChanged) locked_notify([](BlueChatNotifyClient *c) { c->bcPublicRoomsChanged(); });
			for (auto it = mInvites.begin(); it != mInvites.end();)
				if (it->second.received + 7 * 86400 < t) it = mInvites.erase(it); else ++it;
		}

		if (t >= mLastAnnounce + ANNOUNCE_INTERVAL && !mFriends.empty())
		{
			mLastAnnounce = t;
			std::vector<PublicRoom> list;
			for (const auto &r : mRooms)
			{
				const Room &room = r.second;
				if (!room.haveGenesis || room.removed || room.closed || !room.state.hasMode(MODE_LISTED)) continue;
				PublicRoom p;
				p.roomId = room.roomId;
				p.hostId = room.state.hostId;
				p.name = room.state.name;
				p.topic = stripFormatting(utf8Truncate(room.state.topic, 256));
				p.modes = room.state.modes;
				p.features = room.state.features;
				p.members = uint32_t(locked_members(room).size());
				p.ts = t;
				list.push_back(p);
			}
			if (!list.empty())
			{
				const std::string frame = encodePublicRoomsFrame(list);
				for (const auto &f : mFriends) locked_send(f.first, frame);
			}
		}
	}

	// Key grants: sealing for an identity may need to load its key, done unlocked.
	for (const PendingGrant &g : dueGrants)
	{
		GrantSecret secret;
		RsGxsId from;
		{
			RS_STACK_MUTEX(mMtx);
			auto it = mRooms.find(g.roomId);
			if (it == mRooms.end()) continue;
			auto seen = mGrantSeen.find(g.roomId + "|" + g.to.toStdString());
			if (seen != mGrantSeen.end() && seen->second + 20 > t) continue;
			secret.roomId = g.roomId;
			for (const auto &k : it->second.keys)
				if (it->second.authorized.count(k.first)) secret.keys.push_back(k.second);
			from = it->second.ownId;
		}
		if (secret.keys.empty() || !mGixs) continue;
		std::string sealedData;
		if (!sealFor(g.to, encode(secret), sealedData))
		{
			RS_STACK_MUTEX(mMtx);
			locked_requestKey(g.to);
			PendingGrant retry = g;
			retry.due = t + 10;
			if (t < g.expires) mPendingGrants.push_back(retry);
			continue;
		}
		KeyGrant kg;
		kg.roomId = g.roomId;
		kg.toId = g.to.toStdString();
		kg.fromId = from.toStdString();
		kg.sealed = sealedData;
		kg.ts = t;
		{
			RS_STACK_MUTEX(mMtx);
			kg.fromKey = ownPublicKey(from);
			auto room = mRooms.find(g.roomId);
			if (room != mRooms.end() && !room->second.expectedOwner.empty())
				kg.ownerKey = ownPublicKey(RsGxsId(room->second.expectedOwner));
		}
		std::string error;
		if (!sign(kg.signedBytes(), from, kg.signature, error)) continue;
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(g.roomId);
		if (it != mRooms.end()) locked_publishClear(it->second, ObjKind::KeyGrant, encode(kg));
	}
	sendPendingInvites();
}

/*****************************************************************************
 * RsBlueChat API
 *****************************************************************************/

bool p3BlueChat::createRoom(const BlueChatCreateParams &p, std::string &roomId, std::string &error)
{
	const std::string name = sanitizeLine(p.name, MAX_NAME_LEN);
	if (name.empty()) { error = "Please give the room a name."; return false; }
	if (p.ownerId.isNull() || !rsIdentity || !rsIdentity->isOwnId(p.ownerId)) { error = "Please choose one of your identities as owner."; return false; }

	const std::string owner = p.ownerId.toStdString();
	Genesis g;
	g.nonce = newId(16);
	g.ts = now();
	RoomState &s = g.state;
	s.roomId = roomIdFor(owner, g.nonce);
	s.hostId = owner;
	s.name = name;
	s.topic = utf8Truncate(p.topic, MAX_TOPIC_LEN);
	s.topicBy = owner;
	s.created = s.topicTs = g.ts;
	s.welcome = utf8Truncate(p.welcome, 1000);
	s.features = p.features & 0x1FF;
	s.modes = p.modes & ~MODE_KEY;
	if (!p.password.empty()) { s.keyHash = hashKey(s.roomId, p.password); s.modes |= MODE_KEY; }
	s.userLimit = std::min<uint32_t>(p.userLimit, 10000);
	s.slowMode = std::min<uint32_t>(p.slowMode, 3600);
	for (const RsGxsId &m : p.moderators)
		if (!m.isNull() && m != p.ownerId) { s.roles[m.toStdString()] = Role::Moderator; s.invited.insert(m.toStdString()); }
	for (const RsGxsId &i : p.invites)
		if (!i.isNull() && i != p.ownerId) s.invited.insert(i.toStdString());

	RoomKey key;
	key.key = randomBytes(KEY_SIZE);
	key.keyId = keyIdFor(key.key);
	key.ts = g.ts;
	g.firstKeyId = key.keyId;
	if (!sign(g.signedBytes(), p.ownerId, g.signature, error)) return false;
	g.ownerKey = ownPublicKey(p.ownerId);

	std::set<RsGxsId> invites = p.invites;
	invites.insert(p.moderators.begin(), p.moderators.end());
	invites.erase(p.ownerId);
	{
		RS_STACK_MUTEX(mMtx);
		roomId = s.roomId;
		Room &r = mRooms[roomId];
		r.roomId = roomId;
		r.ownId = p.ownerId;
		r.expectedOwner = owner;
		r.joinedAt = g.ts;
		r.keys[key.keyId] = key;
		Envelope e;
		e.roomId = roomId;
		e.objId = newId(8);
		e.kind = ObjKind::Genesis;
		e.ts = g.ts;
		seal(key, e, encode(g));
		locked_processEnvelope(encodeEnvelope(e), RsPeerId(), false, false, true);
		locked_systemLine(r, "Room created. It lives on the computers of its members and keeps working while you are offline.", g.ts);
		locked_sendPresence(r, false);
		locked_sendHello();
		mConfigDirty = true;
		locked_notify([](BlueChatNotifyClient *c) { c->bcRoomListChanged(); });
	}
	flushPending();
	for (const RsGxsId &i : invites)
	{
		std::string err;
		inviteToRoom(roomId, i, err);
	}
	return true;
}

bool p3BlueChat::joinRoom(const std::string &roomId, const RsGxsId &ownerId, const RsGxsId &ownId,
                          const std::string &password, std::string &error, const std::string &nameHint)
{
	if (!isHexId(roomId, 32)) { error = "Invalid room link."; return false; }
	if (ownId.isNull() || !rsIdentity || !rsIdentity->isOwnId(ownId)) { error = "Please choose one of your identities."; return false; }
	{
		RS_STACK_MUTEX(mMtx);
		Room &room = mRooms[roomId];
		const bool fresh = room.roomId.empty();
		room.roomId = roomId;
		if (!fresh && !room.ownId.isNull() && room.ownId != ownId)
		{
			// One identity per room: the old one leaves, otherwise everybody
			// keeps seeing it until its presence times out.
			locked_sendPresence(room, true);
			room.presence.erase(room.ownId.toStdString());
		}
		if (fresh || room.ownId != ownId) room.joinedAt = now();
		room.ownId = ownId;
		if (!ownerId.isNull() && room.expectedOwner.empty()) room.expectedOwner = ownerId.toStdString();
		room.password = password;
		room.autoJoin = true;
		if (room.removed && !room.closed && !room.state.isBanned(ownId.toStdString(), now()))
		{
			room.removed = false;
			room.removedText.clear();
			room.joinedAt = now();
		}
		if (fresh)
		{
			room.state.roomId = roomId;
			room.state.hostId = room.expectedOwner;
			auto inv = mInvites.find(roomId);
			auto pub = mPublicRooms.find(roomId);
			if (inv != mInvites.end()) { room.state.name = inv->second.info.name; room.state.topic = inv->second.info.topic; }
			else if (pub != mPublicRooms.end()) { room.state.name = pub->second.room.name; room.state.topic = pub->second.room.topic; }
			if (room.state.name.empty()) room.state.name = sanitizeLine(nameHint, MAX_NAME_LEN);
			if (room.state.name.empty()) room.state.name = "Room " + roomId.substr(0, 6);
		}
		mInvites.erase(roomId);
		locked_sendHello();
		locked_sendKeyRequest(room);
		if (locked_currentKey(room)) { locked_requestSync(room); locked_sendPresence(room, false); }
		mConfigDirty = true;
		locked_notify([roomId](BlueChatNotifyClient *c) { c->bcRoomListChanged(); c->bcRoomChanged(roomId); });
	}
	flushPending();
	return true;
}

bool p3BlueChat::locked_ownedByUs(const Room &room) const
{
	return room.haveGenesis && rsIdentity && rsIdentity->isOwnId(RsGxsId(room.state.hostId));
}

bool p3BlueChat::leaveRoom(const std::string &roomId)
{
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end()) return false;
		Room &room = it->second;
		locked_sendPresence(room, true);
		const RsGxsId owner(room.state.hostId);
		if (!room.closed && room.ownId != owner && locked_ownedByUs(room))
		{
			// Our own room, joined with another identity of ours: only that one
			// leaves. Erasing the room would lose its keys and the owner's access.
			room.presence.erase(room.ownId.toStdString());
			room.ownId = owner;
			room.joinedAt = now();
			room.removed = false;
			room.removedText.clear();
			locked_sendHello();
			locked_sendKeyRequest(room);
			locked_requestSync(room);
			locked_sendPresence(room, false);
			locked_notify([roomId](BlueChatNotifyClient *c) { c->bcRoomChanged(roomId); });
		}
		else
		{
			mRooms.erase(it);
			locked_sendHello();
		}
		mConfigDirty = true;
		locked_notify([](BlueChatNotifyClient *c) { c->bcRoomListChanged(); });
	}
	flushPending();
	return true;
}

bool p3BlueChat::deleteRoom(const std::string &roomId)
{
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end()) return false;
		Room &room = it->second;
		if (room.haveGenesis && room.state.hostId == room.ownId.toStdString())
		{
			AdminCommand c;
			c.op = AdminOp::CloseRoom;
			std::string err;
			locked_issueCommand(room, c, err);
		}
	}
	flushPending();
	return leaveRoom(roomId);
}

bool p3BlueChat::reconnectRoom(const std::string &roomId)
{
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end()) return false;
		Room &room = it->second;
		const uint64_t t = now();
		if (room.removed && !room.closed && !room.state.isBanned(room.ownId.toStdString(), t))
		{
			room.removed = false;
			room.removedText.clear();
			room.joinedAt = t;
		}
		room.autoJoin = true;
		locked_sendHello();
		locked_sendKeyRequest(room);
		locked_requestSync(room);
		locked_sendPresence(room, false);
		locked_notify([roomId](BlueChatNotifyClient *c) { c->bcRoomListChanged(); c->bcRoomChanged(roomId); });
	}
	flushPending();
	return true;
}

void p3BlueChat::setAutoJoin(const std::string &roomId, bool autoJoin)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return;
	it->second.autoJoin = autoJoin;
	mConfigDirty = true;
}

void p3BlueChat::getRooms(std::list<BlueChatRoomInfo> &rooms)
{
	rooms.clear();
	RS_STACK_MUTEX(mMtx);
	for (const auto &it : mRooms)
	{
		BlueChatRoomInfo i;
		locked_fillInfo(it.second, i);
		rooms.push_back(i);
	}
}

bool p3BlueChat::getRoom(const std::string &roomId, BlueChatRoomInfo &info)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return false;
	locked_fillInfo(it->second, info);
	return true;
}

bool p3BlueChat::getMessages(const std::string &roomId, std::vector<BlueChatMessage> &msgs)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return false;
	msgs.assign(it->second.history.begin(), it->second.history.end());
	for (BlueChatMessage &m : msgs)   // the identity may have been loaded meanwhile
		if (!m.msg.authorId.empty()) knownNick(RsGxsId(m.msg.authorId), m.msg.authorNick);
	return true;
}

bool p3BlueChat::getMessage(const std::string &roomId, const std::string &msgId, BlueChatMessage &msg)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return false;
	for (const BlueChatMessage &h : it->second.history)
		if (h.msg.msgId == msgId)
		{
			msg = h;
			if (!msg.msg.authorId.empty()) knownNick(RsGxsId(msg.msg.authorId), msg.msg.authorNick);
			return true;
		}
	return false;
}

void p3BlueChat::markRead(const std::string &roomId)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end() || (it->second.unread == 0 && it->second.mentions == 0)) return;
	it->second.unread = it->second.mentions = 0;
	locked_notify([](BlueChatNotifyClient *c) { c->bcRoomListChanged(); });
}

void p3BlueChat::clearHistory(const std::string &roomId)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return;
	// Remember up to where it was cleared, so friends don't sync it back.
	uint64_t last = it->second.clearedAt;
	for (const BlueChatMessage &m : it->second.history)
		if (!m.msg.authorId.empty()) last = std::max(last, m.msg.hostTs);
	it->second.clearedAt = last;
	it->second.history.clear();
	it->second.messageRaws.clear();
	it->second.unread = it->second.mentions = 0;
	mConfigDirty = true;
	locked_notify([roomId](BlueChatNotifyClient *c) { c->bcRoomChanged(roomId); c->bcRoomListChanged(); });
}

bool p3BlueChat::sendMessage(const std::string &roomId, MsgKind kind, const std::string &text,
                             const std::string &blob, const std::string &mime, const std::string &replyTo,
                             std::string &error)
{
	RsGxsId own;
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end()) { error = "Unknown room."; return false; }
		const Room &r = it->second;
		if (r.removed) { error = r.removedText; return false; }
		if (!r.haveGenesis || !locked_currentKey(r)) { error = "Not connected to the room yet."; return false; }
		const RoomState &s = r.state;
		ErrorCode why;
		if (!canPost(s, r.ownId.toStdString(), now(), &why))
		{
			error = why == ErrorCode::Muted ? "You are muted in this room."
			      : why == ErrorCode::Moderated ? "The room is moderated (+m): only voiced members can talk."
			      : "You may not talk in this room.";
			return false;
		}
		const uint32_t need = requiredFeatures(text);
		if (need & ~s.features) { error = "Not allowed in this room: " + describeFeatures(need & ~s.features) + "."; return false; }
		if ((need & FEAT_COLORS) && s.hasMode(MODE_NO_COLORS)) { error = "Colors are disabled in this room (+c)."; return false; }
		if (kind == MsgKind::Notice && s.roleOf(r.ownId.toStdString()) < Role::Moderator)
		{ error = "Only moderators can send notices."; return false; }
		own = r.ownId;
	}
	if (text.size() > MAX_MESSAGE_LEN) { error = "Message too long (max " + std::to_string(MAX_MESSAGE_LEN) + " bytes)."; return false; }
	if (blob.size() > MAX_BLOB) { error = "Picture too big."; return false; }

	ChatMessage m;
	m.roomId = roomId;
	m.msgId = newId(8);
	m.authorId = own.toStdString();
	m.authorNick = nickOf(own);
	m.ts = now();
	m.kind = kind;
	m.text = text;
	m.blob = blob;
	m.blobMime = mime;
	m.replyTo = isHexId(replyTo, 16) ? replyTo : std::string();
	if (!sign(m.signedBytes(), own, m.signature, error)) return false;

	bool ok;
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end()) { error = "Unknown room."; return false; }
		ok = locked_publish(it->second, ObjKind::Message, encodeMessage(m), error, m.msgId);
	}
	flushPending();
	return ok;
}

bool p3BlueChat::sendAdmin(const AdminCommand &in, std::string &error)
{
	bool ok;
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(in.roomId);
		if (it == mRooms.end()) { error = "Unknown room."; return false; }
		Room &room = it->second;
		if (room.removed) { error = room.removedText; return false; }
		AdminCommand c = in;
		// Never publish a password, only its hash.
		if (c.op == AdminOp::SetKey && !c.arg.empty()) c.arg = hashKey(room.roomId, c.arg);
		// Somebody with power loses it: seal the commands known so far, so that
		// nothing can be added later with an old date.
		const Role before = room.state.roleOf(c.target);
		const bool hadPower = before >= Role::Moderator && before < Role::Owner;
		if (c.op == AdminOp::SetRole)
		{
			c.arg = hadPower && c.num < uint64_t(before) ? locked_sealFor(room, c.target) : std::string();
			c.num2 = 0;
		}
		ok = locked_issueCommand(room, c, error);
		if (ok && c.op == AdminOp::Ban && hadPower)
		{
			AdminCommand s;
			s.op = AdminOp::SetRole;
			s.target = c.target;
			s.num = uint64_t(before);
			s.num2 = SEAL_SILENT;
			s.arg = locked_sealFor(room, c.target);
			std::string err;
			if (!s.arg.empty()) locked_issueCommand(room, s, err);
		}
		if (ok && c.op == AdminOp::Invite)
		{
			InviteInfo info;
			info.roomId = room.roomId;
			info.hostId = room.state.hostId;
			info.name = room.state.name;
			info.topic = room.state.topic;
			info.inviterId = room.ownId.toStdString();
			info.inviterNick = nickOf(room.ownId);
			info.modes = room.state.modes;
			info.members = uint32_t(locked_members(room).size());
			info.ts = now();
			// Sealed for the invited identity outside the lock, retried until its key is known.
			PendingInvite pi;
			pi.info = info;
			pi.to = RsGxsId(c.target);
			pi.due = 0;
			pi.expires = now() + 1800;
			mPendingInvites.push_back(pi);
		}
		// A ban also locks the banned identity out of what is said next.
		if (ok && c.op == AdminOp::Ban) locked_rotateKey(room);
	}
	if (ok && in.op == AdminOp::Invite) sendPendingInvites();
	flushPending();
	return ok;
}

void p3BlueChat::sendPendingInvites()
{
	const uint64_t t = now();
	std::vector<PendingInvite> due;
	{
		RS_STACK_MUTEX(mMtx);
		for (auto it = mPendingInvites.begin(); it != mPendingInvites.end();)
		{
			if (t > it->expires) { it = mPendingInvites.erase(it); continue; }
			if (t >= it->due) { due.push_back(*it); it = mPendingInvites.erase(it); continue; }
			++it;
		}
	}
	for (PendingInvite &pi : due)
	{
		std::string sealed;
		if (!sealFor(pi.to, encodeInvite(pi.info), sealed))
		{
			RS_STACK_MUTEX(mMtx);
			locked_requestKey(pi.to);
			pi.due = t + 15;
			mPendingInvites.push_back(pi);
			continue;
		}
		SealedInvite si;
		si.toId = pi.to.toStdString();
		si.sealed = sealed;
		RS_STACK_MUTEX(mMtx);
		auto room = mRooms.find(pi.info.roomId);
		if (room != mRooms.end()) locked_publishClear(room->second, ObjKind::Invite, encode(si));
	}
}

void p3BlueChat::sendTyping(const std::string &roomId)
{
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mRooms.find(roomId);
		if (it == mRooms.end() || it->second.removed || !it->second.haveGenesis) return;
		Room &r = it->second;
		const uint64_t t = now();
		if (t < r.lastTypingSent + TYPING_INTERVAL) return;
		r.lastTypingSent = t;
		std::string err;
		locked_publish(r, ObjKind::Typing, encodeTyping(r.ownId.toStdString()), err);
	}
	flushPending();
}

bool p3BlueChat::inviteToRoom(const std::string &roomId, const RsGxsId &who, std::string &error)
{
	AdminCommand cmd;
	cmd.roomId = roomId;
	cmd.op = AdminOp::Invite;
	cmd.target = who.toStdString();
	return sendAdmin(cmd, error);
}

void p3BlueChat::getInvites(std::list<BlueChatInvite> &invites)
{
	invites.clear();
	RS_STACK_MUTEX(mMtx);
	for (const auto &i : mInvites) invites.push_back(i.second);
}

bool p3BlueChat::acceptInvite(const std::string &roomId, const std::string &password, std::string &error)
{
	BlueChatInvite inv;
	{
		RS_STACK_MUTEX(mMtx);
		auto it = mInvites.find(roomId);
		if (it == mInvites.end()) { error = "This invitation expired."; return false; }
		inv = it->second;
	}
	return joinRoom(roomId, RsGxsId(inv.info.hostId), inv.toId, password, error);
}

void p3BlueChat::declineInvite(const std::string &roomId)
{
	RS_STACK_MUTEX(mMtx);
	mInvites.erase(roomId);
}

void p3BlueChat::getPublicRooms(std::vector<PublicRoom> &rooms)
{
	rooms.clear();
	RS_STACK_MUTEX(mMtx);
	for (const auto &p : mPublicRooms) rooms.push_back(p.second.room);
}

std::string p3BlueChat::roomLink(const std::string &roomId)
{
	RS_STACK_MUTEX(mMtx);
	auto it = mRooms.find(roomId);
	if (it == mRooms.end()) return std::string();
	const std::string owner = it->second.haveGenesis ? it->second.state.hostId : it->second.expectedOwner;
	return "bluechat://room/" + roomId + "?host=" + owner + "&name=" + urlEncode(it->second.state.name);
}

bool p3BlueChat::parseRoomLink(const std::string &link, std::string &roomId, RsGxsId &hostId, std::string &name)
{
	const std::string prefix = "bluechat://room/";
	const size_t p = link.find(prefix);
	if (p == std::string::npos) return false;
	std::string rest = link.substr(p + prefix.size());
	const size_t end = rest.find_first_of(" \t\r\n");
	if (end != std::string::npos) rest = rest.substr(0, end);
	if (rest.size() < 32) return false;
	roomId = rest.substr(0, 32);
	if (!isHexId(roomId, 32)) return false;
	const size_t h = rest.find("host=");
	if (h == std::string::npos || rest.size() < h + 5 + 32) return false;
	const std::string host = rest.substr(h + 5, 32);
	if (!isHexId(host, 32)) return false;
	hostId = RsGxsId(host);
	name.clear();
	const size_t n = rest.find("name=");
	if (n != std::string::npos)
	{
		const size_t amp = rest.find('&', n + 5);
		name = sanitizeLine(urlDecode(rest.substr(n + 5, amp == std::string::npos ? std::string::npos : amp - n - 5)), MAX_NAME_LEN);
	}
	return true;
}

bool p3BlueChat::keepHistory()
{
	RS_STACK_MUTEX(mMtx);
	return mKeepHistory;
}

void p3BlueChat::setKeepHistory(bool keep)
{
	{
		RS_STACK_MUTEX(mMtx);
		mKeepHistory = keep;
		mConfigDirty = true;
	}
	flushPending();
}

RsGxsId p3BlueChat::defaultIdentity()
{
	RS_STACK_MUTEX(mMtx);
	return mDefaultId;
}

void p3BlueChat::setDefaultIdentity(const RsGxsId &id)
{
	{
		RS_STACK_MUTEX(mMtx);
		mDefaultId = id;
		mConfigDirty = true;
	}
	flushPending();
}

/*****************************************************************************
 * Configuration (RetroShare stores it encrypted)
 *****************************************************************************/

bool p3BlueChat::saveList(bool &cleanup, std::list<RsItem*> &lst)
{
	cleanup = true;
	// RetroShare refuses config items bigger than 256 KB (RsSerialiser::MAX_SERIAL_SIZE):
	// every room is split in chunks, each chunk in its own item.
	static const size_t CHUNK = 160 * 1024;
	auto add = [&](const std::string &k, const std::string &val) {
		RsConfigKeyValueSet *v = new RsConfigKeyValueSet();
		RsTlvKeyValue kv;
		kv.key = k;
		kv.value = val;
		v->tlvkvs.pairs.push_back(kv);
		lst.push_back(v);
	};

	RS_STACK_MUTEX(mMtx);
	add("SETTINGS", std::string("keep=") + (mKeepHistory ? "1" : "0") + ";default=" + mDefaultId.toStdString());
	for (const auto &it : mRooms)
	{
		const Room &r = it.second;
		Writer w;
		w.u8(2);
		w.str(r.roomId);
		w.str(r.ownId.toStdString());
		w.str(r.expectedOwner);
		w.str(r.password);
		w.u8(r.autoJoin ? 1 : 0);
		w.u8(r.removed ? 1 : 0);
		w.str(r.removedText);
		w.u64(r.joinedAt);
		w.u32(uint32_t(r.keys.size()));
		for (const auto &k : r.keys) { w.str(k.second.keyId); w.str(k.second.key); w.u64(k.second.ts); }
		w.str(r.genesisRaw);
		w.u32(uint32_t(r.commandRaws.size()));
		for (const auto &c : r.commandRaws) w.str(c.second);
		std::vector<const std::string*> msgs;
		if (mKeepHistory)
		{
			size_t bytes = 0;
			for (auto m = r.messageRaws.rbegin(); m != r.messageRaws.rend(); ++m)
			{
				bytes += m->second.size();
				if (bytes > STORED_RAW_BYTES) break;
				msgs.push_back(&m->second);
			}
		}
		w.u32(uint32_t(msgs.size()));
		for (auto m = msgs.rbegin(); m != msgs.rend(); ++m) w.str(**m);
		w.u64(r.clearedAt);   // optional trailing field (older configs end before it)
		const std::string b64 = base64Encode(w.data());
		const size_t parts = std::max<size_t>(1, (b64.size() + CHUNK - 1) / CHUNK);
		for (size_t i = 0; i < parts; ++i)
			add("ROOM3:" + it.first + ":" + std::to_string(i) + ":" + std::to_string(parts), b64.substr(i * CHUNK, CHUNK));
	}
	return true;
}

bool p3BlueChat::loadList(std::list<RsItem*> &load)
{
	RS_STACK_MUTEX(mMtx);
	mLoading = true;
	std::map<std::string, std::vector<std::string> > chunks;   // roomId -> base64 parts
	std::vector<std::string> records;
	for (RsItem *item : load)
	{
		RsConfigKeyValueSet *set = dynamic_cast<RsConfigKeyValueSet*>(item);
		if (set)
		{
			for (const RsTlvKeyValue &kv : set->tlvkvs.pairs)
			{
				if (kv.key == "SETTINGS")
				{
					mKeepHistory = kv.value.find("keep=0") == std::string::npos;
					const size_t d = kv.value.find("default=");
					if (d != std::string::npos && kv.value.size() >= d + 8 + 32)
						mDefaultId = RsGxsId(kv.value.substr(d + 8, 32));
					continue;
				}
				// Rooms of the first (hosted) prototype ("ROOM:") are not compatible.
				if (kv.key.compare(0, 6, "ROOM3:") == 0)
				{
					// ROOM3:<roomId>:<index>:<count>
					const std::string rest = kv.key.substr(6);
					const size_t a = rest.find(':'), b = rest.rfind(':');
					if (a == std::string::npos || b == a) continue;
					const std::string id = rest.substr(0, a);
					const size_t index = size_t(std::atol(rest.substr(a + 1, b - a - 1).c_str()));
					const size_t count = size_t(std::atol(rest.substr(b + 1).c_str()));
					if (!isHexId(id, 32) || count == 0 || count > 4096 || index >= count) continue;
					auto &parts = chunks[id];
					parts.resize(count);
					parts[index] = kv.value;
					continue;
				}
				if (kv.key.compare(0, 6, "ROOM2:") != 0) continue;
				records.push_back(base64Decode(kv.value));
			}
		}
		delete item;
	}
	load.clear();
	for (auto &c : chunks)
	{
		std::string b64;
		bool complete = true;
		for (const std::string &part : c.second) { if (part.empty()) complete = false; b64 += part; }
		if (complete) records.push_back(base64Decode(b64));
		else std::cerr << "BlueChat: room " << c.first << " is incomplete in the configuration" << std::endl;
	}
	{
		{
			for (const std::string &data : records)
			{
				Reader r(data);
				uint8_t ver, autoJoin, removed;
				std::string roomId, own, expected, password, removedText, genesisRaw;
				uint64_t joinedAt;
				uint32_t n;
				if (!r.u8(ver) || ver != 2 || !r.str(roomId, 64) || !r.str(own, 64) || !r.str(expected, 64)
				        || !r.str(password, 1024) || !r.u8(autoJoin) || !r.u8(removed) || !r.str(removedText, 1024)
				        || !r.u64(joinedAt) || !r.u32(n) || n > 256 || !isHexId(roomId, 32))
					continue;
				Room &room = mRooms[roomId];
				room.roomId = roomId;
				room.ownId = RsGxsId(own);
				room.expectedOwner = expected;
				room.password = password;
				room.autoJoin = autoJoin;
				room.removed = removed;
				room.removedText = removedText;
				room.joinedAt = joinedAt;
				room.state.roomId = roomId;
				room.state.hostId = expected;
				room.state.name = "Room " + roomId.substr(0, 6);
				bool ok = true;
				for (uint32_t i = 0; i < n && ok; ++i)
				{
					RoomKey k;
					ok = r.str(k.keyId, 64) && r.str(k.key, 64) && r.u64(k.ts);
					if (ok && k.key.size() == KEY_SIZE) room.keys[k.keyId] = k;
				}
				std::vector<std::string> raws;
				if (ok && r.str(genesisRaw, MAX_FRAME) && !genesisRaw.empty()) raws.push_back(genesisRaw);
				uint32_t nc = 0, nm = 0;
				if (ok && r.u32(nc))
					for (uint32_t i = 0; i < nc && ok; ++i) { std::string s; ok = r.str(s, MAX_FRAME); if (ok) raws.push_back(s); }
				if (ok && r.u32(nm))
					for (uint32_t i = 0; i < nm && ok; ++i) { std::string s; ok = r.str(s, MAX_FRAME); if (ok) raws.push_back(s); }
				uint64_t clearedAt = 0;
				if (ok && r.remaining() >= 8 && r.u64(clearedAt)) room.clearedAt = clearedAt;
				// Stored objects were verified when they were received.
				for (const std::string &raw : raws) locked_processEnvelope(raw, RsPeerId(), true, false, true);
				room.unread = room.mentions = 0;
			}
		}
	}
	mLoading = false;
	mNotifications.clear();
	mOutbox.clear();
	return true;
}
