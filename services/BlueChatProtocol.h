/*******************************************************************************
 * services/BlueChatProtocol.h                                                 *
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
 * BlueChat wire protocol and room model.
 *
 * This file is deliberately free of Qt and libretroshare dependencies so it
 * can be unit tested on its own (see tests/). Identities are carried as their
 * hex string form (RsGxsId::toStdString()); the service converts them.
 *
 * Shared room model, permissions and serialization helpers. The mesh wire
 * format (friend to friend flooding) is in BlueChatMesh.h. All integers are
 * big endian, strings and byte blobs are prefixed with a uint32 length.
 * See docs/Protocol.md for the full description.
 */
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace BlueChat {

static const uint8_t  PROTOCOL_VERSION = 1;

// Hard limits, enforced by Reader and by every member.
static const uint32_t MAX_STRING        = 16 * 1024;        // text, names, topics
static const uint32_t MAX_BLOB          = 512 * 1024;       // inline picture / sticker
static const uint32_t MAX_FRAME         = 2 * 1024 * 1024;  // whole frame after reassembly
static const uint32_t FRAGMENT_SIZE     = 48 * 1024;        // payload per friend packet
static const uint32_t MAX_LIST          = 4096;             // elements in any list
static const uint32_t MAX_NAME_LEN      = 64;
static const uint32_t MAX_TOPIC_LEN     = 512;
static const uint32_t MAX_MESSAGE_LEN   = 4000;
static const uint32_t MAX_BACKLOG       = 100;              // messages sent when a member syncs
static const uint32_t MAX_HISTORY       = 300;              // messages kept per room

/*****************************************************************************
 * Roles, features and modes
 *****************************************************************************/

enum class Role : uint8_t
{
	Member    = 0,
	Voice     = 1,   // +v : may talk in a moderated (+m) room
	Moderator = 2,   // +o : kick, mute, voice, timed bans, topic, delete msgs
	Admin     = 3,   // +a : permanent bans, name, features, modes, moderators
	Owner     = 4    // ~  : everything, hosts the room
};

// Chat features an admin can switch on/off for the room.
enum Feature : uint32_t
{
	FEAT_FILES        = 0x0001,  // RetroShare file links / attachments
	FEAT_PICTURES     = 0x0002,  // inline pictures
	FEAT_RS_LINKS     = 0x0004,  // retroshare:// links (non key)
	FEAT_KEY_LINKS    = 0x0008,  // retroshare:// certificate / identity / person links
	FEAT_HTTP_LINKS   = 0x0010,  // http(s):// links clickable
	FEAT_STICKERS     = 0x0020,
	FEAT_MARKUP       = 0x0040,  // **bold** *italic* `code` ||spoiler|| ...
	FEAT_COLORS       = 0x0080,  // IRC colour codes
	FEAT_EMOJI        = 0x0100,  // :smile: shortcodes

	FEAT_DEFAULT      = FEAT_PICTURES | FEAT_STICKERS | FEAT_MARKUP | FEAT_COLORS | FEAT_EMOJI
};

// IRC like channel modes.
enum Mode : uint32_t
{
	MODE_MODERATED        = 0x0001,  // +m only voice and above may talk
	MODE_TOPIC_LOCK       = 0x0002,  // +t only moderators change the topic
	MODE_INVITE_ONLY      = 0x0004,  // +i only invited identities may join
	MODE_PGP_SIGNED       = 0x0008,  // +p only PGP linked (signed) identities
	MODE_NO_BAD_REP       = 0x0010,  // +r refuse identities with negative reputation
	MODE_LISTED           = 0x0020,  // +L room announced to friends
	MODE_MEMBERS_INVITE   = 0x0040,  // +I members may invite (otherwise moderators)
	MODE_KEY              = 0x0080,  // +k password required (hash kept by host only)
	MODE_NO_COLORS        = 0x0100,  // +c strip colours (kept for IRC users)

	MODE_DEFAULT          = MODE_TOPIC_LOCK
};

enum class MsgKind : uint8_t
{
	Text    = 0,
	Action  = 1,   // /me
	Picture = 2,   // blob = image (jpeg/png/webp/gif)
	Sticker = 3,   // blob = image, text = sticker name
	File    = 4,   // text = retroshare://file link
	Notice  = 5    // /notice, shown highlighted
};

enum class AdminOp : uint8_t
{
	SetTopic    = 1,   // arg = topic
	SetName     = 2,   // arg = name
	SetFeatures = 3,   // num = feature mask
	SetModes    = 4,   // num = modes to add, num2 = modes to remove
	SetKey      = 5,   // arg = password, empty removes +k
	SetLimit    = 6,   // num = user limit (0 = none)
	SetSlowMode = 7,   // num = seconds between messages (0 = off)
	Kick        = 8,   // target, arg = reason
	Ban         = 9,   // target, arg = reason, num = duration seconds (0 = permanent)
	Unban       = 10,  // target
	SetRole     = 11,  // target, num = Role
	Mute        = 12,  // target, num = duration seconds (0 = until unmuted)
	Unmute      = 13,  // target
	Invite      = 14,  // target (added to the invite list)
	Uninvite    = 15,  // target
	DeleteMsg   = 16,  // arg = message id
	CloseRoom   = 17,  // owner only
	SetWelcome  = 18,  // arg = welcome text shown to joining members
	RotateKey   = 19   // arg = id of the new room key (moderators and above)
};

enum class EventKind : uint8_t
{
	Join = 1, Part = 2, Kick = 3, Ban = 4, Unban = 5, Topic = 6, Name = 7,
	Modes = 8, Features = 9, Role = 10, Mute = 11, Unmute = 12, Invite = 13,
	Closed = 14, Info = 15, Welcome = 16
};


enum class ErrorCode : uint8_t
{
	None = 0, NotAllowed = 1, Muted = 2, Moderated = 3, Flood = 4,
	FeatureDisabled = 5, TooLong = 6, BadSignature = 7, NotMember = 8,
	SlowMode = 9, UnknownTarget = 10
};

/*****************************************************************************
 * Data structures
 *****************************************************************************/

struct BanEntry
{
	std::string by;
	std::string reason;
	uint64_t    since = 0;
	uint64_t    until = 0;   // 0 = permanent
};

struct MuteEntry
{
	std::string by;
	uint64_t    until = 0;   // 0 = until unmuted
};

// Persistent room configuration. The full structure lives on the host;
// members receive a copy without secret fields (see RoomState::publicCopy).
struct RoomState
{
	std::string roomId;          // 32 hex chars, random
	std::string hostId;          // GXS id of the owner, the node hosting it
	std::string name;
	std::string topic;
	std::string topicBy;
	uint64_t    topicTs   = 0;
	std::string welcome;
	uint64_t    created   = 0;
	uint32_t    features  = FEAT_DEFAULT;
	uint32_t    modes     = MODE_DEFAULT;
	uint32_t    userLimit = 0;
	uint32_t    slowMode  = 0;       // seconds
	uint32_t    revision  = 0;       // bumped on every change

	std::map<std::string, Role>      roles;      // explicit roles (owner, admins, mods, voice)
	std::map<std::string, BanEntry>  bans;       // moderators+ only
	std::map<std::string, MuteEntry> mutes;
	std::set<std::string>            invited;    // moderators+ only

	// Host only, never sent.
	std::string keyHash;                         // hex sha256(roomId + password)

	Role roleOf(const std::string &id) const;
	bool isBanned(const std::string &id, uint64_t now) const;
	bool isMuted(const std::string &id, uint64_t now) const;
	bool hasFeature(uint32_t f) const { return (features & f) != 0; }
	bool hasMode(uint32_t m) const { return (modes & m) != 0; }

	// Copy that is safe to send to a member with the given role.
	RoomState publicCopy(Role viewer) const;
};

struct MemberInfo
{
	std::string id;
	std::string nick;
	Role        role   = Role::Member;
	bool        muted  = false;
	bool        away   = false;
	uint64_t    joined = 0;
};

struct ChatMessage
{
	std::string roomId;
	std::string msgId;          // 16 hex chars, random, chosen by author
	std::string authorId;
	std::string authorNick;     // display hint only, not trusted
	uint64_t    ts = 0;         // author clock, seconds
	MsgKind     kind = MsgKind::Text;
	std::string text;           // UTF-8 with IRC formatting codes
	std::string blob;           // picture / sticker bytes
	std::string blobMime;
	std::string replyTo;        // msgId this one replies to (optional)
	std::string signature;      // serialized RsTlvKeySignature (author)

	// Set by the host when it relays; not covered by the signature.
	uint64_t    hostTs = 0;
	bool        hostVerified = false;

	// Canonical bytes covered by the author's signature.
	std::string signedBytes() const;
};

struct AdminCommand
{
	std::string roomId;
	AdminOp     op = AdminOp::SetTopic;
	std::string target;
	std::string arg;
	uint64_t    num  = 0;
	uint64_t    num2 = 0;

	// Filled when the command is issued: every member checks the signature
	// and the actor's role before applying it.
	std::string cmdId;          // 16 hex
	std::string actorId;
	uint64_t    ts = 0;
	std::string signature;      // serialized RsTlvKeySignature (actor)

	std::string digest;         // not sent: first bytes of sha256(signedBytes()), set by the receiver

	std::string signedBytes() const;
};

struct RoomEvent
{
	std::string roomId;
	EventKind   kind = EventKind::Info;
	std::string actor;
	std::string actorNick;
	std::string target;
	std::string targetNick;
	std::string text;
	uint64_t    ts = 0;
	uint64_t    num = 0;
};




struct InviteInfo
{
	std::string roomId;
	std::string hostId;
	std::string name;
	std::string topic;
	std::string inviterId;
	std::string inviterNick;
	uint32_t    modes = 0;
	uint32_t    members = 0;
	uint64_t    ts = 0;
};





struct Fragment
{
	uint64_t    frameId = 0;
	uint16_t    index   = 0;
	uint16_t    count   = 0;
	std::string data;
};

// Public room record announced to friends (rooms with +L).
struct PublicRoom
{
	std::string roomId;
	std::string hostId;
	std::string name;
	std::string topic;
	uint32_t    modes    = 0;
	uint32_t    features = 0;
	uint32_t    members  = 0;
	uint8_t     hops     = 0;
	uint64_t    ts       = 0;
};

/*****************************************************************************
 * Permissions (single source of truth, used by host and GUI)
 *****************************************************************************/

const char *roleName(Role r);
const char *rolePrefix(Role r);          // "~", "&", "@", "+", ""
bool roleFromInt(uint64_t v, Role &r);

bool canPost(const RoomState &s, const std::string &id, uint64_t now, ErrorCode *why = nullptr);
bool canSetTopic(const RoomState &s, Role actor);
bool canInvite(const RoomState &s, Role actor);
// Whether actor may run op against a target with role targetRole.
bool canAdmin(const RoomState &s, Role actor, AdminOp op, Role targetRole, uint64_t num = 0);
// Mode letters as an IRC style string, e.g. "+tiL".
std::string modeString(uint32_t modes);
bool parseModeChange(const std::string &spec, uint32_t &add, uint32_t &remove);

/*****************************************************************************
 * Serialization
 *****************************************************************************/

class Writer
{
public:
	void u8(uint8_t v)   { mBuf.push_back(char(v)); }
	void u16(uint16_t v);
	void u32(uint32_t v);
	void u64(uint64_t v);
	void str(const std::string &s);
	void raw(const std::string &s) { mBuf.append(s); }
	const std::string &data() const { return mBuf; }
	std::string &data() { return mBuf; }
private:
	std::string mBuf;
};

class Reader
{
public:
	Reader(const std::string &d) : mData(d.data()), mSize(d.size()) {}
	Reader(std::string &&) = delete;   // would dangle
	Reader(const char *d, size_t n) : mData(d), mSize(n) {}
	bool u8(uint8_t &v);
	bool u16(uint16_t &v);
	bool u32(uint32_t &v);
	bool u64(uint64_t &v);
	bool str(std::string &s, uint32_t maxLen = MAX_STRING);
	bool list(uint32_t &n) { return u32(n) && n <= MAX_LIST; }
	bool atEnd() const { return mPos == mSize; }
	size_t remaining() const { return mSize - mPos; }
	std::string rest() { std::string r(mData + mPos, mSize - mPos); mPos = mSize; return r; }
private:
	const char *mData;
	size_t mSize;
	size_t mPos = 0;
};

// Generic serialization of the shared structures (no frame header).
void writeState(Writer &w, const RoomState &s, bool withSecrets);
bool readState(Reader &r, RoomState &s);
void writeMessage(Writer &w, const ChatMessage &m);
bool readMessage(Reader &r, ChatMessage &m);
void writeInvite(Writer &w, const InviteInfo &v);
bool readInvite(Reader &r, InviteInfo &v);
void writeCommand(Writer &w, const AdminCommand &c);
bool readCommand(Reader &r, AdminCommand &c);
void writeFragment(Writer &w, const Fragment &f);
bool readFragment(Reader &r, Fragment &f);

// Room state including host-only fields, for the encrypted config file.
std::string encodeStateForStorage(const RoomState &s);
bool decodeStateFromStorage(const std::string &d, RoomState &s);
// Message including signature, for history in the encrypted config file.
std::string encodeMessageForStorage(const ChatMessage &m);
bool decodeMessageFromStorage(const std::string &d, ChatMessage &m);

// Announcement list exchanged with direct friends.
std::string encodePublicRooms(const std::vector<PublicRoom> &rooms);
bool decodePublicRooms(const std::string &d, std::vector<PublicRoom> &rooms);

// Reassembles fragments received from one friend.
class Reassembler
{
public:
	// Returns true and fills frame when the last missing piece arrived.
	bool add(const Fragment &f, uint64_t now, std::string &frame);
	void expire(uint64_t now, uint64_t maxAge = 120);
	size_t pending() const { return mParts.size(); }
private:
	struct Partial { uint16_t count = 0; uint64_t first = 0; size_t bytes = 0; std::map<uint16_t, std::string> pieces; };
	std::map<uint64_t, Partial> mParts;
};

// Human readable (English) line for an event, used in the chat history.
std::string describeEvent(const RoomEvent &e);
std::string describeFeatures(uint32_t features);
std::string formatDuration(uint64_t seconds);

// Utilities
// Truncates to at most maxBytes without cutting a UTF-8 sequence.
std::string utf8Truncate(const std::string &s, size_t maxBytes);
// Single line, no control characters, trimmed, truncated.
std::string sanitizeLine(const std::string &s, size_t maxBytes);
std::string urlEncode(const std::string &s);
std::string urlDecode(const std::string &s);
std::string toHex(const std::string &bin);
std::string fromHex(const std::string &hex);
std::string base64Encode(const std::string &bin);
std::string base64Decode(const std::string &txt);
bool isHexId(const std::string &s, size_t len);

} // namespace BlueChat
