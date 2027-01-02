// Standalone tests for the Qt/RetroShare independent core of BlueChat.
// Build: g++ -std=c++17 -I../services core_tests.cpp ../services/BlueChatProtocol.cc ../services/BlueChatMarkup.cc ../services/BlueChatMesh.cc
#include "BlueChatProtocol.h"
#include "BlueChatMarkup.h"
#include "BlueChatMesh.h"

#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace BlueChat;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static bool contains(const std::string &h, const std::string &n) { return h.find(n) != std::string::npos; }

static void testRoundTrip()
{
	RoomState s;
	s.roomId = "0123456789abcdef0123456789abcdef";
	s.hostId = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
	s.name = "Blue";
	s.topic = "hello \x02world";
	s.modes = MODE_TOPIC_LOCK | MODE_INVITE_ONLY;
	s.roles["bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"] = Role::Moderator;
	s.keyHash = "secret";

	std::string st = encodeStateForStorage(s);
	RoomState s2;
	CHECK(decodeStateFromStorage(st, s2));
	CHECK(s2.name == "Blue" && s2.keyHash == "secret" && s2.roleOf(s.hostId) == Role::Owner);

	Genesis g;
	g.state = s; g.nonce = "nonce"; g.firstKeyId = "00000000000000aa"; g.ts = 10; g.signature = "sig";
	Genesis g2;
	CHECK(decode(encode(g), g2) && g2.signedBytes() == g.signedBytes());

	ChatMessage m;
	m.roomId = s.roomId; m.msgId = "1122334455667788"; m.authorId = s.hostId; m.ts = 42;
	m.kind = MsgKind::Picture; m.text = "pic"; m.blob = std::string(150000, 'x'); m.blobMime = "image/png"; m.signature = "s";
	ChatMessage m2;
	CHECK(decodeMessage(encodeMessage(m), m2) && m2.signedBytes() == m.signedBytes());

	Envelope e;
	e.roomId = s.roomId; e.objId = "0011223344556677"; e.kind = ObjKind::Message; e.ts = 5; e.hops = 2;
	e.keyId = "00000000000000aa"; e.nonce = std::string(12, 'n'); e.body = encodeMessage(m) + std::string(16, 't');
	const std::string raw = encodeEnvelope(e);
	Envelope e2;
	CHECK(decodeEnvelope(raw, e2) && e2.aad() == e.aad() && e2.body == e.body && e2.hops == 2);

	// big frames are fragmented and reassembled out of order
	const std::string frame = encodeObjectFrame(raw);
	auto pieces = fragmentWire(frame, 9);
	CHECK(pieces.size() > 1);
	Reassembler ra;
	std::string rebuilt;
	bool done = false;
	for (size_t i = pieces.size(); i-- > 0;)
	{
		Reader pr(pieces[i]);
		WireType t;
		Fragment f;
		CHECK(readWireHeader(pr, t) && t == WireType::Fragment && decodeFragmentFrame(pr, f));
		done = ra.add(f, 1, rebuilt);
	}
	CHECK(done && rebuilt == frame);
	Reader fr(rebuilt);
	WireType t;
	std::string rawBack;
	CHECK(readWireHeader(fr, t) && t == WireType::Object && decodeObjectFrame(fr, rawBack) && rawBack == raw);

	const std::string truncated = raw.substr(0, raw.size() - 3);
	CHECK(!decodeEnvelope(truncated, e2));

	KeyRequest kr; kr.roomId = s.roomId; kr.requesterId = s.hostId; kr.knownKeys = { "00000000000000aa" };
	KeyRequest kr2;
	CHECK(decode(encode(kr), kr2) && kr2.signedBytes() == kr.signedBytes());
	GrantSecret gs; gs.roomId = s.roomId; gs.keys.push_back(RoomKey{ "00000000000000bb", std::string(32, 'k'), 3 });
	GrantSecret gs2;
	CHECK(decode(encode(gs), gs2) && gs2.keys.size() == 1 && gs2.keys[0].key == gs.keys[0].key);

	std::vector<PublicRoom> pr(1);
	pr[0].roomId = s.roomId; pr[0].name = "x"; pr[0].hops = 1;
	std::vector<PublicRoom> pr2;
	CHECK(decodePublicRooms(encodePublicRooms(pr), pr2) && pr2.size() == 1 && pr2[0].hops == 1);
	CHECK(base64Decode(base64Encode("hello world!?")) == "hello world!?");
}

static void testReplay()
{
	const std::string owner = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", mod = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
	        user = "cccccccccccccccccccccccccccccccc", troll = "dddddddddddddddddddddddddddddddd";
	Genesis g;
	g.state.roomId = "0123456789abcdef0123456789abcdef";
	g.state.hostId = owner;
	g.state.name = "Room";
	g.firstKeyId = "000000000000000a";
	auto cmd = [&](const std::string &actor, AdminOp op, const std::string &target, uint64_t ts, uint64_t num = 0, const std::string &arg = "") {
		AdminCommand c; c.roomId = g.state.roomId; c.actorId = actor; c.op = op; c.target = target; c.ts = ts; c.num = num; c.arg = arg;
		c.cmdId = std::to_string(ts); while (c.cmdId.size() < 16) c.cmdId = "0" + c.cmdId;
		return c; };
	std::vector<AdminCommand> cmds;
	cmds.push_back(cmd(owner, AdminOp::SetRole, mod, 10, uint64_t(Role::Moderator)));
	cmds.push_back(cmd(user, AdminOp::SetRole, user, 11, uint64_t(Role::Admin)));      // forged escalation
	cmds.push_back(cmd(mod, AdminOp::Ban, troll, 12, 3600, "spam"));
	cmds.push_back(cmd(mod, AdminOp::Ban, user, 13, 0));                                // permanent: not allowed for mods
	cmds.push_back(cmd(mod, AdminOp::RotateKey, "", 14, 0, "000000000000000b"));
	cmds.push_back(cmd(user, AdminOp::SetName, "", 15, 0, "pwned"));
	cmds.push_back(cmd(mod, AdminOp::SetTopic, "", 16, 0, "new topic"));
	// order must not matter
	std::reverse(cmds.begin(), cmds.end());
	ReplayResult r = replay(g, cmds);
	CHECK(r.state.roleOf(mod) == Role::Moderator);
	CHECK(r.state.roleOf(user) == Role::Member);
	CHECK(r.state.isBanned(troll, 100) && !r.state.isBanned(troll, 12 + 3601));
	CHECK(!r.state.isBanned(user, 100));
	CHECK(r.authorizedKeys.count("000000000000000b") && r.authorizedKeys.count("000000000000000a"));
	CHECK(r.state.name == "Room" && r.state.topic == "new topic");
	CHECK(r.applied.size() == 4);
	// a demoted moderator loses its rights for later commands
	cmds.push_back(cmd(owner, AdminOp::SetRole, mod, 20, uint64_t(Role::Member)));
	cmds.push_back(cmd(mod, AdminOp::Kick, user, 21));
	r = replay(g, cmds);
	CHECK(r.kicks.empty());
	cmds.push_back(cmd(owner, AdminOp::CloseRoom, "", 30));
	cmds.push_back(cmd(owner, AdminOp::SetTopic, "", 31, 0, "after close"));
	r = replay(g, cmds);
	CHECK(r.closed && r.state.topic == "new topic");
}

// A moderator or admin that lost its power sends commands with an old date.
static void testBackdated()
{
	const std::string owner(32, 'a'), admin(32, 'b'), mod(32, 'c'), user(32, 'd');
	Genesis g;
	g.state.roomId = std::string(32, '1');
	g.state.hostId = owner;
	g.state.name = "Room";
	g.firstKeyId = std::string(16, '1');
	int n = 0;
	auto cmd = [&](const std::string &actor, AdminOp op, const std::string &target, uint64_t ts, uint64_t num = 0, const std::string &arg = "") {
		AdminCommand c; c.roomId = g.state.roomId; c.actorId = actor; c.op = op; c.target = target; c.ts = ts; c.num = num; c.arg = arg;
		c.cmdId = toHex("cmd" + std::to_string(10000 + ++n));
		c.digest = "dig" + std::to_string(10000 + n);
		return c; };
	const uint64_t M = uint64_t(Role::Moderator), A = uint64_t(Role::Admin), NONE = uint64_t(Role::Member);
	std::vector<AdminCommand> cmds;
	cmds.push_back(cmd(owner, AdminOp::SetRole, admin, 10, A));
	cmds.push_back(cmd(admin, AdminOp::SetRole, mod, 11, M));
	cmds.push_back(cmd(admin, AdminOp::SetTopic, "", 12, 0, "real topic"));
	cmds.push_back(cmd(mod, AdminOp::Ban, user, 13, 3600));
	const std::string adminSeal = makeSeal({ cmds[1].digest, cmds[2].digest });
	CHECK(isSeal(cmd(owner, AdminOp::SetRole, admin, 50, NONE, adminSeal)));
	CHECK(!isSeal(cmds[0]));

	// demoted with a seal: the old commands stay, back-dated ones are ignored
	cmds.push_back(cmd(owner, AdminOp::SetRole, admin, 50, NONE, adminSeal));
	cmds.push_back(cmd(admin, AdminOp::SetName, "", 20, 0, "hacked"));
	cmds.push_back(cmd(admin, AdminOp::SetRole, user, 49, M));
	cmds.push_back(cmd(admin, AdminOp::SetRole, mod, 30, NONE, makeSeal({})));   // back-dated seal
	ReplayResult r = replay(g, cmds);
	CHECK(r.state.name == "Room" && r.state.topic == "real topic");
	CHECK(r.state.roleOf(user) == Role::Member && r.state.roleOf(mod) == Role::Moderator);
	CHECK(r.state.isBanned(user, 100));

	// banned: a silent seal keeps the role, the order of arrival doesn't matter
	cmds.push_back(cmd(owner, AdminOp::Ban, mod, 60, 0));
	AdminCommand s = cmd(owner, AdminOp::SetRole, mod, 60, M, makeSeal({ cmds[3].digest }));
	s.num2 = SEAL_SILENT;
	cmds.push_back(s);
	cmds.push_back(cmd(mod, AdminOp::Mute, owner.substr(0, 31) + "e", 40, 0));
	std::reverse(cmds.begin(), cmds.end());
	r = replay(g, cmds);
	CHECK(r.state.mutes.empty() && r.state.isBanned(user, 100) && r.state.isBanned(mod, 100));
	CHECK(r.state.roleOf(mod) == Role::Moderator && r.state.name == "Room");

	// given power again: new commands count
	cmds.push_back(cmd(owner, AdminOp::SetRole, admin, 70, A));
	cmds.push_back(cmd(admin, AdminOp::SetName, "", 71, 0, "new name"));
	CHECK(replay(g, cmds).state.name == "new name");

	CHECK(makeSeal(std::vector<std::string>(5000, "12345678")).empty());
	AdminCommand k = cmd(owner, AdminOp::RotateKey, "", 80, KEY_ID_COMMITTED, std::string(16, '2'));
	cmds.push_back(k);
	r = replay(g, cmds);
	CHECK(r.committedKeys.count(k.arg) == 1 && r.committedKeys.size() == 1);
}

static void testPermissions()
{
	RoomState s;
	s.hostId = "owner";
	s.roles["admin"] = Role::Admin;
	s.roles["mod"] = Role::Moderator;
	s.roles["voice"] = Role::Voice;
	s.modes = MODE_TOPIC_LOCK;

	CHECK(canPost(s, "anyone", 0));
	s.modes |= MODE_MODERATED;
	ErrorCode e;
	CHECK(!canPost(s, "anyone", 0, &e) && e == ErrorCode::Moderated);
	CHECK(canPost(s, "voice", 0));
	s.mutes["voice"] = MuteEntry{ "mod", 0 };
	CHECK(!canPost(s, "voice", 0, &e) && e == ErrorCode::Muted);

	CHECK(!canSetTopic(s, Role::Member));
	CHECK(canSetTopic(s, Role::Moderator));

	CHECK(canAdmin(s, Role::Moderator, AdminOp::Kick, Role::Member));
	CHECK(!canAdmin(s, Role::Moderator, AdminOp::Kick, Role::Moderator));
	CHECK(!canAdmin(s, Role::Moderator, AdminOp::Ban, Role::Member, 0));        // permanent: admin only
	CHECK(canAdmin(s, Role::Moderator, AdminOp::Ban, Role::Member, 3600));
	CHECK(canAdmin(s, Role::Admin, AdminOp::Ban, Role::Moderator, 0));
	CHECK(!canAdmin(s, Role::Moderator, AdminOp::SetName, Role::Member));
	CHECK(canAdmin(s, Role::Admin, AdminOp::SetRole, Role::Member, uint64_t(Role::Moderator)));
	CHECK(!canAdmin(s, Role::Admin, AdminOp::SetRole, Role::Member, uint64_t(Role::Admin)));
	CHECK(canAdmin(s, Role::Owner, AdminOp::SetRole, Role::Member, uint64_t(Role::Admin)));
	CHECK(!canAdmin(s, Role::Owner, AdminOp::SetRole, Role::Member, uint64_t(Role::Owner)));
	CHECK(canAdmin(s, Role::Moderator, AdminOp::SetRole, Role::Member, uint64_t(Role::Voice)));
	CHECK(!canAdmin(s, Role::Admin, AdminOp::CloseRoom, Role::Member));

	uint32_t add, rem;
	CHECK(parseModeChange("+mt-i", add, rem));
	CHECK(add == (MODE_MODERATED | MODE_TOPIC_LOCK) && rem == MODE_INVITE_ONLY);
	CHECK(!parseModeChange("+z", add, rem));
	CHECK(modeString(MODE_MODERATED | MODE_LISTED) == "+mL");
}

static void testMarkup()
{
	RenderOptions o;
	std::string h = renderToHtml("<script>alert(1)</script>", o);
	CHECK(!contains(h, "<script>") && contains(h, "&lt;script&gt;"));

	h = renderToHtml("a \x02" "bold\x02 b", o);
	CHECK(contains(h, "font-weight:600") && contains(h, ">bold</span>"));

	h = renderToHtml("\x03" "4,1red on black", o);
	CHECK(contains(h, "color:#ff0000;background-color:#000000;"));

	h = renderToHtml("\x03" "52x", o);
	CHECK(contains(h, "color:#ff0000"));

	h = renderToHtml("\x04" "12ab34hex", o);
	CHECK(contains(h, "color:#12ab34"));

	o.colors = false;
	h = renderToHtml("\x03" "4red", o);
	CHECK(!contains(h, "#ff0000") && contains(h, "red"));
	o.colors = true;

	h = renderToHtml("**b** *i* __u__ ~~s~~ `c**ode` ||sp||", o);
	CHECK(contains(h, "font-weight:600"));
	CHECK(contains(h, "font-style:italic"));
	CHECK(contains(h, "text-decoration:underline"));
	CHECK(contains(h, "line-through"));
	CHECK(contains(h, "c**ode"));
	CHECK(contains(h, "sp</span>") || contains(h, "sp</a>"));

	h = renderToHtml("snake_case_name and 2*3*4", o);
	CHECK(!contains(h, "italic"));

	o.features &= ~FEAT_MARKUP;
	h = renderToHtml("**b**", o);
	CHECK(contains(h, "**b**"));
	o.features = 0xFFFFFFFF;

	h = renderToHtml("see https://example.org/a?b=1&c=2.", o);
	CHECK(contains(h, "<a href=\"https://example.org/a?b=1&amp;c=2\""));
	o.features &= ~FEAT_HTTP_LINKS;
	h = renderToHtml("see https://example.org", o);
	CHECK(!contains(h, "<a "));
	o.features = 0xFFFFFFFF;

	h = renderToHtml("javascript:alert(1) \"><img src=x>", o);
	CHECK(!contains(h, "<img") && !contains(h, "<a "));

	o.ownNick = "defnax";
	bool m = false;
	renderToHtml("hey DefNax!", o, &m);
	CHECK(m);
	renderToHtml("hey defnaxx", o, &m);
	CHECK(!m);

	h = renderToHtml("> quoted\nnext", o);
	CHECK(contains(h, "<br/>"));

	h = renderToHtml("```\ncode <b>\n```", o);
	CHECK(contains(h, "monospace") && contains(h, "code &lt;b&gt;"));

	h = renderToHtml("nice :thumbsup:", o);
	CHECK(contains(h, "\xF0\x9F\x91\x8D"));

	CHECK(stripFormatting("\x02" "a\x03" "4,5b\x0F" "c") == "abc");
	CHECK(requiredFeatures("x \x03" "4y") & FEAT_COLORS);
	CHECK(requiredFeatures("retroshare://certificate?x") == FEAT_KEY_LINKS);
	CHECK(requiredFeatures("retroshare://file?name=a") == FEAT_FILES);
	CHECK(requiredFeatures("retroshare://forum?id=1") == FEAT_RS_LINKS);
	CHECK(requiredFeatures("http://a.b") == FEAT_HTTP_LINKS);
	CHECK(nearestPaletteIndex(255, 0, 0) == 4);
	CHECK(nickColor("abc", false).size() == 7);
}

static void testUtils()
{
	CHECK(utf8Truncate("a\xC3\xA9", 2) == "a");
	CHECK(utf8Truncate("a\xC3\xA9", 3) == "a\xC3\xA9");
	CHECK(sanitizeLine("  hi\nthere\x02 ", 64) == "hi there");
	CHECK(urlDecode(urlEncode("Blue Room & co")) == "Blue Room & co");
	RoomEvent e; e.kind = EventKind::Ban; e.actorNick = "op"; e.targetNick = "troll"; e.num = 3600; e.text = "spam";
	CHECK(describeEvent(e) == "troll was banned 1 hour by op (spam)");
	CHECK(describeFeatures(FEAT_PICTURES | FEAT_COLORS) == "pictures, colors");
}

int main()
{
	testUtils();
	testRoundTrip();
	testReplay();
	testBackdated();
	testPermissions();
	testMarkup();
	if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
	std::printf("all tests passed\n");
	return 0;
}
