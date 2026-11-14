/*******************************************************************************
 * services/BlueChatProtocol.cc                                                *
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

#include "BlueChatProtocol.h"

#include <algorithm>
#include <cctype>

namespace BlueChat {


/*****************************************************************************
 * Room model
 *****************************************************************************/

Role RoomState::roleOf(const std::string &id) const
{
	if (id == hostId) return Role::Owner;
	auto it = roles.find(id);
	return it == roles.end() ? Role::Member : it->second;
}

bool RoomState::isBanned(const std::string &id, uint64_t now) const
{
	auto it = bans.find(id);
	if (it == bans.end()) return false;
	return it->second.until == 0 || it->second.until > now;
}

bool RoomState::isMuted(const std::string &id, uint64_t now) const
{
	auto it = mutes.find(id);
	if (it == mutes.end()) return false;
	return it->second.until == 0 || it->second.until > now;
}

RoomState RoomState::publicCopy(Role viewer) const
{
	RoomState c = *this;
	c.keyHash.clear();
	if (viewer < Role::Moderator)
	{
		c.bans.clear();
		c.invited.clear();
	}
	return c;
}

/*****************************************************************************
 * Permissions
 *****************************************************************************/

const char *roleName(Role r)
{
	switch (r)
	{
	case Role::Owner:     return "Owner";
	case Role::Admin:     return "Admin";
	case Role::Moderator: return "Moderator";
	case Role::Voice:     return "Voice";
	case Role::Member:    break;
	}
	return "Member";
}

const char *rolePrefix(Role r)
{
	switch (r)
	{
	case Role::Owner:     return "~";
	case Role::Admin:     return "&";
	case Role::Moderator: return "@";
	case Role::Voice:     return "+";
	case Role::Member:    break;
	}
	return "";
}

bool roleFromInt(uint64_t v, Role &r)
{
	if (v > uint64_t(Role::Owner)) return false;
	r = Role(uint8_t(v));
	return true;
}

bool canPost(const RoomState &s, const std::string &id, uint64_t now, ErrorCode *why)
{
	ErrorCode dummy;
	ErrorCode &w = why ? *why : dummy;
	const Role r = s.roleOf(id);
	if (s.isBanned(id, now)) { w = ErrorCode::NotAllowed; return false; }
	if (r < Role::Moderator && s.isMuted(id, now)) { w = ErrorCode::Muted; return false; }
	if (s.hasMode(MODE_MODERATED) && r < Role::Voice) { w = ErrorCode::Moderated; return false; }
	w = ErrorCode::None;
	return true;
}

bool canSetTopic(const RoomState &s, Role actor)
{
	return !s.hasMode(MODE_TOPIC_LOCK) || actor >= Role::Moderator;
}

bool canInvite(const RoomState &s, Role actor)
{
	if (actor >= Role::Moderator) return true;
	if (!s.hasMode(MODE_INVITE_ONLY)) return true;
	return s.hasMode(MODE_MEMBERS_INVITE);
}

bool canAdmin(const RoomState &s, Role actor, AdminOp op, Role targetRole, uint64_t num)
{
	switch (op)
	{
	case AdminOp::SetTopic:
		return canSetTopic(s, actor);
	case AdminOp::SetName:
	case AdminOp::SetFeatures:
	case AdminOp::SetModes:
	case AdminOp::SetKey:
	case AdminOp::SetLimit:
	case AdminOp::SetWelcome:
		return actor >= Role::Admin;
	case AdminOp::SetSlowMode:
	case AdminOp::RotateKey:
	case AdminOp::DeleteMsg:
	case AdminOp::Unban:
	case AdminOp::Uninvite:
		return actor >= Role::Moderator;
	case AdminOp::Kick:
	case AdminOp::Mute:
	case AdminOp::Unmute:
		return actor >= Role::Moderator && actor > targetRole;
	case AdminOp::Ban:
		if (actor < Role::Moderator || actor <= targetRole) return false;
		// Moderators may only ban for a limited time (max one day).
		if (actor == Role::Moderator) return num > 0 && num <= 24 * 3600;
		return true;
	case AdminOp::SetRole:
	{
		Role newRole;
		if (!roleFromInt(num, newRole) || newRole == Role::Owner) return false;
		if (actor <= targetRole) return false;
		if (actor == Role::Owner) return true;
		return actor > newRole && actor >= Role::Moderator;
	}
	case AdminOp::Invite:
		return canInvite(s, actor);
	case AdminOp::CloseRoom:
		return actor == Role::Owner;
	}
	return false;
}

struct ModeLetter { uint32_t bit; char letter; };
static const ModeLetter MODE_LETTERS[] = {
	{ MODE_MODERATED, 'm' }, { MODE_TOPIC_LOCK, 't' }, { MODE_INVITE_ONLY, 'i' },
	{ MODE_PGP_SIGNED, 'p' }, { MODE_NO_BAD_REP, 'r' }, { MODE_LISTED, 'L' },
	{ MODE_MEMBERS_INVITE, 'I' }, { MODE_KEY, 'k' }, { MODE_NO_COLORS, 'c' }
};

std::string modeString(uint32_t modes)
{
	std::string s = "+";
	for (const ModeLetter &m : MODE_LETTERS)
		if (modes & m.bit) s += m.letter;
	return s.size() == 1 ? std::string() : s;
}

bool parseModeChange(const std::string &spec, uint32_t &add, uint32_t &remove)
{
	add = remove = 0;
	bool adding = true;
	bool any = false;
	for (char c : spec)
	{
		if (c == '+') { adding = true; continue; }
		if (c == '-') { adding = false; continue; }
		bool found = false;
		for (const ModeLetter &m : MODE_LETTERS)
		{
			if (m.letter != c) continue;
			found = true;
			if (adding) { add |= m.bit; remove &= ~m.bit; }
			else        { remove |= m.bit; add &= ~m.bit; }
		}
		if (!found) return false;
		any = true;
	}
	return any;
}

/*****************************************************************************
 * Writer / Reader
 *****************************************************************************/

void Writer::u16(uint16_t v) { u8(uint8_t(v >> 8)); u8(uint8_t(v)); }
void Writer::u32(uint32_t v) { u16(uint16_t(v >> 16)); u16(uint16_t(v)); }
void Writer::u64(uint64_t v) { u32(uint32_t(v >> 32)); u32(uint32_t(v)); }
void Writer::str(const std::string &s) { u32(uint32_t(s.size())); mBuf.append(s); }

bool Reader::u8(uint8_t &v)
{
	if (mPos + 1 > mSize) return false;
	v = uint8_t(mData[mPos++]);
	return true;
}
bool Reader::u16(uint16_t &v)
{
	uint8_t a, b;
	if (!u8(a) || !u8(b)) return false;
	v = uint16_t((uint16_t(a) << 8) | b);
	return true;
}
bool Reader::u32(uint32_t &v)
{
	uint16_t a, b;
	if (!u16(a) || !u16(b)) return false;
	v = (uint32_t(a) << 16) | b;
	return true;
}
bool Reader::u64(uint64_t &v)
{
	uint32_t a, b;
	if (!u32(a) || !u32(b)) return false;
	v = (uint64_t(a) << 32) | b;
	return true;
}
bool Reader::str(std::string &s, uint32_t maxLen)
{
	uint32_t n;
	if (!u32(n) || n > maxLen || n > mSize - mPos) return false;
	s.assign(mData + mPos, n);
	mPos += n;
	return true;
}

/*****************************************************************************
 * Structures
 *****************************************************************************/

std::string ChatMessage::signedBytes() const
{
	Writer w;
	w.str("BlueChat/msg/v1");
	w.str(roomId);
	w.str(msgId);
	w.str(authorId);
	w.u64(ts);
	w.u8(uint8_t(kind));
	w.str(text);
	w.str(blob);
	w.str(blobMime);
	w.str(replyTo);
	return w.data();
}

static void writeMessageImpl(Writer &w, const ChatMessage &m, bool withHostFields)
{
	w.str(m.roomId);
	w.str(m.msgId);
	w.str(m.authorId);
	w.str(m.authorNick);
	w.u64(m.ts);
	w.u8(uint8_t(m.kind));
	w.str(m.text);
	w.str(m.blob);
	w.str(m.blobMime);
	w.str(m.replyTo);
	w.str(m.signature);
	if (withHostFields)
	{
		w.u64(m.hostTs);
		w.u8(m.hostVerified ? 1 : 0);
	}
}

static bool readMessageImpl(Reader &r, ChatMessage &m, bool withHostFields)
{
	uint8_t kind = 0;
	if (!r.str(m.roomId, 64) || !r.str(m.msgId, 64) || !r.str(m.authorId, 64) || !r.str(m.authorNick, 256)
	        || !r.u64(m.ts) || !r.u8(kind) || !r.str(m.text) || !r.str(m.blob, MAX_BLOB)
	        || !r.str(m.blobMime, 64) || !r.str(m.replyTo, 64) || !r.str(m.signature, 4096))
		return false;
	if (kind > uint8_t(MsgKind::Notice)) return false;
	m.kind = MsgKind(kind);
	if (withHostFields)
	{
		uint8_t hv = 0;
		if (!r.u64(m.hostTs) || !r.u8(hv)) return false;
		m.hostVerified = hv != 0;
	}
	return true;
}

void writeState(Writer &w, const RoomState &s, bool withSecrets)
{
	w.str(s.roomId);
	w.str(s.hostId);
	w.str(s.name);
	w.str(s.topic);
	w.str(s.topicBy);
	w.u64(s.topicTs);
	w.str(s.welcome);
	w.u64(s.created);
	w.u32(s.features);
	w.u32(s.modes);
	w.u32(s.userLimit);
	w.u32(s.slowMode);
	w.u32(s.revision);

	w.u32(uint32_t(s.roles.size()));
	for (const auto &r : s.roles) { w.str(r.first); w.u8(uint8_t(r.second)); }

	w.u32(uint32_t(s.bans.size()));
	for (const auto &b : s.bans)
	{
		w.str(b.first); w.str(b.second.by); w.str(b.second.reason);
		w.u64(b.second.since); w.u64(b.second.until);
	}
	w.u32(uint32_t(s.mutes.size()));
	for (const auto &m : s.mutes) { w.str(m.first); w.str(m.second.by); w.u64(m.second.until); }

	w.u32(uint32_t(s.invited.size()));
	for (const auto &i : s.invited) w.str(i);

	w.str(withSecrets ? s.keyHash : std::string());
}

bool readState(Reader &r, RoomState &s)
{
	s = RoomState();
	if (!r.str(s.roomId, 64) || !r.str(s.hostId, 64) || !r.str(s.name, 1024) || !r.str(s.topic)
	        || !r.str(s.topicBy, 64) || !r.u64(s.topicTs) || !r.str(s.welcome) || !r.u64(s.created)
	        || !r.u32(s.features) || !r.u32(s.modes) || !r.u32(s.userLimit) || !r.u32(s.slowMode)
	        || !r.u32(s.revision))
		return false;

	uint32_t n;
	if (!r.list(n)) return false;
	for (uint32_t i = 0; i < n; ++i)
	{
		std::string id; uint8_t role;
		if (!r.str(id, 64) || !r.u8(role) || role > uint8_t(Role::Owner)) return false;
		s.roles[id] = Role(role);
	}
	if (!r.list(n)) return false;
	for (uint32_t i = 0; i < n; ++i)
	{
		std::string id; BanEntry b;
		if (!r.str(id, 64) || !r.str(b.by, 64) || !r.str(b.reason, 1024) || !r.u64(b.since) || !r.u64(b.until))
			return false;
		s.bans[id] = b;
	}
	if (!r.list(n)) return false;
	for (uint32_t i = 0; i < n; ++i)
	{
		std::string id; MuteEntry m;
		if (!r.str(id, 64) || !r.str(m.by, 64) || !r.u64(m.until)) return false;
		s.mutes[id] = m;
	}
	if (!r.list(n)) return false;
	for (uint32_t i = 0; i < n; ++i)
	{
		std::string id;
		if (!r.str(id, 64)) return false;
		s.invited.insert(id);
	}
	return r.str(s.keyHash, 128);
}

void writeMessage(Writer &w, const ChatMessage &m) { writeMessageImpl(w, m, false); }
bool readMessage(Reader &r, ChatMessage &m) { return readMessageImpl(r, m, false); }

void writeInvite(Writer &w, const InviteInfo &v)
{
	w.str(v.roomId); w.str(v.hostId); w.str(v.name); w.str(v.topic);
	w.str(v.inviterId); w.str(v.inviterNick); w.u32(v.modes); w.u32(v.members); w.u64(v.ts);
}

bool readInvite(Reader &r, InviteInfo &v)
{
	return r.str(v.roomId, 64) && r.str(v.hostId, 64) && r.str(v.name, 1024) && r.str(v.topic)
	        && r.str(v.inviterId, 64) && r.str(v.inviterNick, 256) && r.u32(v.modes) && r.u32(v.members) && r.u64(v.ts);
}

std::string AdminCommand::signedBytes() const
{
	Writer w;
	w.str("BlueChat/cmd/v2");
	w.str(roomId); w.str(cmdId); w.str(actorId); w.u64(ts);
	w.u8(uint8_t(op)); w.str(target); w.str(arg); w.u64(num); w.u64(num2);
	return w.data();
}

void writeCommand(Writer &w, const AdminCommand &v)
{
	w.str(v.roomId); w.u8(uint8_t(v.op)); w.str(v.target); w.str(v.arg); w.u64(v.num); w.u64(v.num2);
	w.str(v.cmdId); w.str(v.actorId); w.u64(v.ts); w.str(v.signature);
}

bool readCommand(Reader &r, AdminCommand &v)
{
	uint8_t op;
	if (!r.str(v.roomId, 64) || !r.u8(op) || !r.str(v.target, 64) || !r.str(v.arg) || !r.u64(v.num) || !r.u64(v.num2)
	        || !r.str(v.cmdId, 64) || !r.str(v.actorId, 64) || !r.u64(v.ts) || !r.str(v.signature, 4096))
		return false;
	if (op < uint8_t(AdminOp::SetTopic) || op > uint8_t(AdminOp::RotateKey)) return false;
	v.op = AdminOp(op);
	return true;
}

void writeFragment(Writer &w, const Fragment &f)
{
	w.u64(f.frameId); w.u16(f.index); w.u16(f.count); w.str(f.data);
}

bool readFragment(Reader &r, Fragment &v)
{
	return r.u64(v.frameId) && r.u16(v.index) && r.u16(v.count) && r.str(v.data, FRAGMENT_SIZE)
	        && v.count > 0 && v.index < v.count;
}

/*****************************************************************************
 * Storage
 *****************************************************************************/

std::string encodeStateForStorage(const RoomState &s)
{
	Writer w;
	w.u8(1);
	writeState(w, s, true);
	return w.data();
}

bool decodeStateFromStorage(const std::string &d, RoomState &s)
{
	Reader r(d);
	uint8_t v;
	return r.u8(v) && v == 1 && readState(r, s);
}

std::string encodeMessageForStorage(const ChatMessage &m)
{
	Writer w;
	w.u8(1);
	writeMessageImpl(w, m, true);
	return w.data();
}

bool decodeMessageFromStorage(const std::string &d, ChatMessage &m)
{
	Reader r(d);
	uint8_t v;
	return r.u8(v) && v == 1 && readMessageImpl(r, m, true);
}

std::string encodePublicRooms(const std::vector<PublicRoom> &rooms)
{
	Writer w;
	w.u8(1);
	w.u32(uint32_t(rooms.size()));
	for (const PublicRoom &p : rooms)
	{
		w.str(p.roomId); w.str(p.hostId); w.str(p.name); w.str(p.topic);
		w.u32(p.modes); w.u32(p.features); w.u32(p.members); w.u8(p.hops); w.u64(p.ts);
	}
	return w.data();
}

bool decodePublicRooms(const std::string &d, std::vector<PublicRoom> &rooms)
{
	Reader r(d);
	uint8_t v;
	uint32_t n;
	if (!r.u8(v) || v != 1 || !r.list(n) || n > 256) return false;
	rooms.resize(n);
	for (PublicRoom &p : rooms)
		if (!r.str(p.roomId, 64) || !r.str(p.hostId, 64) || !r.str(p.name, 1024) || !r.str(p.topic, 2048)
		        || !r.u32(p.modes) || !r.u32(p.features) || !r.u32(p.members) || !r.u8(p.hops) || !r.u64(p.ts))
			return false;
	return true;
}

/*****************************************************************************
 * Fragmentation
 *****************************************************************************/

bool Reassembler::add(const Fragment &f, uint64_t now, std::string &frame)
{
	// Bound memory used by one tunnel: a peer cannot make us keep more than
	// a few partial frames.
	if (mParts.size() >= 8 && mParts.find(f.frameId) == mParts.end())
		return false;

	Partial &p = mParts[f.frameId];
	if (p.count == 0) { p.count = f.count; p.first = now; }
	if (p.count != f.count) { mParts.erase(f.frameId); return false; }
	if (p.pieces.count(f.index)) return false;
	p.bytes += f.data.size();
	if (p.bytes > MAX_FRAME) { mParts.erase(f.frameId); return false; }
	p.pieces[f.index] = f.data;
	if (p.pieces.size() < p.count) return false;

	frame.clear();
	frame.reserve(p.bytes);
	for (const auto &piece : p.pieces) frame += piece.second;
	mParts.erase(f.frameId);
	return true;
}

void Reassembler::expire(uint64_t now, uint64_t maxAge)
{
	for (auto it = mParts.begin(); it != mParts.end();)
		if (now > it->second.first + maxAge) it = mParts.erase(it); else ++it;
}

/*****************************************************************************
 * Descriptions
 *****************************************************************************/

std::string formatDuration(uint64_t s)
{
	if (s == 0) return "permanently";
	if (s % 86400 == 0) return std::to_string(s / 86400) + (s == 86400 ? " day" : " days");
	if (s % 3600 == 0) return std::to_string(s / 3600) + (s == 3600 ? " hour" : " hours");
	if (s % 60 == 0) return std::to_string(s / 60) + (s == 60 ? " minute" : " minutes");
	return std::to_string(s) + " seconds";
}

std::string describeFeatures(uint32_t f)
{
	struct { uint32_t bit; const char *name; } names[] = {
		{ FEAT_FILES, "files" }, { FEAT_PICTURES, "pictures" }, { FEAT_RS_LINKS, "RetroShare links" },
		{ FEAT_KEY_LINKS, "key links" }, { FEAT_HTTP_LINKS, "http links" }, { FEAT_STICKERS, "stickers" },
		{ FEAT_MARKUP, "markup" }, { FEAT_COLORS, "colors" }, { FEAT_EMOJI, "emoji" }
	};
	std::string out;
	for (const auto &n : names)
		if (f & n.bit) { if (!out.empty()) out += ", "; out += n.name; }
	return out.empty() ? "plain text only" : out;
}

std::string describeEvent(const RoomEvent &e)
{
	const std::string a = e.actorNick.empty() ? std::string("someone") : e.actorNick;
	const std::string t = e.targetNick.empty() ? std::string("someone") : e.targetNick;
	const std::string why = e.text.empty() ? std::string() : " (" + e.text + ")";
	switch (e.kind)
	{
	case EventKind::Join:     return a + " joined the room";
	case EventKind::Part:     return a + " left the room" + why;
	case EventKind::Kick:     return t + " was kicked by " + a + why;
	case EventKind::Ban:      return t + " was banned " + formatDuration(e.num) + " by " + a + why;
	case EventKind::Unban:    return t + " was unbanned by " + a;
	case EventKind::Topic:    return e.text.empty() ? a + " cleared the topic" : a + " changed the topic to: " + e.text;
	case EventKind::Name:     return a + " renamed the room to " + e.text;
	case EventKind::Modes:    return a + " sets mode " + e.text;
	case EventKind::Features: return a + " changed the chat features: " + e.text;
	case EventKind::Role:     return a + " made " + t + " " + e.text;
	case EventKind::Mute:     return t + " was muted " + (e.num ? "for " + formatDuration(e.num) + " " : std::string()) + "by " + a;
	case EventKind::Unmute:   return t + " was unmuted by " + a;
	case EventKind::Invite:   return a + " invited " + t;
	case EventKind::Closed:   return "The room was closed by " + a + why;
	case EventKind::Info:
	case EventKind::Welcome:  return e.text;
	}
	return e.text;
}

/*****************************************************************************
 * Utilities
 *****************************************************************************/

std::string utf8Truncate(const std::string &s, size_t maxBytes)
{
	if (s.size() <= maxBytes) return s;
	size_t n = maxBytes;
	// Back up over continuation bytes (10xxxxxx) to a character boundary.
	while (n > 0 && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
	return s.substr(0, n);
}

std::string sanitizeLine(const std::string &s, size_t maxBytes)
{
	std::string o;
	for (char c : s)
	{
		if (uint8_t(c) < 0x20 || c == 0x7f) { if (c == '\t' || c == '\n' || c == '\r') o += ' '; continue; }
		o += c;
	}
	size_t b = o.find_first_not_of(' ');
	size_t e = o.find_last_not_of(' ');
	o = b == std::string::npos ? std::string() : o.substr(b, e - b + 1);
	return utf8Truncate(o, maxBytes);
}

std::string urlEncode(const std::string &s)
{
	static const char *h = "0123456789ABCDEF";
	std::string o;
	for (unsigned char c : s)
	{
		if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += char(c);
		else { o += '%'; o += h[c >> 4]; o += h[c & 15]; }
	}
	return o;
}

std::string urlDecode(const std::string &s)
{
	std::string o;
	for (size_t i = 0; i < s.size(); ++i)
	{
		if (s[i] == '%' && i + 2 < s.size())
		{
			const std::string b = fromHex(s.substr(i + 1, 2));
			if (b.size() == 1) { o += b; i += 2; continue; }
		}
		o += s[i] == '+' ? ' ' : s[i];
	}
	return o;
}

std::string toHex(const std::string &bin)
{
	static const char *h = "0123456789abcdef";
	std::string o;
	o.reserve(bin.size() * 2);
	for (unsigned char c : bin) { o += h[c >> 4]; o += h[c & 15]; }
	return o;
}

static int hexVal(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

std::string fromHex(const std::string &hex)
{
	std::string o;
	if (hex.size() % 2) return o;
	for (size_t i = 0; i < hex.size(); i += 2)
	{
		int a = hexVal(hex[i]), b = hexVal(hex[i + 1]);
		if (a < 0 || b < 0) return std::string();
		o += char((a << 4) | b);
	}
	return o;
}

bool isHexId(const std::string &s, size_t len)
{
	if (s.size() != len) return false;
	for (char c : s) if (hexVal(c) < 0) return false;
	return true;
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::string &bin)
{
	std::string o;
	size_t i = 0;
	while (i + 2 < bin.size())
	{
		uint32_t n = (uint8_t(bin[i]) << 16) | (uint8_t(bin[i + 1]) << 8) | uint8_t(bin[i + 2]);
		o += B64[(n >> 18) & 63]; o += B64[(n >> 12) & 63]; o += B64[(n >> 6) & 63]; o += B64[n & 63];
		i += 3;
	}
	if (i + 1 == bin.size())
	{
		uint32_t n = uint8_t(bin[i]) << 16;
		o += B64[(n >> 18) & 63]; o += B64[(n >> 12) & 63]; o += "==";
	}
	else if (i + 2 == bin.size())
	{
		uint32_t n = (uint8_t(bin[i]) << 16) | (uint8_t(bin[i + 1]) << 8);
		o += B64[(n >> 18) & 63]; o += B64[(n >> 12) & 63]; o += B64[(n >> 6) & 63]; o += '=';
	}
	return o;
}

std::string base64Decode(const std::string &txt)
{
	int map[256];
	std::fill(map, map + 256, -1);
	for (int i = 0; i < 64; ++i) map[uint8_t(B64[i])] = i;
	std::string o;
	uint32_t acc = 0;
	int bits = 0;
	for (unsigned char c : txt)
	{
		if (c == '=') break;
		if (map[c] < 0) continue;
		acc = (acc << 6) | uint32_t(map[c]);
		bits += 6;
		if (bits >= 8)
		{
			bits -= 8;
			o += char((acc >> bits) & 0xFF);
		}
	}
	return o;
}

} // namespace BlueChat
