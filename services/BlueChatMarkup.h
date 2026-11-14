/*******************************************************************************
 * services/BlueChatMarkup.h                                                   *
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
 * Message text format: plain UTF-8, never HTML.
 *
 * Formatting is carried with IRC control codes (compatible with mIRC):
 *   0x02 bold   0x1D italic   0x1F underline   0x1E strike   0x11 monospace
 *   0x16 reverse   0x0F reset
 *   0x03<fg>[,<bg>]           palette colour, 0..98 (16 classic + 83 extended)
 *   0x04<RRGGBB>[,<RRGGBB>]   any RGB colour
 * and, when the room enables FEAT_MARKUP, a small Markdown subset:
 *   **bold**  *italic*  _italic_  __underline__  ~~strike~~  `code`
 *   ```code block```  ||spoiler||  "> quote" at line start
 *
 * Received text is always HTML escaped first; the renderer only emits the
 * tags it creates itself, so a message can never inject markup.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BlueChat {

// IRC control characters.
static const char FMT_BOLD      = 0x02;
static const char FMT_COLOR     = 0x03;
static const char FMT_HEXCOLOR  = 0x04;
static const char FMT_RESET     = 0x0F;
static const char FMT_MONO      = 0x11;
static const char FMT_REVERSE   = 0x16;
static const char FMT_ITALIC    = 0x1D;
static const char FMT_STRIKE    = 0x1E;
static const char FMT_UNDERLINE = 0x1F;

static const int PALETTE_SIZE = 99;

// "#rrggbb" of palette entry 0..98, nullptr if out of range.
const char *paletteColor(int index);
// Palette index closest to the given RGB value.
int nearestPaletteIndex(uint8_t r, uint8_t g, uint8_t b);
// Stable readable colour for a nickname/identity.
std::string nickColor(const std::string &id, bool darkTheme);

enum class LinkClass { None, Http, RsLink, RsKeyLink, RsFileLink, BlueChat };
LinkClass classifyLink(const std::string &url);

struct RenderOptions
{
	uint32_t    features = 0xFFFFFFFF;  // room features (BlueChat::Feature)
	bool        colors = true;          // false if room has +c or FEAT_COLORS off
	bool        darkTheme = false;
	std::string ownNick;                // highlighted when mentioned
	std::string spoilerHref;            // link target for hidden spoilers ("" = no link)
	bool        revealSpoilers = false;
};

// Converts message text to safe HTML (inline, no <html>/<body>).
std::string renderToHtml(const std::string &text, const RenderOptions &opt, bool *mentionsMe = nullptr);

// Removes every formatting code (for notifications, tooltips, search).
std::string stripFormatting(const std::string &text);

// Removes only the colour codes (used when colours are disabled).
std::string stripColors(const std::string &text);

// Features a message needs: links it contains, colour codes it uses.
uint32_t requiredFeatures(const std::string &text);

// Replaces :shortcode: emoji by the Unicode character.
std::string replaceEmojiShortcodes(const std::string &text);

// All http(s)://, retroshare:// and bluechat:// links found in the text.
std::vector<std::string> findLinks(const std::string &text);

std::string htmlEscape(const std::string &s);

} // namespace BlueChat
