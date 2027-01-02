/*******************************************************************************
 * services/BlueChatMesh.cc                                                    *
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

#include "BlueChatMesh.h"

#include <algorithm>

namespace BlueChat {

static const char MAGIC[4] = { 'B', 'L', 'C', '2' };

std::string wireHeader(WireType t)
{
	std::string h(MAGIC, 4);
	h.push_back(char(t));
	return h;
}

bool readWireHeader(Reader &r, WireType &t)
{
	for (int i = 0; i < 4; ++i)
	{
		uint8_t c;
		if (!r.u8(c) || char(c) != MAGIC[i]) return false;
	}
	uint8_t v;
	if (!r.u8(v) || v < uint8_t(WireType::Hello) || v > uint8_t(WireType::PublicRooms)) return false;
	t = WireType(v);
	return true;
}

/* ------------------------------------------------------------ envelope */

std::string Envelope::aad() const
{
	Writer w;
	w.str("BlueChat/env/v2");
	w.str(roomId); w.str(objId); w.u8(uint8_t(kind)); w.u64(ts); w.str(keyId);
	return w.data();
}

std::string encodeEnvelope(const Envelope &e)
{
	Writer w;
	w.u8(2);
	w.str(e.roomId); w.str(e.objId); w.u8(uint8_t(e.kind)); w.u64(e.ts); w.u8(e.hops);
	w.str(e.keyId); w.str(e.nonce); w.str(e.body);
	return w.data();
}

bool decodeEnvelope(const std::string &raw, Envelope &e)
{
	Reader r(raw);
	uint8_t v, k;
	if (!r.u8(v) || v != 2 || !r.str(e.roomId, 64) || !r.str(e.objId, 64) || !r.u8(k) || !r.u64(e.ts)
	        || !r.u8(e.hops) || !r.str(e.keyId, 64) || !r.str(e.nonce, 64) || !r.str(e.body, MAX_BLOB + 64 * 1024))
		return false;
	if (k < uint8_t(ObjKind::Genesis) || k > uint8_t(ObjKind::Invite)) return false;
	e.kind = ObjKind(k);
	if (!isHexId(e.roomId, 32) || !isHexId(e.objId, 16)) return false;
	if (isEncrypted(e.kind) && (!isHexId(e.keyId, 16) || e.nonce.size() != NONCE_SIZE || e.body.size() < TAG_SIZE))
		return false;
	return r.atEnd();
}

/* ---------------------------------------------------------- wire frames */

std::string encodeHello(const std::vector<std::string> &roomIds)
{
	Writer w;
	w.raw(wireHeader(WireType::Hello));
	w.u32(uint32_t(roomIds.size()));
	for (const std::string &r : roomIds) w.str(r);
	return w.data();
}

bool decodeHello(Reader &r, std::vector<std::string> &roomIds)
{
	uint32_t n;
	if (!r.list(n) || n > 1024) return false;
	roomIds.resize(n);
	for (std::string &s : roomIds) if (!r.str(s, 64) || !isHexId(s, 32)) return false;
	return true;
}

std::string encodeObjectFrame(const std::string &rawEnvelope)
{
	Writer w;
	w.raw(wireHeader(WireType::Object));
	w.str(rawEnvelope);
	return w.data();
}

bool decodeObjectFrame(Reader &r, std::string &rawEnvelope)
{
	return r.str(rawEnvelope, MAX_FRAME);
}

std::string encode(const SyncRequest &s)
{
	Writer w;
	w.raw(wireHeader(WireType::SyncRequest));
	w.str(s.roomId); w.u64(s.since); w.u8(s.wantState ? 1 : 0);
	return w.data();
}

bool decode(Reader &r, SyncRequest &s)
{
	uint8_t ws;
	if (!r.str(s.roomId, 64) || !r.u64(s.since) || !r.u8(ws)) return false;
	s.wantState = ws != 0;
	return isHexId(s.roomId, 32);
}

std::string encode(const SyncReply &s)
{
	Writer w;
	w.raw(wireHeader(WireType::SyncReply));
	w.str(s.roomId);
	w.u32(uint32_t(s.envelopes.size()));
	for (const std::string &e : s.envelopes) w.str(e);
	return w.data();
}

bool decode(Reader &r, SyncReply &s)
{
	uint32_t n;
	if (!r.str(s.roomId, 64) || !r.list(n)) return false;
	s.envelopes.resize(n);
	for (std::string &e : s.envelopes) if (!r.str(e, MAX_FRAME)) return false;
	return true;
}

std::string encodePublicRoomsFrame(const std::vector<PublicRoom> &rooms)
{
	Writer w;
	w.raw(wireHeader(WireType::PublicRooms));
	w.str(encodePublicRooms(rooms));
	return w.data();
}

bool decodePublicRoomsFrame(Reader &r, std::vector<PublicRoom> &rooms)
{
	std::string d;
	return r.str(d, 512 * 1024) && decodePublicRooms(d, rooms);
}

std::vector<std::string> fragmentWire(const std::string &frame, uint64_t frameId)
{
	std::vector<std::string> out;
	if (frame.size() <= FRAGMENT_SIZE) { out.push_back(frame); return out; }
	const size_t count = (frame.size() + FRAGMENT_SIZE - 1) / FRAGMENT_SIZE;
	if (count > 0xFFFF) return out;
	for (size_t i = 0; i < count; ++i)
	{
		Fragment f;
		f.frameId = frameId;
		f.index = uint16_t(i);
		f.count = uint16_t(count);
		f.data = frame.substr(i * FRAGMENT_SIZE, FRAGMENT_SIZE);
		Writer w;
		w.raw(wireHeader(WireType::Fragment));
		writeFragment(w, f);
		out.push_back(w.data());
	}
	return out;
}

bool decodeFragmentFrame(Reader &r, Fragment &f) { return readFragment(r, f); }

/* ------------------------------------------------------- inner payloads */

std::string Genesis::signedBytes() const
{
	Writer w;
	w.str("BlueChat/genesis/v2");
	writeState(w, state, true);
	w.str(nonce); w.str(firstKeyId); w.u64(ts);
	return w.data();
}

std::string encode(const Genesis &g)
{
	Writer w;
	w.u8(1);
	writeState(w, g.state, true);
	w.str(g.nonce); w.str(g.firstKeyId); w.u64(g.ts); w.str(g.signature);
	w.str(g.ownerKey);
	return w.data();
}

bool decode(const std::string &d, Genesis &g)
{
	Reader r(d);
	uint8_t v;
	if (!(r.u8(v) && v == 1 && readState(r, g.state) && r.str(g.nonce, 64) && r.str(g.firstKeyId, 64)
	        && r.u64(g.ts) && r.str(g.signature, 4096)))
		return false;
	g.ownerKey.clear();
	if (!r.atEnd() && !r.str(g.ownerKey, 4096)) return false;   // optional (newer versions)
	return r.atEnd();
}

std::string Presence::signedBytes() const
{
	Writer w;
	w.str("BlueChat/presence/v2");
	w.str(roomId); w.str(id); w.str(nick); w.u64(ts); w.u8(flags);
	return w.data();
}

std::string encode(const Presence &p)
{
	Writer w;
	w.str(p.roomId); w.str(p.id); w.str(p.nick); w.u64(p.ts); w.u8(p.flags); w.str(p.signature);
	w.str(p.pubKey);
	return w.data();
}

bool decode(const std::string &d, Presence &p)
{
	Reader r(d);
	if (!(r.str(p.roomId, 64) && r.str(p.id, 64) && r.str(p.nick, 256) && r.u64(p.ts) && r.u8(p.flags)
	        && r.str(p.signature, 4096)))
		return false;
	p.pubKey.clear();
	if (!r.atEnd() && !r.str(p.pubKey, 4096)) return false;
	return r.atEnd();
}

std::string encodeTyping(const std::string &id)
{
	Writer w;
	w.str(id);
	return w.data();
}

bool decodeTyping(const std::string &d, std::string &id)
{
	Reader r(d);
	return r.str(id, 64) && r.atEnd();
}

std::string encodeMessage(const ChatMessage &m)
{
	Writer w;
	writeMessage(w, m);
	return w.data();
}

bool decodeMessage(const std::string &d, ChatMessage &m)
{
	Reader r(d);
	return readMessage(r, m) && r.atEnd();
}

std::string encodeCommand(const AdminCommand &c)
{
	Writer w;
	writeCommand(w, c);
	return w.data();
}

bool decodeCommand(const std::string &d, AdminCommand &c)
{
	Reader r(d);
	return readCommand(r, c) && r.atEnd();
}

std::string KeyRequest::signedBytes() const
{
	Writer w;
	w.str("BlueChat/keyreq/v2");
	w.str(roomId); w.str(requesterId); w.str(nick); w.str(proof); w.u64(ts);
	w.u32(uint32_t(knownKeys.size()));
	for (const std::string &k : knownKeys) w.str(k);
	return w.data();
}

std::string encode(const KeyRequest &k)
{
	Writer w;
	w.str(k.roomId); w.str(k.requesterId); w.str(k.nick); w.str(k.proof); w.u64(k.ts);
	w.u32(uint32_t(k.knownKeys.size()));
	for (const std::string &s : k.knownKeys) w.str(s);
	w.str(k.signature);
	w.str(k.pubKey);
	return w.data();
}

bool decode(const std::string &d, KeyRequest &k)
{
	Reader r(d);
	uint32_t n;
	if (!r.str(k.roomId, 64) || !r.str(k.requesterId, 64) || !r.str(k.nick, 256) || !r.str(k.proof, 128)
	        || !r.u64(k.ts) || !r.list(n) || n > 256)
		return false;
	k.knownKeys.resize(n);
	for (std::string &s : k.knownKeys) if (!r.str(s, 64)) return false;
	if (!r.str(k.signature, 4096)) return false;
	k.pubKey.clear();
	if (!r.atEnd() && !r.str(k.pubKey, 4096)) return false;
	return r.atEnd();
}

std::string encode(const GrantSecret &g)
{
	Writer w;
	w.u8(1);
	w.str(g.roomId);
	w.u32(uint32_t(g.keys.size()));
	for (const RoomKey &k : g.keys) { w.str(k.keyId); w.str(k.key); w.u64(k.ts); }
	return w.data();
}

bool decode(const std::string &d, GrantSecret &g)
{
	Reader r(d);
	uint8_t v;
	uint32_t n;
	if (!r.u8(v) || v != 1 || !r.str(g.roomId, 64) || !r.list(n) || n > 256) return false;
	g.keys.resize(n);
	for (RoomKey &k : g.keys)
		if (!r.str(k.keyId, 64) || !r.str(k.key, 64) || !r.u64(k.ts) || !isHexId(k.keyId, 16) || k.key.size() != KEY_SIZE)
			return false;
	return r.atEnd();
}

std::string KeyGrant::signedBytes() const
{
	Writer w;
	w.str("BlueChat/grant/v2");
	w.str(roomId); w.str(toId); w.str(fromId); w.str(sealed); w.u64(ts);
	return w.data();
}

std::string encode(const KeyGrant &k)
{
	Writer w;
	w.str(k.roomId); w.str(k.toId); w.str(k.fromId); w.str(k.sealed); w.u64(k.ts); w.str(k.signature);
	w.str(k.fromKey); w.str(k.ownerKey);
	return w.data();
}

bool decode(const std::string &d, KeyGrant &k)
{
	Reader r(d);
	if (!(r.str(k.roomId, 64) && r.str(k.toId, 64) && r.str(k.fromId, 64) && r.str(k.sealed, 64 * 1024)
	        && r.u64(k.ts) && r.str(k.signature, 4096)))
		return false;
	k.fromKey.clear();
	k.ownerKey.clear();
	if (!r.atEnd() && !(r.str(k.fromKey, 4096) && r.str(k.ownerKey, 4096))) return false;
	return r.atEnd();
}

std::string encode(const SealedInvite &s)
{
	Writer w;
	w.str(s.toId); w.str(s.sealed);
	return w.data();
}

bool decode(const std::string &d, SealedInvite &s)
{
	Reader r(d);
	return r.str(s.toId, 64) && r.str(s.sealed, 64 * 1024) && r.atEnd();
}

std::string encodeInvite(const InviteInfo &i)
{
	Writer w;
	writeInvite(w, i);
	return w.data();
}

bool decodeInvite(const std::string &d, InviteInfo &i)
{
	Reader r(d);
	return readInvite(r, i) && r.atEnd();
}

std::string passwordProofInput(const std::string &keyHash, const std::string &requesterId)
{
	return "BlueChat/proof/v2/" + keyHash + "/" + requesterId;
}

/* ---------------------------------------------------------------- replay */

bool applyCommand(ReplayResult &res, const AdminCommand &c, std::string *error)
{
	std::string dummy;
	std::string &err = error ? *error : dummy;
	RoomState &s = res.state;
	if (res.closed) { err = "The room is closed."; return false; }
	if (c.roomId != s.roomId || !isHexId(c.actorId, 32)) { err = "Malformed command."; return false; }

	const Role ar = s.roleOf(c.actorId);
	if (s.isBanned(c.actorId, c.ts)) { err = "Banned identities cannot moderate."; return false; }

	const bool needsTarget = c.op == AdminOp::Kick || c.op == AdminOp::Ban || c.op == AdminOp::Unban
	        || c.op == AdminOp::SetRole || c.op == AdminOp::Mute || c.op == AdminOp::Unmute
	        || c.op == AdminOp::Invite || c.op == AdminOp::Uninvite;
	if (needsTarget && !isHexId(c.target, 32)) { err = "Unknown identity."; return false; }
	if (needsTarget && c.target == s.hostId && c.op != AdminOp::Invite) { err = "The owner cannot be targeted."; return false; }
	const Role tr = needsTarget ? s.roleOf(c.target) : Role::Member;

	if (c.op == AdminOp::DeleteMsg)
	{
		// Checked against the message author by the caller: the author may
		// always delete, moderators may delete messages of lower roles.
		DeleteRequest d;
		d.msgId = c.arg;
		d.actor = c.actorId;
		d.actorRole = ar;
		res.deletes.push_back(d);
		res.applied.insert(c.cmdId);
		return true;
	}
	if (!canAdmin(s, ar, c.op, tr, c.num)) { err = std::string("Permission denied for the role ") + roleName(ar) + "."; return false; }

	switch (c.op)
	{
	case AdminOp::SetTopic:
		s.topic = utf8Truncate(c.arg, MAX_TOPIC_LEN);
		s.topicBy = c.actorId;
		s.topicTs = c.ts;
		break;
	case AdminOp::SetName:
	{
		const std::string n = sanitizeLine(c.arg, MAX_NAME_LEN);
		if (n.empty()) { err = "The room name cannot be empty."; return false; }
		s.name = n;
		break;
	}
	case AdminOp::SetFeatures:
		s.features = uint32_t(c.num) & 0x1FF;
		break;
	case AdminOp::SetModes:
	{
		uint32_t add = uint32_t(c.num) & ~MODE_KEY, rem = uint32_t(c.num2);
		if (s.keyHash.empty()) rem |= MODE_KEY;
		s.modes = (s.modes | add) & ~rem;
		break;
	}
	case AdminOp::SetKey:
		// arg is the password hash computed by the actor, never the password
		if (c.arg.empty()) { s.keyHash.clear(); s.modes &= ~MODE_KEY; }
		else { s.keyHash = c.arg.substr(0, 128); s.modes |= MODE_KEY; }
		break;
	case AdminOp::SetLimit:
		s.userLimit = uint32_t(std::min<uint64_t>(c.num, 10000));
		break;
	case AdminOp::SetSlowMode:
		s.slowMode = uint32_t(std::min<uint64_t>(c.num, 3600));
		break;
	case AdminOp::Kick:
		res.kicks.push_back(Kick{ c.target, c.actorId, sanitizeLine(c.arg, 256), c.ts });
		break;
	case AdminOp::Ban:
	{
		BanEntry b;
		b.by = c.actorId;
		b.reason = sanitizeLine(c.arg, 256);
		b.since = c.ts;
		b.until = c.num ? c.ts + c.num : 0;
		s.bans[c.target] = b;
		s.invited.erase(c.target);
		break;
	}
	case AdminOp::Unban:
		if (!s.bans.erase(c.target)) { err = "This identity is not banned."; return false; }
		break;
	case AdminOp::SetRole:
	{
		Role nr;
		roleFromInt(c.num, nr);
		if (nr == Role::Member) s.roles.erase(c.target); else s.roles[c.target] = nr;
		break;
	}
	case AdminOp::Mute:
		s.mutes[c.target] = MuteEntry{ c.actorId, c.num ? c.ts + c.num : 0 };
		break;
	case AdminOp::Unmute:
		if (!s.mutes.erase(c.target)) { err = "This identity is not muted."; return false; }
		break;
	case AdminOp::Invite:
		s.invited.insert(c.target);
		break;
	case AdminOp::Uninvite:
		s.invited.erase(c.target);
		break;
	case AdminOp::SetWelcome:
		s.welcome = utf8Truncate(c.arg, 1000);
		break;
	case AdminOp::RotateKey:
		if (!isHexId(c.arg, 16)) { err = "Bad key id."; return false; }
		res.authorizedKeys[c.arg] = c.ts;
		if (c.num == KEY_ID_COMMITTED) res.committedKeys.insert(c.arg);
		break;
	case AdminOp::CloseRoom:
		res.closed = true;
		res.closedBy = c.actorId;
		break;
	case AdminOp::DeleteMsg:
		break;
	}
	++s.revision;
	res.applied.insert(c.cmdId);
	return true;
}

static const char SEAL_MAGIC[] = "S1";

std::string makeSeal(const std::vector<std::string> &digests)
{
	std::string s(SEAL_MAGIC);
	for (const std::string &d : digests) if (d.size() == DIGEST_SIZE) s += d;
	return s.size() <= MAX_STRING ? s : std::string();
}

bool isSeal(const AdminCommand &c)
{
	return c.op == AdminOp::SetRole && c.arg.compare(0, 2, SEAL_MAGIC) == 0 && (c.arg.size() - 2) % DIGEST_SIZE == 0;
}

ReplayResult replay(const Genesis &g, const std::vector<AdminCommand> &cmds)
{
	std::vector<const AdminCommand*> sorted;
	for (const AdminCommand &c : cmds) sorted.push_back(&c);
	std::sort(sorted.begin(), sorted.end(), [](const AdminCommand *a, const AdminCommand *b) {
		return a->ts != b->ts ? a->ts < b->ts : a->cmdId < b->cmdId; });

	// A seal can itself be back-dated by somebody who lost power. Only a higher
	// role can seal an identity, so the seals of the owner are settled first,
	// then those of admins, then moderators. Dropping commands can make others
	// invalid (and the reverse): repeat until nothing changes. Every extra
	// round drops at least one command.
	std::set<const AdminCommand*> dropped;
	Role rank = Role::Owner;
	while (true)
	{
		ReplayResult r;
		r.state = g.state;
		r.authorizedKeys[g.firstKeyId] = g.ts;
		std::vector<const AdminCommand*> seals;
		for (const AdminCommand *c : sorted)
		{
			if (dropped.count(c)) continue;
			const Role actorRole = r.state.roleOf(c->actorId);
			if (applyCommand(r, *c) && isSeal(*c) && actorRole >= rank) seals.push_back(c);
		}

		const size_t before = dropped.size();
		for (const AdminCommand *s : seals)
		{
			std::set<std::string> known;
			for (size_t i = 2; i < s->arg.size(); i += DIGEST_SIZE) known.insert(s->arg.substr(i, DIGEST_SIZE));
			for (const AdminCommand *c : sorted)
				if (c->actorId == s->target && c->ts <= s->ts && !known.count(c->digest)) dropped.insert(c);
		}
		if (dropped.size() != before) continue;
		if (rank == Role::Moderator) return r;
		rank = Role(uint8_t(rank) - 1);
	}
}

RoomEvent eventFor(const AdminCommand &c, const RoomState &s)
{
	RoomEvent e;
	e.roomId = c.roomId;
	e.actor = c.actorId;
	e.target = c.target;
	e.ts = c.ts;
	e.num = c.num;
	switch (c.op)
	{
	case AdminOp::SetTopic:    e.kind = EventKind::Topic; e.text = s.topic; break;
	case AdminOp::SetName:     e.kind = EventKind::Name; e.text = s.name; break;
	case AdminOp::SetFeatures: e.kind = EventKind::Features; e.text = describeFeatures(s.features); break;
	case AdminOp::SetModes:    e.kind = EventKind::Modes; e.text = modeString(s.modes); if (e.text.empty()) e.text = "-all"; break;
	case AdminOp::SetKey:      e.kind = EventKind::Modes; e.text = c.arg.empty() ? "-k" : "+k"; break;
	case AdminOp::SetLimit:    e.kind = EventKind::Modes; e.text = c.num ? "+l " + std::to_string(c.num) : "-l"; break;
	case AdminOp::SetSlowMode: e.kind = EventKind::Info; e.text = c.num ? "Slow mode set to " + formatDuration(c.num) : "Slow mode disabled"; break;
	case AdminOp::Kick:        e.kind = EventKind::Kick; e.text = c.arg; break;
	case AdminOp::Ban:         e.kind = EventKind::Ban; e.text = c.arg; break;
	case AdminOp::Unban:       e.kind = EventKind::Unban; break;
	case AdminOp::SetRole:
	{
		Role r = Role::Member;
		roleFromInt(c.num, r);
		e.kind = EventKind::Role;
		e.text = r == Role::Member ? "a regular member" : roleName(r);
		break;
	}
	case AdminOp::Mute:        e.kind = EventKind::Mute; break;
	case AdminOp::Unmute:      e.kind = EventKind::Unmute; break;
	case AdminOp::Invite:      e.kind = EventKind::Invite; break;
	case AdminOp::Uninvite:    e.kind = EventKind::Info; e.text = "Invitation removed"; break;
	case AdminOp::SetWelcome:  e.kind = EventKind::Info; e.text = c.arg.empty() ? "Welcome message removed" : "Welcome message updated"; break;
	case AdminOp::RotateKey:   e.kind = EventKind::Info; e.text = "The room key was renewed"; break;
	case AdminOp::CloseRoom:   e.kind = EventKind::Closed; break;
	case AdminOp::DeleteMsg:   e.kind = EventKind::Info; e.text = "A message was deleted"; break;
	}
	return e;
}

} // namespace BlueChat
