/*******************************************************************************
 * services/BlueChatMarkup.cc                                                  *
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

#include "BlueChatMarkup.h"
#include "BlueChatProtocol.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace BlueChat {

/*****************************************************************************
 * Colours
 *****************************************************************************/

// 0..15 classic mIRC colours, 16..98 extended palette (modern IRC spec).
static const char *PALETTE[PALETTE_SIZE] = {
	"#ffffff", "#000000", "#00007f", "#009300", "#ff0000", "#7f0000", "#9c009c", "#fc7f00",
	"#ffff00", "#00fc00", "#009393", "#00ffff", "#0000fc", "#ff00ff", "#7f7f7f", "#d2d2d2",
	"#470000", "#472100", "#474700", "#324700", "#004700", "#00472c", "#004747", "#002747",
	"#000047", "#2e0047", "#470047", "#47002a",
	"#740000", "#743a00", "#747400", "#517400", "#007400", "#007449", "#007474", "#004074",
	"#000074", "#4b0074", "#740074", "#740045",
	"#b50000", "#b56300", "#b5b500", "#7db500", "#00b500", "#00b571", "#00b5b5", "#0063b5",
	"#0000b5", "#7500b5", "#b500b5", "#b5006b",
	"#ff0000", "#ff8c00", "#ffff00", "#b2ff00", "#00ff00", "#00ffa0", "#00ffff", "#008cff",
	"#0000ff", "#a500ff", "#ff00ff", "#ff0098",
	"#ff5959", "#ffb459", "#ffff71", "#cfff60", "#6fff6f", "#65ffc9", "#6dffff", "#59b4ff",
	"#5959ff", "#c459ff", "#ff66ff", "#ff59bc",
	"#ff9c9c", "#ffd39c", "#ffff9c", "#e2ff9c", "#9cff9c", "#9cffdb", "#9cffff", "#9cd3ff",
	"#9c9cff", "#dc9cff", "#ff9cff", "#ff94d3",
	"#000000", "#131313", "#282828", "#363636", "#4d4d4d", "#656565", "#818181", "#9f9f9f",
	"#bcbcbc", "#e2e2e2", "#ffffff"
};

const char *paletteColor(int index)
{
	if (index < 0 || index >= PALETTE_SIZE) return nullptr;
	return PALETTE[index];
}

static void parseRgb(const char *hex, int &r, int &g, int &b)
{
	unsigned rr = 0, gg = 0, bb = 0;
	std::sscanf(hex + 1, "%02x%02x%02x", &rr, &gg, &bb);
	r = int(rr); g = int(gg); b = int(bb);
}

int nearestPaletteIndex(uint8_t r, uint8_t g, uint8_t b)
{
	int best = 0;
	long bestDist = -1;
	for (int i = 0; i < PALETTE_SIZE; ++i)
	{
		int pr, pg, pb;
		parseRgb(PALETTE[i], pr, pg, pb);
		long d = long(pr - r) * (pr - r) + long(pg - g) * (pg - g) + long(pb - b) * (pb - b);
		if (bestDist < 0 || d < bestDist) { bestDist = d; best = i; }
	}
	return best;
}

std::string nickColor(const std::string &id, bool darkTheme)
{
	uint32_t h = 2166136261u;
	for (unsigned char c : id) { h ^= c; h *= 16777619u; }
	const double hue = double(h % 360);
	const double s = darkTheme ? 0.65 : 0.70;
	const double l = darkTheme ? 0.68 : 0.38;
	const double c = (1 - std::fabs(2 * l - 1)) * s;
	const double hp = hue / 60.0;
	const double x = c * (1 - std::fabs(std::fmod(hp, 2.0) - 1));
	double r = 0, g = 0, b = 0;
	if (hp < 1)      { r = c; g = x; }
	else if (hp < 2) { r = x; g = c; }
	else if (hp < 3) { g = c; b = x; }
	else if (hp < 4) { g = x; b = c; }
	else if (hp < 5) { r = x; b = c; }
	else             { r = c; b = x; }
	const double m = l - c / 2;
	char buf[8];
	std::snprintf(buf, sizeof(buf), "#%02x%02x%02x",
	              int((r + m) * 255 + 0.5), int((g + m) * 255 + 0.5), int((b + m) * 255 + 0.5));
	return buf;
}

/*****************************************************************************
 * Links
 *****************************************************************************/

static bool startsWithAt(const std::string &s, size_t i, const char *p)
{
	const size_t n = std::strlen(p);
	if (i + n > s.size()) return false;
	for (size_t k = 0; k < n; ++k)
		if (std::tolower((unsigned char)s[i + k]) != p[k]) return false;
	return true;
}

LinkClass classifyLink(const std::string &url)
{
	if (startsWithAt(url, 0, "http://") || startsWithAt(url, 0, "https://")) return LinkClass::Http;
	if (startsWithAt(url, 0, "bluechat://")) return LinkClass::BlueChat;
	if (!startsWithAt(url, 0, "retroshare://")) return LinkClass::None;
	const std::string rest = url.substr(13);
	auto is = [&](const char *t) { return startsWithAt(rest, 0, t); };
	if (is("certificate") || is("person") || is("identity") || is("public_msg")) return LinkClass::RsKeyLink;
	if (is("file") || is("collection") || is("extra")) return LinkClass::RsFileLink;
	return LinkClass::RsLink;
}

static bool isUrlStart(const std::string &s, size_t i)
{
	if (i > 0 && (std::isalnum((unsigned char)s[i - 1]) || s[i - 1] == '/')) return false;
	return startsWithAt(s, i, "http://") || startsWithAt(s, i, "https://") || startsWithAt(s, i, "retroshare://")
	        || startsWithAt(s, i, "bluechat://");
}

static size_t urlEnd(const std::string &s, size_t i)
{
	size_t j = i;
	while (j < s.size())
	{
		unsigned char c = (unsigned char)s[j];
		if (c <= 0x20 || c == '<' || c == '>' || c == '"' || c == '\'' || c == '`' || c == 0x7f) break;
		++j;
	}
	// Trailing punctuation is usually not part of the link.
	while (j > i && std::strchr(".,;:!?)]}", s[j - 1])) --j;
	return j;
}

std::vector<std::string> findLinks(const std::string &text)
{
	std::vector<std::string> out;
	for (size_t i = 0; i < text.size(); ++i)
	{
		if (!isUrlStart(text, i)) continue;
		size_t e = urlEnd(text, i);
		if (e > i) out.push_back(text.substr(i, e - i));
		i = e;
	}
	return out;
}

static bool linkAllowed(LinkClass c, uint32_t features)
{
	switch (c)
	{
	case LinkClass::Http:       return features & FEAT_HTTP_LINKS;
	case LinkClass::RsLink:     return features & FEAT_RS_LINKS;
	case LinkClass::RsKeyLink:  return features & FEAT_KEY_LINKS;
	case LinkClass::RsFileLink: return features & FEAT_FILES;
	case LinkClass::BlueChat:   return true;    // room links are always allowed
	case LinkClass::None:       break;
	}
	return false;
}

/*****************************************************************************
 * Emoji
 *****************************************************************************/

struct Shortcode { const char *code; const char *utf8; };
static const Shortcode EMOJI[] = {
	{ "smile", "\xF0\x9F\x98\x84" }, { "smiley", "\xF0\x9F\x98\x83" }, { "grin", "\xF0\x9F\x98\x81" },
	{ "joy", "\xF0\x9F\x98\x82" }, { "laughing", "\xF0\x9F\x98\x86" }, { "wink", "\xF0\x9F\x98\x89" },
	{ "blush", "\xF0\x9F\x98\x8A" }, { "slight_smile", "\xF0\x9F\x99\x82" }, { "upside_down", "\xF0\x9F\x99\x83" },
	{ "heart_eyes", "\xF0\x9F\x98\x8D" }, { "kiss", "\xF0\x9F\x98\x98" }, { "sunglasses", "\xF0\x9F\x98\x8E" },
	{ "sweat_smile", "\xF0\x9F\x98\x85" }, { "thinking", "\xF0\x9F\xA4\x94" }, { "cry", "\xF0\x9F\x98\xA2" },
	{ "sob", "\xF0\x9F\x98\xAD" }, { "angry", "\xF0\x9F\x98\xA0" }, { "rage", "\xF0\x9F\x98\xA1" },
	{ "scream", "\xF0\x9F\x98\xB1" }, { "shrug", "\xF0\x9F\xA4\xB7" }, { "facepalm", "\xF0\x9F\xA4\xA6" },
	{ "heart", "\xE2\x9D\xA4\xEF\xB8\x8F" }, { "broken_heart", "\xF0\x9F\x92\x94" },
	{ "thumbsup", "\xF0\x9F\x91\x8D" }, { "+1", "\xF0\x9F\x91\x8D" }, { "thumbsdown", "\xF0\x9F\x91\x8E" },
	{ "-1", "\xF0\x9F\x91\x8E" }, { "ok_hand", "\xF0\x9F\x91\x8C" }, { "clap", "\xF0\x9F\x91\x8F" },
	{ "wave", "\xF0\x9F\x91\x8B" }, { "pray", "\xF0\x9F\x99\x8F" }, { "muscle", "\xF0\x9F\x92\xAA" },
	{ "eyes", "\xF0\x9F\x91\x80" }, { "fire", "\xF0\x9F\x94\xA5" }, { "rocket", "\xF0\x9F\x9A\x80" },
	{ "tada", "\xF0\x9F\x8E\x89" }, { "100", "\xF0\x9F\x92\xAF" }, { "check", "\xE2\x9C\x85" },
	{ "x", "\xE2\x9D\x8C" }, { "warning", "\xE2\x9A\xA0\xEF\xB8\x8F" }, { "lock", "\xF0\x9F\x94\x92" },
	{ "key", "\xF0\x9F\x94\x91" }, { "shield", "\xF0\x9F\x9B\xA1\xEF\xB8\x8F" }, { "star", "\xE2\xAD\x90" },
	{ "zap", "\xE2\x9A\xA1" }, { "bulb", "\xF0\x9F\x92\xA1" }, { "coffee", "\xE2\x98\x95" },
	{ "beer", "\xF0\x9F\x8D\xBA" }, { "pizza", "\xF0\x9F\x8D\x95" }, { "cake", "\xF0\x9F\x8E\x82" },
	{ "skull", "\xF0\x9F\x92\x80" }, { "ghost", "\xF0\x9F\x91\xBB" }, { "robot", "\xF0\x9F\xA4\x96" },
	{ "penguin", "\xF0\x9F\x90\xA7" }, { "cat", "\xF0\x9F\x90\xB1" }, { "dog", "\xF0\x9F\x90\xB6" },
	{ "bug", "\xF0\x9F\x90\x9B" }, { "poop", "\xF0\x9F\x92\xA9" }, { "chess", "\xE2\x99\x9F\xEF\xB8\x8F" },
	{ "sparkles", "\xE2\x9C\xA8" }, { "rainbow", "\xF0\x9F\x8C\x88" }, { "sun", "\xE2\x98\x80\xEF\xB8\x8F" },
	{ "moon", "\xF0\x9F\x8C\x99" }, { "globe", "\xF0\x9F\x8C\x8D" }, { "music", "\xF0\x9F\x8E\xB5" },
	{ "gift", "\xF0\x9F\x8E\x81" }, { "trophy", "\xF0\x9F\x8F\x86" }, { "computer", "\xF0\x9F\x92\xBB" }
};

static bool matchShortcode(const std::string &s, size_t i, size_t &end, const char *&utf8)
{
	if (s[i] != ':') return false;
	size_t j = i + 1;
	while (j < s.size() && j - i <= 20 && (std::isalnum((unsigned char)s[j]) || s[j] == '_' || s[j] == '+' || s[j] == '-'))
		++j;
	if (j >= s.size() || s[j] != ':' || j == i + 1) return false;
	const std::string code = s.substr(i + 1, j - i - 1);
	for (const Shortcode &e : EMOJI)
		if (code == e.code) { end = j + 1; utf8 = e.utf8; return true; }
	return false;
}

std::string replaceEmojiShortcodes(const std::string &text)
{
	std::string out;
	for (size_t i = 0; i < text.size();)
	{
		size_t end; const char *u;
		if (text[i] == ':' && matchShortcode(text, i, end, u)) { out += u; i = end; }
		else out += text[i++];
	}
	return out;
}

/*****************************************************************************
 * Stripping / analysis
 *****************************************************************************/

static size_t skipColorArgs(const std::string &s, size_t i, bool hex)
{
	// i points just after the colour control character.
	auto digits = [&](size_t p, size_t maxN) {
		size_t n = 0;
		while (p + n < s.size() && n < maxN
		       && (hex ? std::isxdigit((unsigned char)s[p + n]) : std::isdigit((unsigned char)s[p + n]))) ++n;
		return n;
	};
	const size_t want = hex ? 6 : 2;
	size_t n = digits(i, want);
	if (hex && n != 6) return i;
	if (n == 0) return i;
	i += n;
	if (i + 1 < s.size() && s[i] == ',')
	{
		size_t m = digits(i + 1, want);
		if (m > 0 && (!hex || m == 6)) i += 1 + m;
	}
	return i;
}

static bool isFormatCode(char c)
{
	return c == FMT_BOLD || c == FMT_ITALIC || c == FMT_UNDERLINE || c == FMT_STRIKE
	        || c == FMT_MONO || c == FMT_REVERSE || c == FMT_RESET;
}

std::string stripFormatting(const std::string &text)
{
	std::string out;
	for (size_t i = 0; i < text.size();)
	{
		char c = text[i];
		if (c == FMT_COLOR || c == FMT_HEXCOLOR) { i = skipColorArgs(text, i + 1, c == FMT_HEXCOLOR); continue; }
		if (isFormatCode(c)) { ++i; continue; }
		out += c; ++i;
	}
	return out;
}

std::string stripColors(const std::string &text)
{
	std::string out;
	for (size_t i = 0; i < text.size();)
	{
		char c = text[i];
		if (c == FMT_COLOR || c == FMT_HEXCOLOR) { i = skipColorArgs(text, i + 1, c == FMT_HEXCOLOR); continue; }
		if (c == FMT_REVERSE) { ++i; continue; }
		out += c; ++i;
	}
	return out;
}

uint32_t requiredFeatures(const std::string &text)
{
	uint32_t f = 0;
	for (char c : text)
		if (c == FMT_COLOR || c == FMT_HEXCOLOR || c == FMT_REVERSE) { f |= FEAT_COLORS; break; }
	for (const std::string &l : findLinks(text))
	{
		switch (classifyLink(l))
		{
		case LinkClass::Http:       f |= FEAT_HTTP_LINKS; break;
		case LinkClass::RsLink:     f |= FEAT_RS_LINKS; break;
		case LinkClass::RsKeyLink:  f |= FEAT_KEY_LINKS; break;
		case LinkClass::RsFileLink: f |= FEAT_FILES; break;
		case LinkClass::BlueChat:
		case LinkClass::None:       break;
		}
	}
	return f;
}

std::string htmlEscape(const std::string &s)
{
	std::string o;
	o.reserve(s.size() + 16);
	for (char c : s)
	{
		switch (c)
		{
		case '&': o += "&amp;"; break;
		case '<': o += "&lt;"; break;
		case '>': o += "&gt;"; break;
		case '"': o += "&quot;"; break;
		case '\'': o += "&#39;"; break;
		default:
			// Drop remaining C0 control characters (never rendered).
			if ((unsigned char)c < 0x20 && c != '\t') break;
			o += c;
		}
	}
	return o;
}

/*****************************************************************************
 * Renderer
 *****************************************************************************/

namespace {

struct Style
{
	bool bold = false, italic = false, underline = false, strike = false, mono = false, reverse = false;
	bool mdBold = false, mdItalicStar = false, mdItalicUnd = false, mdUnderline = false, mdStrike = false;
	bool spoiler = false, code = false, mention = false, quote = false;
	std::string fg, bg;

	bool operator==(const Style &o) const
	{
		return bold == o.bold && italic == o.italic && underline == o.underline && strike == o.strike
		        && mono == o.mono && reverse == o.reverse && mdBold == o.mdBold && mdItalicStar == o.mdItalicStar
		        && mdItalicUnd == o.mdItalicUnd && mdUnderline == o.mdUnderline && mdStrike == o.mdStrike
		        && spoiler == o.spoiler && code == o.code && mention == o.mention && quote == o.quote
		        && fg == o.fg && bg == o.bg;
	}
	void resetIrc() { bold = italic = underline = strike = mono = reverse = false; fg.clear(); bg.clear(); }
};

class Renderer
{
public:
	Renderer(const RenderOptions &o) : opt(o) {}

	std::string run(const std::string &text, bool &mention);

private:
	const RenderOptions &opt;
	std::string out;
	std::string buf;      // raw text pending with style cur
	Style cur;
	bool mentioned = false;

	bool markup() const { return opt.features & FEAT_MARKUP; }
	bool emoji()  const { return opt.features & FEAT_EMOJI; }

	void flush();
	void setStyle(const Style &s) { if (!(s == cur)) { flush(); cur = s; } }
	void line(const std::string &l);
	void link(const std::string &url);
	bool tryMention(const std::string &l, size_t &i);
	void codeBlockHtml(const std::vector<std::string> &lines);
};

void Renderer::flush()
{
	if (buf.empty()) return;
	std::string css;
	const bool bold = cur.bold || cur.mdBold || cur.mention;
	const bool italic = cur.italic || cur.mdItalicStar || cur.mdItalicUnd;
	const bool underline = cur.underline || cur.mdUnderline;
	const bool strike = cur.strike || cur.mdStrike;
	if (bold) css += "font-weight:600;";
	if (italic) css += "font-style:italic;";
	if (underline && strike) css += "text-decoration:underline line-through;";
	else if (underline) css += "text-decoration:underline;";
	else if (strike) css += "text-decoration:line-through;";
	// Qt does not map the generic "monospace" family on Windows: name real fonts.
	if (cur.mono || cur.code) css += "font-family:Consolas,'Courier New','DejaVu Sans Mono',monospace;";

	std::string fg = cur.fg, bg = cur.bg;
	if (cur.reverse)
	{
		std::swap(fg, bg);
		if (fg.empty()) fg = opt.darkTheme ? "#1e1f22" : "#ffffff";
		if (bg.empty()) bg = opt.darkTheme ? "#dcdcdc" : "#202020";
	}
	if (cur.code && bg.empty()) bg = opt.darkTheme ? "#2b2f36" : "#eef0f3";
	if (cur.code && fg.empty() && !cur.spoiler) fg = opt.darkTheme ? "#ff9e9e" : "#c7254e";
	if (cur.quote && fg.empty()) fg = opt.darkTheme ? "#9aa4b2" : "#5c6773";
	if (cur.mention && bg.empty()) bg = opt.darkTheme ? "#5a4a00" : "#fff1a8";

	const bool hidden = cur.spoiler && !opt.revealSpoilers;
	if (hidden)
	{
		fg = bg = opt.darkTheme ? "#4a4d55" : "#3a3a3a";
	}
	if (!fg.empty()) css += "color:" + fg + ";";
	if (!bg.empty()) css += "background-color:" + bg + ";";

	const std::string text = htmlEscape(buf);
	if (hidden && !opt.spoilerHref.empty())
		out += "<a href=\"" + htmlEscape(opt.spoilerHref) + "\" style=\"text-decoration:none;" + css + "\">" + text + "</a>";
	else if (css.empty())
		out += text;
	else
		out += "<span style=\"" + css + "\">" + text + "</span>";
	buf.clear();
}

void Renderer::link(const std::string &url)
{
	flush();
	const LinkClass c = classifyLink(url);
	if (linkAllowed(c, opt.features) && !(cur.spoiler && !opt.revealSpoilers))
	{
		std::string css = opt.darkTheme ? "color:#6cb6ff;" : "color:#0b63c4;";
		out += "<a href=\"" + htmlEscape(url) + "\" style=\"" + css + "\">" + htmlEscape(url) + "</a>";
	}
	else
	{
		buf = url;
		flush();
	}
}

bool Renderer::tryMention(const std::string &l, size_t &i)
{
	const std::string &n = opt.ownNick;
	if (n.size() < 2 || i + n.size() > l.size()) return false;
	if (i > 0 && (std::isalnum((unsigned char)l[i - 1]) || l[i - 1] == '_')) return false;
	for (size_t k = 0; k < n.size(); ++k)
		if (std::tolower((unsigned char)l[i + k]) != std::tolower((unsigned char)n[k])) return false;
	const size_t e = i + n.size();
	if (e < l.size() && (std::isalnum((unsigned char)l[e]) || l[e] == '_')) return false;

	Style s = cur;
	s.mention = true;
	setStyle(s);
	buf += l.substr(i, n.size());
	s.mention = false;
	setStyle(s);
	mentioned = true;
	i = e;
	return true;
}

static bool hasAhead(const std::string &l, size_t from, const char *delim)
{
	return l.find(delim, from) != std::string::npos;
}

void Renderer::line(const std::string &l)
{
	size_t i = 0;
	if (markup() && l.size() >= 2 && l[0] == '>' && l[1] == ' ')
	{
		Style s = cur; s.quote = true; setStyle(s);
		buf += "\xE2\x96\x8E "; // left bar
		i = 2;
	}

	while (i < l.size())
	{
		const char c = l[i];

		// IRC control codes (always parsed so they never reach the output).
		if (c == FMT_COLOR || c == FMT_HEXCOLOR)
		{
			const bool hex = c == FMT_HEXCOLOR;
			const size_t start = i + 1;
			const size_t end = skipColorArgs(l, start, hex);
			Style s = cur;
			if (end == start) { s.fg.clear(); s.bg.clear(); }
			else if (opt.colors)
			{
				const std::string args = l.substr(start, end - start);
				const size_t comma = args.find(',');
				const std::string a = args.substr(0, comma);
				const std::string b = comma == std::string::npos ? std::string() : args.substr(comma + 1);
				auto colorOf = [&](const std::string &v) -> std::string {
					if (hex) return "#" + v;
					const int idx = std::atoi(v.c_str());
					const char *p = paletteColor(idx);
					return p ? std::string(p) : std::string();
				};
				s.fg = colorOf(a);
				if (!b.empty()) s.bg = colorOf(b);
			}
			setStyle(s);
			i = end;
			continue;
		}
		if (isFormatCode(c))
		{
			Style s = cur;
			switch (c)
			{
			case FMT_BOLD:      s.bold = !s.bold; break;
			case FMT_ITALIC:    s.italic = !s.italic; break;
			case FMT_UNDERLINE: s.underline = !s.underline; break;
			case FMT_STRIKE:    s.strike = !s.strike; break;
			case FMT_MONO:      s.mono = !s.mono; break;
			case FMT_REVERSE:   if (opt.colors) s.reverse = !s.reverse; break;
			case FMT_RESET:     s.resetIrc(); break;
			}
			setStyle(s);
			++i;
			continue;
		}

		// Inside `code`: everything literal until the closing backtick.
		if (cur.code)
		{
			if (c == '`') { Style s = cur; s.code = false; setStyle(s); ++i; continue; }
			buf += c; ++i;
			continue;
		}

		if (isUrlStart(l, i))
		{
			const size_t e = urlEnd(l, i);
			link(l.substr(i, e - i));
			i = e;
			continue;
		}

		if (markup())
		{
			auto toggle2 = [&](const char *d, bool Style::*flag) -> bool {
				if (l.compare(i, 2, d) != 0) return false;
				Style s = cur;
				if (s.*flag) { s.*flag = false; }
				else if (i + 2 < l.size() && l[i + 2] != ' ' && hasAhead(l, i + 2, d)) { s.*flag = true; }
				else return false;
				setStyle(s);
				i += 2;
				return true;
			};
			if (c == '`' && hasAhead(l, i + 1, "`"))
			{
				Style s = cur; s.code = true; setStyle(s); ++i;
				continue;
			}
			if (toggle2("**", &Style::mdBold) || toggle2("__", &Style::mdUnderline)
			        || toggle2("~~", &Style::mdStrike) || toggle2("||", &Style::spoiler))
				continue;
			if (c == '*')
			{
				Style s = cur;
				const bool prevWord = i > 0 && std::isalnum((unsigned char)l[i - 1]);
				const bool nextWord = i + 1 < l.size() && std::isalnum((unsigned char)l[i + 1]);
				if (s.mdItalicStar && i > 0 && l[i - 1] != ' ' && !nextWord) { s.mdItalicStar = false; setStyle(s); ++i; continue; }
				if (!s.mdItalicStar && !prevWord && i + 1 < l.size() && l[i + 1] != ' ' && l[i + 1] != '*' && hasAhead(l, i + 1, "*"))
				{ s.mdItalicStar = true; setStyle(s); ++i; continue; }
			}
			if (c == '_')
			{
				Style s = cur;
				const bool prevWord = i > 0 && std::isalnum((unsigned char)l[i - 1]);
				const bool nextWord = i + 1 < l.size() && std::isalnum((unsigned char)l[i + 1]);
				if (s.mdItalicUnd && !nextWord) { s.mdItalicUnd = false; setStyle(s); ++i; continue; }
				if (!s.mdItalicUnd && !prevWord && i + 1 < l.size() && l[i + 1] != ' ' && l[i + 1] != '_'
				        && hasAhead(l, i + 1, "_"))
				{ s.mdItalicUnd = true; setStyle(s); ++i; continue; }
			}
		}

		if (emoji() && c == ':')
		{
			size_t end; const char *u;
			if (matchShortcode(l, i, end, u)) { buf += u; i = end; continue; }
		}

		if (!opt.ownNick.empty() && tryMention(l, i)) continue;

		buf += c;
		++i;
	}

	// Markdown and quote spans never cross a line; IRC formatting does.
	Style s = cur;
	s.mdBold = s.mdItalicStar = s.mdItalicUnd = s.mdUnderline = s.mdStrike = s.code = s.quote = false;
	s.spoiler = false;
	setStyle(s);
}

void Renderer::codeBlockHtml(const std::vector<std::string> &lines)
{
	flush();
	std::string body;
	for (size_t i = 0; i < lines.size(); ++i)
	{
		if (i) body += "\n";
		body += htmlEscape(stripFormatting(lines[i]));
	}
	const char *bg = opt.darkTheme ? "#1f2328" : "#f6f8fa";
	const char *border = opt.darkTheme ? "#3d444d" : "#d0d7de";
	const char *fg = opt.darkTheme ? "#e6edf3" : "#1f2328";
	out += std::string("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"6\" style=\"margin-top:2px; margin-bottom:2px; background-color:")
	        + bg + "; border:1px solid " + border + ";\"><tr><td><pre style=\"margin:0; color:" + fg
	        + "; font-family:Consolas,'Courier New','DejaVu Sans Mono',monospace;\">" + body + "</pre></td></tr></table>";
}

std::string Renderer::run(const std::string &text, bool &mention)
{
	size_t pos = 0;
	bool inBlock = false;
	bool needBreak = false;          // a <br/> is due before the next line
	std::vector<std::string> block;
	while (pos <= text.size())
	{
		size_t nl = text.find('\n', pos);
		if (nl == std::string::npos) nl = text.size();
		std::string l = text.substr(pos, nl - pos);
		if (!l.empty() && l.back() == '\r') l.pop_back();
		const bool last = nl == text.size();
		pos = nl + 1;

		const std::string plain = stripFormatting(l);
		if (markup() && plain.compare(0, 3, "```") == 0)
		{
			if (inBlock)
			{
				// closing fence (text after it, if any, is dropped)
				codeBlockHtml(block);
				block.clear();
				inBlock = false;
				needBreak = false;
			}
			else
			{
				const std::string after = plain.substr(3);
				const size_t close = after.find("```");
				if (close != std::string::npos)
				{
					// ```one line block```
					codeBlockHtml(std::vector<std::string>(1, after.substr(0, close)));
					needBreak = false;
				}
				else
				{
					inBlock = true;       // the rest of the fence line is the language name
					block.clear();
				}
			}
			if (last) break;
			continue;
		}
		if (inBlock)
		{
			block.push_back(l);
			if (last) break;
			continue;
		}
		if (needBreak) { flush(); out += "<br/>"; }
		line(l);
		needBreak = true;
		if (last) break;
	}
	if (inBlock) codeBlockHtml(block);   // unterminated block: show it anyway
	flush();
	mention = mentioned;
	return out;
}

} // namespace

std::string renderToHtml(const std::string &text, const RenderOptions &opt, bool *mentionsMe)
{
	Renderer r(opt);
	bool m = false;
	std::string html = r.run(text, m);
	if (mentionsMe) *mentionsMe = m;
	return html;
}

} // namespace BlueChat
