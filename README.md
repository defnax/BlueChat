# BlueChat – secure group chat for RetroShare

Rooms work like RetroShare chat lobbies: no central server, room objects hop from friend to friend between the members, and a room keeps working while its owner is offline. On top of that:

- **Encrypted rooms:** everything said is encrypted with a room key (ChaCha20-Poly1305). Friends that only relay can't read it. A new member gets the key from any online member, sealed for its GXS identity.
- **Signed:** messages, presence and moderation commands are signed by their author identity. The room id is derived from the owner id and the owner signs the initial room state, so a room can't be forged.
- **Decentralized moderation:** every member replays the signed commands (roles, bans, mutes, topic, modes, features) and checks the actor's role, so fake commands are ignored by everyone. A ban renews the room key, and the banned identity doesn't get the new one.
- **Features:** owner/admin/moderator/voice, kick/ban/mute, editable name, topic and welcome, admin-chosen chat features (files, pictures, stickers, RS links, key links, http links, markup, colors, emoji), IRC modes (+m +t +i +k +l +p +r +L +I +c), slow mode, flood control, 99-color mIRC palette plus RGB (IRC codes, never HTML), markdown subset, spoilers, replies, typing indicator, message deletion, `bluechat://` room links, invites sealed for an identity, public rooms announced to friends, history synced from friends and kept in RetroShare's encrypted config.

**Limit (same as lobbies):** to join, one of your friends must be in the room.

## Dice roller

BlueChat supports dice rolls directly in a room with the `/roll` command. The
general format is:

```
/roll [count]d[sides]
```

Multiple dice groups can be combined with `+`:

```
/roll d20
/roll 2d6
/roll 3d8 + 1d20
/roll 4d4 + 2d10 + d100
```

The result is sent to the room as a normal signed BlueChat message and is
displayed as a dice result card with the individual rolls and the total.
Dice rolls are limited to 100 dice per command and 1000 sides per die.

## Build

Requires the RetroShare sources (libretroshare and retroshare-gui), Qt 5 or Qt 6 and a C++17 compiler.

**qmake** (from the RetroShare root):

```
cd plugins/BlueChat
qmake BlueChat.pro CONFIG+=release
make            # Windows/MSYS2: mingw32-make
```

The plugin library is written to `plugins/BlueChat/lib/`.

**CMake**: the plugin is built with the other plugins (`-DRS_PLUGIN_BLUECHAT=ON`, default ON).

**Core unit tests** (no Qt needed): `-DBLUECHAT_TESTS=ON`, then `ctest`.

## Translations

Texts are in `lang/BlueChat_<language>.ts`. Open one in Qt Linguist, translate, and rebuild: lrelease runs during the build and the translations are built into the plugin. BlueChat then follows the language chosen in RetroShare.

- After changing texts in the code or the `.ui` files: `lupdate BlueChat.pro` refreshes the `.ts` files.
- Emoji names and search keywords are in `gui/emoji/<language>.txt` (from Unicode CLDR, one emoji per line). A language without a file uses the English keywords.
- New language: add `lang/BlueChat_<code>.ts` to `TRANSLATIONS` in `BlueChat.pro` and to `BLUECHAT_TS_FILES` in `CMakeLists.txt`, then run `lupdate`.

## Install

Copy the library (`BlueChat.dll`, `libBlueChat.so` or `libBlueChat.dylib`) into RetroShare's plugin folder:

- Windows: `%APPDATA%\RetroShare\extensions6\`
- Linux: `~/.retroshare/extensions6/`
- macOS: `~/Library/Application Support/RetroShare/extensions6/`

Restart RetroShare, enable BlueChat under *Options → Plugins* and restart again. Type `/help` in a room to see the commands.
