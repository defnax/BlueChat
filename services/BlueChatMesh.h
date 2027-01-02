/*******************************************************************************
 * services/BlueChatMesh.h                                                     *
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
 * BlueChat mesh protocol: rooms without a central host.
 *
 * Like RetroShare chat lobbies, room objects are flooded from friend to
 * friend between the nodes that take part in a room. Unlike lobbies:
 *
 *  - Everything said in a room is encrypted with a room key
 *    (ChaCha20-Poly1305). Friends that only relay can't read it.
 *  - The room key is handed to a new member encrypted for its GXS identity
 *    (KeyGrant). After a ban a moderator rotates the key, the banned
 *    identity does not get the new one.
 *  - Messages, presence and moderation commands are signed by their author
 *    identity. The room "genesis" (initial state) is signed by the owner and
 *    the room id is derived from the owner id, so nobody can forge a room.
 *  - The room state (name, topic, modes, roles, bans...) is the result of
 *    replaying the signed commands on the genesis. Each member replays them
 *    itself and checks the role of every actor, so moderation works with
 *    the owner offline and fake commands are ignored by everybody.
 *
 * This file is free of Qt and libretroshare (unit tested in tests/).
 */
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "BlueChatProtocol.h"

namespace BlueChat {

static const uint8_t  MESH_MAX_HOPS   = 12;
static const uint8_t  INVITE_MAX_HOPS = 3;
static const uint32_t KEY_SIZE        = 32;
static const uint32_t NONCE_SIZE      = 12;
static const uint32_t TAG_SIZE        = 16;

/* ------------------------------------------------------------ friend wire */

enum class WireType : uint8_t
{
	Hello       = 1,   // rooms I take part in (routing)
	Object      = 2,   // a flooded room object (Envelope)
	SyncRequest = 3,   // give me what I missed in a room
	SyncReply   = 4,   // raw envelopes
	Fragment    = 5,   // piece of a bigger frame
	PublicRooms = 6    // +L rooms I know of
};

std::string wireHeader(WireType t);
bool readWireHeader(Reader &r, WireType &t);

/* --------------------------------------------------------- room objects */

enum class ObjKind : uint8_t
{
	Genesis    = 1,   // encrypted: owner signed initial state
	Control    = 2,   // encrypted: signed moderation command
	Message    = 3,   // encrypted: signed chat message
	Presence   = 4,   // encrypted: signed "I am here / I leave"
	Typing     = 5,   // encrypted: typing notification
	KeyRequest = 6,   // clear:     signed request to get the room key
	KeyGrant   = 7,   // clear:     room keys sealed for one identity
	Invite     = 8    // clear:     invitation sealed for one identity
};

inline bool isEncrypted(ObjKind k) { return k <= ObjKind::Typing; }

struct Envelope
{
	std::string roomId;      // 32 hex
	std::string objId;       // 16 hex, random, used for de-duplication
	ObjKind     kind = ObjKind::Message;
	uint64_t    ts = 0;
	uint8_t     hops = 0;    // not authenticated, only limits flooding
	std::string keyId;       // 16 hex, room key used (encrypted kinds)
	std::string nonce;       // 12 bytes
	std::string body;        // ciphertext + 16 byte tag, or clear payload

	// Additional authenticated data of the AEAD: binds the ciphertext to
	// its room, object id, kind, time and key.
	std::string aad() const;
};

std::string encodeEnvelope(const Envelope &e);
bool decodeEnvelope(const std::string &raw, Envelope &e);

std::string encodeHello(const std::vector<std::string> &roomIds);
bool decodeHello(Reader &r, std::vector<std::string> &roomIds);
std::string encodeObjectFrame(const std::string &rawEnvelope);
bool decodeObjectFrame(Reader &r, std::string &rawEnvelope);

struct SyncRequest
{
	std::string roomId;
	uint64_t    since = 0;       // newest message we have
	bool        wantState = true;
};
std::string encode(const SyncRequest &s);
bool decode(Reader &r, SyncRequest &s);

struct SyncReply
{
	std::string roomId;
	std::vector<std::string> envelopes;
};
std::string encode(const SyncReply &s);
bool decode(Reader &r, SyncReply &s);

std::string encodePublicRoomsFrame(const std::vector<PublicRoom> &rooms);
bool decodePublicRoomsFrame(Reader &r, std::vector<PublicRoom> &rooms);

// Splits a wire frame in Fragment frames when it is bigger than FRAGMENT_SIZE.
std::vector<std::string> fragmentWire(const std::string &frame, uint64_t frameId);
bool decodeFragmentFrame(Reader &r, Fragment &f);

/* ------------------------------------------------------- inner payloads */

struct Genesis
{
	RoomState   state;        // state.hostId is the owner identity
	std::string nonce;        // roomId = hex(sha256(ownerId | nonce))[0..32]
	std::string firstKeyId;
	uint64_t    ts = 0;
	std::string signature;    // owner
	std::string ownerKey;     // owner public key (serialized RsTlvPublicRSAKey), optional, not signed: self-certifying
	std::string signedBytes() const;
};
std::string encode(const Genesis &g);
bool decode(const std::string &d, Genesis &g);

struct Presence
{
	std::string roomId;
	std::string id;
	std::string nick;
	uint64_t    ts = 0;
	uint8_t     flags = 0;    // 1 = leaving
	std::string signature;
	std::string pubKey;       // author public key, optional, lets members verify without waiting for GXS
	std::string signedBytes() const;
};
std::string encode(const Presence &p);
bool decode(const std::string &d, Presence &p);

std::string encodeTyping(const std::string &id);
bool decodeTyping(const std::string &d, std::string &id);

std::string encodeMessage(const ChatMessage &m);
bool decodeMessage(const std::string &d, ChatMessage &m);
std::string encodeCommand(const AdminCommand &c);
bool decodeCommand(const std::string &d, AdminCommand &c);

struct KeyRequest
{
	std::string roomId;
	std::string requesterId;
	std::string nick;
	std::string proof;        // password proof for +k rooms (hex), see passwordProof()
	uint64_t    ts = 0;
	std::vector<std::string> knownKeys;
	std::string signature;
	std::string pubKey;       // requester public key, optional: the room key can be sealed for it right away
	std::string signedBytes() const;
};
std::string encode(const KeyRequest &k);
bool decode(const std::string &d, KeyRequest &k);

struct RoomKey
{
	std::string keyId;
	std::string key;          // 32 bytes
	uint64_t    ts = 0;
};

struct GrantSecret            // sealed for the recipient identity
{
	std::string roomId;
	std::vector<RoomKey> keys;
};
std::string encode(const GrantSecret &g);
bool decode(const std::string &d, GrantSecret &g);

struct KeyGrant
{
	std::string roomId;
	std::string toId;
	std::string fromId;
	std::string sealed;       // GrantSecret encrypted for toId
	uint64_t    ts = 0;
	std::string signature;    // fromId
	std::string fromKey;      // granter public key, optional
	std::string ownerKey;     // room owner public key, optional: the newcomer can check the room at once
	std::string signedBytes() const;
};
std::string encode(const KeyGrant &k);
bool decode(const std::string &d, KeyGrant &k);

struct SealedInvite
{
	std::string toId;
	std::string sealed;       // InviteInfo encrypted for toId
};
std::string encode(const SealedInvite &s);
bool decode(const std::string &d, SealedInvite &s);
std::string encodeInvite(const InviteInfo &i);
bool decodeInvite(const std::string &d, InviteInfo &i);

/* ----------------------------------------------------------- replay */

struct Kick
{
	std::string target;
	std::string actor;
	std::string reason;
	uint64_t    ts = 0;
};

struct DeleteRequest
{
	std::string msgId;
	std::string actor;
	Role        actorRole = Role::Member;
};

struct ReplayResult
{
	RoomState                         state;
	std::map<std::string, uint64_t>   authorizedKeys;   // keyId -> time authorized
	std::vector<Kick>                 kicks;
	std::vector<DeleteRequest>        deletes;
	std::set<std::string>             committedKeys;    // key ids that are a hash of the key (see KEY_ID_COMMITTED)
	std::set<std::string>             applied;          // valid cmdIds
	bool                              closed = false;
	std::string                       closedBy;
};

// Applies one command (signature already checked) if the actor's role
// allows it. Deterministic: every member computes the same state.
bool applyCommand(ReplayResult &r, const AdminCommand &c, std::string *error = nullptr);

// Commands carry the time claimed by their author. Two rules keep somebody
// from abusing it:
// - Commands from the future are refused until their time has come.
// - Seal: when a moderator or admin loses power, the command that does it lists
//   the digests of the commands of that identity known so far. Every other
//   command of it with an older time was sent later and back-dated: ignored.
//   It is the arg of SetRole, which older versions ignore.
static const uint64_t COMMAND_MAX_AHEAD = 600;   // seconds, for clocks that are a bit off
static const size_t   DIGEST_SIZE       = 8;
static const uint64_t SEAL_SILENT       = 1;     // SetRole num2: only a seal, the role stays the same

std::string makeSeal(const std::vector<std::string> &digests);   // empty if there are too many
bool isSeal(const AdminCommand &c);

// RotateKey num: the key id is a hash of the key, so that nobody can hand out
// another key under the same id.
static const uint64_t KEY_ID_COMMITTED  = 1;

// Genesis state + commands sorted by (ts, cmdId).
ReplayResult replay(const Genesis &g, const std::vector<AdminCommand> &cmds);

// Event describing an applied command, for the history.
RoomEvent eventFor(const AdminCommand &c, const RoomState &after);

// Password proof bound to the requesting identity: hex(sha256-like) is
// computed by the caller; this returns the bytes to hash.
std::string passwordProofInput(const std::string &keyHash, const std::string &requesterId);

} // namespace BlueChat
