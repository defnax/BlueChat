/*******************************************************************************
 * gui/EmojiStickerPicker.cpp                                                  *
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

#include "gui/EmojiStickerPicker.h"
#include "ui_EmojiStickerPicker.h"

#include <QButtonGroup>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QListWidgetItem>
#include <QScreen>
#include <QToolButton>
#include <QUrl>

#include "gui/BlueChatSettings.h"

namespace {

struct EmojiEntry { const char *emoji; const char *name; const char *category; };

// Emoji, search keywords, category.
const EmojiEntry EMOJI[] = {
	{ "\360\237\230\200", "grinning", "smileys" },
	{ "\360\237\230\203", "smiley happy", "smileys" },
	{ "\360\237\230\204", "smile happy", "smileys" },
	{ "\360\237\230\201", "grin", "smileys" },
	{ "\360\237\230\206", "laughing", "smileys" },
	{ "\360\237\230\205", "sweat smile", "smileys" },
	{ "\360\237\244\243", "rofl rolling laughing", "smileys" },
	{ "\360\237\230\202", "joy tears laughing", "smileys" },
	{ "\360\237\231\202", "slight smile", "smileys" },
	{ "\360\237\231\203", "upside down", "smileys" },
	{ "\360\237\230\211", "wink", "smileys" },
	{ "\360\237\230\212", "blush", "smileys" },
	{ "\360\237\230\207", "innocent halo angel", "smileys" },
	{ "\360\237\245\260", "love hearts", "smileys" },
	{ "\360\237\230\215", "heart eyes love", "smileys" },
	{ "\360\237\244\251", "star struck", "smileys" },
	{ "\360\237\230\230", "kiss", "smileys" },
	{ "\360\237\230\227", "kissing", "smileys" },
	{ "\360\237\230\232", "kissing closed eyes", "smileys" },
	{ "\360\237\230\231", "kissing smiling", "smileys" },
	{ "\360\237\230\213", "yum tasty", "smileys" },
	{ "\360\237\230\233", "tongue", "smileys" },
	{ "\360\237\230\234", "wink tongue crazy", "smileys" },
	{ "\360\237\244\252", "zany crazy", "smileys" },
	{ "\360\237\230\235", "squint tongue", "smileys" },
	{ "\360\237\244\221", "money", "smileys" },
	{ "\360\237\244\227", "hug", "smileys" },
	{ "\360\237\244\255", "hand over mouth", "smileys" },
	{ "\360\237\244\253", "shush quiet", "smileys" },
	{ "\360\237\244\224", "thinking", "smileys" },
	{ "\360\237\244\220", "zipper mouth", "smileys" },
	{ "\360\237\244\250", "raised eyebrow", "smileys" },
	{ "\360\237\230\220", "neutral", "smileys" },
	{ "\360\237\230\221", "expressionless", "smileys" },
	{ "\360\237\230\266", "no mouth", "smileys" },
	{ "\360\237\230\217", "smirk", "smileys" },
	{ "\360\237\230\222", "unamused", "smileys" },
	{ "\360\237\231\204", "eye roll", "smileys" },
	{ "\360\237\230\254", "grimace", "smileys" },
	{ "\360\237\244\245", "lying", "smileys" },
	{ "\360\237\230\214", "relieved", "smileys" },
	{ "\360\237\230\224", "pensive", "smileys" },
	{ "\360\237\230\252", "sleepy", "smileys" },
	{ "\360\237\244\244", "drool", "smileys" },
	{ "\360\237\230\264", "sleeping", "smileys" },
	{ "\360\237\230\267", "mask sick", "smileys" },
	{ "\360\237\244\222", "thermometer sick", "smileys" },
	{ "\360\237\244\225", "bandage hurt", "smileys" },
	{ "\360\237\244\242", "nauseated", "smileys" },
	{ "\360\237\244\256", "vomit", "smileys" },
	{ "\360\237\244\247", "sneeze", "smileys" },
	{ "\360\237\245\265", "hot", "smileys" },
	{ "\360\237\245\266", "cold freezing", "smileys" },
	{ "\360\237\245\264", "woozy", "smileys" },
	{ "\360\237\230\265", "dizzy", "smileys" },
	{ "\360\237\244\257", "mind blown exploding", "smileys" },
	{ "\360\237\244\240", "cowboy", "smileys" },
	{ "\360\237\245\263", "party", "smileys" },
	{ "\360\237\230\216", "cool sunglasses", "smileys" },
	{ "\360\237\244\223", "nerd", "smileys" },
	{ "\360\237\247\220", "monocle", "smileys" },
	{ "\360\237\230\225", "confused", "smileys" },
	{ "\360\237\230\237", "worried", "smileys" },
	{ "\360\237\231\201", "frown", "smileys" },
	{ "\342\230\271\357\270\217", "frowning sad", "smileys" },
	{ "\360\237\230\256", "open mouth wow", "smileys" },
	{ "\360\237\230\257", "hushed", "smileys" },
	{ "\360\237\230\262", "astonished", "smileys" },
	{ "\360\237\230\263", "flushed", "smileys" },
	{ "\360\237\245\272", "pleading", "smileys" },
	{ "\360\237\230\246", "frowning open", "smileys" },
	{ "\360\237\230\247", "anguished", "smileys" },
	{ "\360\237\230\250", "fearful", "smileys" },
	{ "\360\237\230\260", "anxious", "smileys" },
	{ "\360\237\230\245", "sad relieved", "smileys" },
	{ "\360\237\230\242", "cry", "smileys" },
	{ "\360\237\230\255", "sob", "smileys" },
	{ "\360\237\230\261", "scream", "smileys" },
	{ "\360\237\230\226", "confounded", "smileys" },
	{ "\360\237\230\243", "persevere", "smileys" },
	{ "\360\237\230\236", "disappointed", "smileys" },
	{ "\360\237\230\223", "sweat", "smileys" },
	{ "\360\237\230\251", "weary", "smileys" },
	{ "\360\237\230\253", "tired", "smileys" },
	{ "\360\237\245\261", "yawn", "smileys" },
	{ "\360\237\230\244", "triumph huff", "smileys" },
	{ "\360\237\230\241", "rage angry", "smileys" },
	{ "\360\237\230\240", "angry", "smileys" },
	{ "\360\237\244\254", "cursing", "smileys" },
	{ "\360\237\230\210", "devil smiling", "smileys" },
	{ "\360\237\221\277", "imp devil", "smileys" },
	{ "\360\237\222\200", "skull dead", "smileys" },
	{ "\342\230\240\357\270\217", "skull crossbones", "smileys" },
	{ "\360\237\222\251", "poop", "smileys" },
	{ "\360\237\244\241", "clown", "smileys" },
	{ "\360\237\221\271", "ogre", "smileys" },
	{ "\360\237\221\272", "goblin", "smileys" },
	{ "\360\237\221\273", "ghost", "smileys" },
	{ "\360\237\221\275", "alien", "smileys" },
	{ "\360\237\221\276", "space invader", "smileys" },
	{ "\360\237\244\226", "robot", "smileys" },
	{ "\360\237\230\272", "cat smile", "smileys" },
	{ "\360\237\230\270", "cat grin", "smileys" },
	{ "\360\237\230\271", "cat joy", "smileys" },
	{ "\360\237\230\273", "cat heart eyes", "smileys" },
	{ "\360\237\230\274", "cat smirk", "smileys" },
	{ "\360\237\230\275", "cat kiss", "smileys" },
	{ "\360\237\231\200", "cat weary", "smileys" },
	{ "\360\237\230\277", "cat cry", "smileys" },
	{ "\360\237\230\276", "cat pout", "smileys" },
	{ "\342\235\244\357\270\217", "heart red love", "smileys" },
	{ "\360\237\247\241", "orange heart", "smileys" },
	{ "\360\237\222\233", "yellow heart", "smileys" },
	{ "\360\237\222\232", "green heart", "smileys" },
	{ "\360\237\222\231", "blue heart", "smileys" },
	{ "\360\237\222\234", "purple heart", "smileys" },
	{ "\360\237\226\244", "black heart", "smileys" },
	{ "\360\237\244\215", "white heart", "smileys" },
	{ "\360\237\244\216", "brown heart", "smileys" },
	{ "\360\237\222\224", "broken heart", "smileys" },
	{ "\342\235\243\357\270\217", "heart exclamation", "smileys" },
	{ "\360\237\222\225", "two hearts", "smileys" },
	{ "\360\237\222\236", "revolving hearts", "smileys" },
	{ "\360\237\222\223", "beating heart", "smileys" },
	{ "\360\237\222\227", "growing heart", "smileys" },
	{ "\360\237\222\226", "sparkling heart", "smileys" },
	{ "\360\237\222\230", "cupid", "smileys" },
	{ "\360\237\222\235", "heart ribbon", "smileys" },
	{ "\360\237\222\257", "hundred", "smileys" },
	{ "\360\237\222\242", "anger", "smileys" },
	{ "\360\237\222\245", "boom collision", "smileys" },
	{ "\360\237\222\253", "dizzy star", "smileys" },
	{ "\360\237\222\246", "sweat drops", "smileys" },
	{ "\360\237\222\250", "dash", "smileys" },
	{ "\360\237\222\254", "speech", "smileys" },
	{ "\360\237\222\255", "thought", "smileys" },
	{ "\360\237\222\244", "zzz sleep", "smileys" },
	{ "\360\237\221\213", "wave hello", "people" },
	{ "\360\237\244\232", "raised back hand", "people" },
	{ "\360\237\226\220\357\270\217", "hand fingers", "people" },
	{ "\342\234\213", "raised hand", "people" },
	{ "\360\237\226\226", "vulcan", "people" },
	{ "\360\237\221\214", "ok", "people" },
	{ "\360\237\244\214", "pinched", "people" },
	{ "\360\237\244\217", "pinch", "people" },
	{ "\342\234\214\357\270\217", "victory peace", "people" },
	{ "\360\237\244\236", "crossed fingers luck", "people" },
	{ "\360\237\244\237", "love you", "people" },
	{ "\360\237\244\230", "rock horns", "people" },
	{ "\360\237\244\231", "call me", "people" },
	{ "\360\237\221\210", "point left", "people" },
	{ "\360\237\221\211", "point right", "people" },
	{ "\360\237\221\206", "point up", "people" },
	{ "\360\237\226\225", "middle finger", "people" },
	{ "\360\237\221\207", "point down", "people" },
	{ "\342\230\235\357\270\217", "index up", "people" },
	{ "\360\237\221\215", "thumbs up yes +1", "people" },
	{ "\360\237\221\216", "thumbs down no -1", "people" },
	{ "\342\234\212", "fist", "people" },
	{ "\360\237\221\212", "punch", "people" },
	{ "\360\237\244\233", "left fist", "people" },
	{ "\360\237\244\234", "right fist", "people" },
	{ "\360\237\221\217", "clap", "people" },
	{ "\360\237\231\214", "raised hands hooray", "people" },
	{ "\360\237\221\220", "open hands", "people" },
	{ "\360\237\244\262", "palms", "people" },
	{ "\360\237\244\235", "handshake deal", "people" },
	{ "\360\237\231\217", "pray thanks please", "people" },
	{ "\342\234\215\357\270\217", "writing", "people" },
	{ "\360\237\222\205", "nail polish", "people" },
	{ "\360\237\244\263", "selfie", "people" },
	{ "\360\237\222\252", "muscle strong", "people" },
	{ "\360\237\247\240", "brain", "people" },
	{ "\360\237\221\200", "eyes look", "people" },
	{ "\360\237\221\201\357\270\217", "eye", "people" },
	{ "\360\237\221\205", "tongue", "people" },
	{ "\360\237\221\204", "mouth", "people" },
	{ "\360\237\221\266", "baby", "people" },
	{ "\360\237\247\222", "child", "people" },
	{ "\360\237\221\246", "boy", "people" },
	{ "\360\237\221\247", "girl", "people" },
	{ "\360\237\247\221", "person", "people" },
	{ "\360\237\221\250", "man", "people" },
	{ "\360\237\221\251", "woman", "people" },
	{ "\360\237\247\223", "older person", "people" },
	{ "\360\237\221\264", "old man", "people" },
	{ "\360\237\221\265", "old woman", "people" },
	{ "\360\237\231\215", "frowning person", "people" },
	{ "\360\237\231\216", "pouting person", "people" },
	{ "\360\237\231\205", "no gesture", "people" },
	{ "\360\237\231\206", "ok gesture", "people" },
	{ "\360\237\222\201", "tipping hand", "people" },
	{ "\360\237\231\213", "raising hand", "people" },
	{ "\360\237\231\207", "bow", "people" },
	{ "\360\237\244\246", "facepalm", "people" },
	{ "\360\237\244\267", "shrug", "people" },
	{ "\360\237\221\256", "police", "people" },
	{ "\360\237\225\265\357\270\217", "detective", "people" },
	{ "\360\237\222\202", "guard", "people" },
	{ "\360\237\221\267", "construction", "people" },
	{ "\360\237\244\264", "prince", "people" },
	{ "\360\237\221\270", "princess", "people" },
	{ "\360\237\247\231", "mage wizard", "people" },
	{ "\360\237\247\232", "fairy", "people" },
	{ "\360\237\247\233", "vampire", "people" },
	{ "\360\237\247\234", "merperson", "people" },
	{ "\360\237\247\235", "elf", "people" },
	{ "\360\237\247\236", "genie", "people" },
	{ "\360\237\247\237", "zombie", "people" },
	{ "\360\237\217\203", "running", "people" },
	{ "\360\237\222\203", "dancer", "people" },
	{ "\360\237\225\272", "dancing man", "people" },
	{ "\360\237\221\257", "bunny dancers", "people" },
	{ "\360\237\247\230", "yoga", "people" },
	{ "\360\237\233\214", "bed sleep", "people" },
	{ "\360\237\221\252", "family", "people" },
	{ "\360\237\221\253", "couple", "people" },
	{ "\360\237\220\266", "dog", "nature" },
	{ "\360\237\220\261", "cat", "nature" },
	{ "\360\237\220\255", "mouse", "nature" },
	{ "\360\237\220\271", "hamster", "nature" },
	{ "\360\237\220\260", "rabbit bunny", "nature" },
	{ "\360\237\246\212", "fox", "nature" },
	{ "\360\237\220\273", "bear", "nature" },
	{ "\360\237\220\274", "panda", "nature" },
	{ "\360\237\220\250", "koala", "nature" },
	{ "\360\237\220\257", "tiger", "nature" },
	{ "\360\237\246\201", "lion", "nature" },
	{ "\360\237\220\256", "cow", "nature" },
	{ "\360\237\220\267", "pig", "nature" },
	{ "\360\237\220\270", "frog", "nature" },
	{ "\360\237\220\265", "monkey", "nature" },
	{ "\360\237\231\210", "see no evil", "nature" },
	{ "\360\237\231\211", "hear no evil", "nature" },
	{ "\360\237\231\212", "speak no evil", "nature" },
	{ "\360\237\220\224", "chicken", "nature" },
	{ "\360\237\220\247", "penguin linux", "nature" },
	{ "\360\237\220\246", "bird", "nature" },
	{ "\360\237\220\244", "chick", "nature" },
	{ "\360\237\246\206", "duck", "nature" },
	{ "\360\237\246\205", "eagle", "nature" },
	{ "\360\237\246\211", "owl", "nature" },
	{ "\360\237\246\207", "bat", "nature" },
	{ "\360\237\220\272", "wolf", "nature" },
	{ "\360\237\220\227", "boar", "nature" },
	{ "\360\237\220\264", "horse", "nature" },
	{ "\360\237\246\204", "unicorn", "nature" },
	{ "\360\237\220\235", "bee", "nature" },
	{ "\360\237\220\233", "bug", "nature" },
	{ "\360\237\246\213", "butterfly", "nature" },
	{ "\360\237\220\214", "snail", "nature" },
	{ "\360\237\220\236", "ladybug", "nature" },
	{ "\360\237\220\234", "ant", "nature" },
	{ "\360\237\225\267\357\270\217", "spider", "nature" },
	{ "\360\237\220\242", "turtle", "nature" },
	{ "\360\237\220\215", "snake", "nature" },
	{ "\360\237\246\216", "lizard", "nature" },
	{ "\360\237\246\226", "t-rex dinosaur", "nature" },
	{ "\360\237\220\231", "octopus", "nature" },
	{ "\360\237\246\221", "squid", "nature" },
	{ "\360\237\246\200", "crab", "nature" },
	{ "\360\237\220\240", "fish tropical", "nature" },
	{ "\360\237\220\254", "dolphin", "nature" },
	{ "\360\237\220\263", "whale", "nature" },
	{ "\360\237\246\210", "shark", "nature" },
	{ "\360\237\220\212", "crocodile", "nature" },
	{ "\360\237\220\230", "elephant", "nature" },
	{ "\360\237\246\222", "giraffe", "nature" },
	{ "\360\237\220\252", "camel", "nature" },
	{ "\360\237\220\277\357\270\217", "squirrel", "nature" },
	{ "\360\237\246\224", "hedgehog", "nature" },
	{ "\360\237\214\265", "cactus", "nature" },
	{ "\360\237\216\204", "christmas tree", "nature" },
	{ "\360\237\214\262", "evergreen tree", "nature" },
	{ "\360\237\214\263", "tree", "nature" },
	{ "\360\237\214\264", "palm tree", "nature" },
	{ "\360\237\214\261", "seedling", "nature" },
	{ "\360\237\214\277", "herb", "nature" },
	{ "\342\230\230\357\270\217", "shamrock", "nature" },
	{ "\360\237\215\200", "four leaf clover luck", "nature" },
	{ "\360\237\215\201", "maple leaf", "nature" },
	{ "\360\237\215\202", "fallen leaf", "nature" },
	{ "\360\237\215\204", "mushroom", "nature" },
	{ "\360\237\214\267", "tulip", "nature" },
	{ "\360\237\214\271", "rose", "nature" },
	{ "\360\237\245\200", "wilted flower", "nature" },
	{ "\360\237\214\272", "hibiscus", "nature" },
	{ "\360\237\214\270", "cherry blossom", "nature" },
	{ "\360\237\214\274", "blossom", "nature" },
	{ "\360\237\214\273", "sunflower", "nature" },
	{ "\360\237\214\236", "sun face", "nature" },
	{ "\360\237\214\235", "full moon face", "nature" },
	{ "\360\237\214\231", "moon crescent", "nature" },
	{ "\342\255\220", "star", "nature" },
	{ "\360\237\214\237", "glowing star", "nature" },
	{ "\342\234\250", "sparkles", "nature" },
	{ "\342\232\241", "zap lightning", "nature" },
	{ "\360\237\224\245", "fire hot", "nature" },
	{ "\360\237\214\210", "rainbow", "nature" },
	{ "\342\230\200\357\270\217", "sun", "nature" },
	{ "\342\233\205", "cloud sun", "nature" },
	{ "\342\230\201\357\270\217", "cloud", "nature" },
	{ "\360\237\214\247\357\270\217", "rain", "nature" },
	{ "\342\233\210\357\270\217", "storm", "nature" },
	{ "\342\235\204\357\270\217", "snowflake", "nature" },
	{ "\342\230\203\357\270\217", "snowman", "nature" },
	{ "\360\237\214\212", "wave water", "nature" },
	{ "\360\237\222\247", "droplet", "nature" },
	{ "\360\237\214\215", "earth globe", "nature" },
	{ "\360\237\215\217", "green apple", "food" },
	{ "\360\237\215\216", "apple", "food" },
	{ "\360\237\215\220", "pear", "food" },
	{ "\360\237\215\212", "orange tangerine", "food" },
	{ "\360\237\215\213", "lemon", "food" },
	{ "\360\237\215\214", "banana", "food" },
	{ "\360\237\215\211", "watermelon", "food" },
	{ "\360\237\215\207", "grapes", "food" },
	{ "\360\237\215\223", "strawberry", "food" },
	{ "\360\237\253\220", "blueberries", "food" },
	{ "\360\237\215\222", "cherries", "food" },
	{ "\360\237\215\221", "peach", "food" },
	{ "\360\237\245\255", "mango", "food" },
	{ "\360\237\215\215", "pineapple", "food" },
	{ "\360\237\245\245", "coconut", "food" },
	{ "\360\237\245\235", "kiwi", "food" },
	{ "\360\237\215\205", "tomato", "food" },
	{ "\360\237\245\221", "avocado", "food" },
	{ "\360\237\215\206", "eggplant", "food" },
	{ "\360\237\245\224", "potato", "food" },
	{ "\360\237\245\225", "carrot", "food" },
	{ "\360\237\214\275", "corn", "food" },
	{ "\360\237\214\266\357\270\217", "hot pepper", "food" },
	{ "\360\237\245\222", "cucumber", "food" },
	{ "\360\237\245\246", "broccoli", "food" },
	{ "\360\237\247\204", "garlic", "food" },
	{ "\360\237\247\205", "onion", "food" },
	{ "\360\237\245\234", "peanuts", "food" },
	{ "\360\237\215\236", "bread", "food" },
	{ "\360\237\245\220", "croissant", "food" },
	{ "\360\237\245\226", "baguette", "food" },
	{ "\360\237\245\250", "pretzel", "food" },
	{ "\360\237\247\200", "cheese", "food" },
	{ "\360\237\245\232", "egg", "food" },
	{ "\360\237\215\263", "cooking", "food" },
	{ "\360\237\245\223", "bacon", "food" },
	{ "\360\237\245\251", "steak meat", "food" },
	{ "\360\237\215\227", "poultry leg", "food" },
	{ "\360\237\215\226", "meat bone", "food" },
	{ "\360\237\214\255", "hot dog", "food" },
	{ "\360\237\215\224", "hamburger burger", "food" },
	{ "\360\237\215\237", "fries", "food" },
	{ "\360\237\215\225", "pizza", "food" },
	{ "\360\237\245\252", "sandwich", "food" },
	{ "\360\237\214\256", "taco", "food" },
	{ "\360\237\214\257", "burrito", "food" },
	{ "\360\237\245\227", "salad", "food" },
	{ "\360\237\215\235", "spaghetti pasta", "food" },
	{ "\360\237\215\234", "ramen noodles", "food" },
	{ "\360\237\215\262", "stew", "food" },
	{ "\360\237\215\233", "curry", "food" },
	{ "\360\237\215\243", "sushi", "food" },
	{ "\360\237\215\261", "bento", "food" },
	{ "\360\237\245\237", "dumpling", "food" },
	{ "\360\237\215\244", "shrimp", "food" },
	{ "\360\237\215\231", "rice ball", "food" },
	{ "\360\237\215\232", "rice", "food" },
	{ "\360\237\215\246", "ice cream", "food" },
	{ "\360\237\215\251", "doughnut donut", "food" },
	{ "\360\237\215\252", "cookie", "food" },
	{ "\360\237\216\202", "birthday cake", "food" },
	{ "\360\237\215\260", "cake", "food" },
	{ "\360\237\247\201", "cupcake", "food" },
	{ "\360\237\215\253", "chocolate", "food" },
	{ "\360\237\215\254", "candy", "food" },
	{ "\360\237\215\255", "lollipop", "food" },
	{ "\360\237\215\257", "honey", "food" },
	{ "\360\237\215\274", "baby bottle", "food" },
	{ "\360\237\245\233", "milk", "food" },
	{ "\342\230\225", "coffee", "food" },
	{ "\360\237\215\265", "tea", "food" },
	{ "\360\237\215\266", "sake", "food" },
	{ "\360\237\215\276", "champagne", "food" },
	{ "\360\237\215\267", "wine", "food" },
	{ "\360\237\215\270", "cocktail", "food" },
	{ "\360\237\215\271", "tropical drink", "food" },
	{ "\360\237\215\272", "beer", "food" },
	{ "\360\237\215\273", "cheers beers", "food" },
	{ "\360\237\245\202", "toast glasses", "food" },
	{ "\360\237\245\203", "whisky", "food" },
	{ "\360\237\247\203", "juice", "food" },
	{ "\360\237\247\211", "mate", "food" },
	{ "\360\237\247\212", "ice", "food" },
	{ "\342\232\275", "soccer football", "activity" },
	{ "\360\237\217\200", "basketball", "activity" },
	{ "\360\237\217\210", "american football", "activity" },
	{ "\342\232\276", "baseball", "activity" },
	{ "\360\237\216\276", "tennis", "activity" },
	{ "\360\237\217\220", "volleyball", "activity" },
	{ "\360\237\217\211", "rugby", "activity" },
	{ "\360\237\216\261", "billiards 8ball", "activity" },
	{ "\360\237\217\223", "ping pong", "activity" },
	{ "\360\237\217\270", "badminton", "activity" },
	{ "\360\237\217\222", "hockey", "activity" },
	{ "\360\237\245\205", "goal", "activity" },
	{ "\342\233\263", "golf", "activity" },
	{ "\360\237\217\271", "bow arrow", "activity" },
	{ "\360\237\216\243", "fishing", "activity" },
	{ "\360\237\245\212", "boxing", "activity" },
	{ "\360\237\245\213", "martial arts", "activity" },
	{ "\342\233\270\357\270\217", "ice skate", "activity" },
	{ "\360\237\216\277", "ski", "activity" },
	{ "\360\237\233\267", "sled", "activity" },
	{ "\360\237\217\202", "snowboard", "activity" },
	{ "\360\237\217\213\357\270\217", "weight lifting", "activity" },
	{ "\360\237\244\270", "cartwheel", "activity" },
	{ "\342\233\271\357\270\217", "ball", "activity" },
	{ "\360\237\244\272", "fencing", "activity" },
	{ "\360\237\217\207", "horse racing", "activity" },
	{ "\360\237\217\212", "swimming", "activity" },
	{ "\360\237\217\204", "surfing", "activity" },
	{ "\360\237\232\264", "biking", "activity" },
	{ "\360\237\217\206", "trophy", "activity" },
	{ "\360\237\245\207", "gold medal first", "activity" },
	{ "\360\237\245\210", "silver medal", "activity" },
	{ "\360\237\245\211", "bronze medal", "activity" },
	{ "\360\237\217\205", "medal", "activity" },
	{ "\360\237\216\226\357\270\217", "military medal", "activity" },
	{ "\360\237\216\227\357\270\217", "ribbon", "activity" },
	{ "\360\237\216\253", "ticket", "activity" },
	{ "\360\237\216\237\357\270\217", "admission", "activity" },
	{ "\360\237\216\252", "circus", "activity" },
	{ "\360\237\216\255", "theater", "activity" },
	{ "\360\237\216\250", "art palette", "activity" },
	{ "\360\237\216\254", "clapper movie", "activity" },
	{ "\360\237\216\244", "microphone", "activity" },
	{ "\360\237\216\247", "headphones", "activity" },
	{ "\360\237\216\274", "score music", "activity" },
	{ "\360\237\216\271", "piano", "activity" },
	{ "\360\237\245\201", "drum", "activity" },
	{ "\360\237\216\267", "saxophone", "activity" },
	{ "\360\237\216\272", "trumpet", "activity" },
	{ "\360\237\216\270", "guitar", "activity" },
	{ "\360\237\216\273", "violin", "activity" },
	{ "\360\237\216\262", "dice game", "activity" },
	{ "\342\231\237\357\270\217", "chess pawn", "activity" },
	{ "\360\237\216\257", "dart bullseye", "activity" },
	{ "\360\237\216\263", "bowling", "activity" },
	{ "\360\237\216\256", "video game", "activity" },
	{ "\360\237\225\271\357\270\217", "joystick", "activity" },
	{ "\360\237\247\251", "puzzle", "activity" },
	{ "\360\237\216\211", "tada party", "activity" },
	{ "\360\237\216\212", "confetti", "activity" },
	{ "\360\237\216\210", "balloon", "activity" },
	{ "\360\237\216\201", "gift present", "activity" },
	{ "\360\237\216\200", "ribbon bow", "activity" },
	{ "\360\237\216\203", "jack o lantern halloween", "activity" },
	{ "\360\237\216\206", "fireworks", "activity" },
	{ "\360\237\216\207", "sparkler", "activity" },
	{ "\360\237\247\250", "firecracker", "activity" },
	{ "\360\237\232\227", "car", "travel" },
	{ "\360\237\232\225", "taxi", "travel" },
	{ "\360\237\232\231", "suv", "travel" },
	{ "\360\237\232\214", "bus", "travel" },
	{ "\360\237\232\216", "trolleybus", "travel" },
	{ "\360\237\217\216\357\270\217", "race car", "travel" },
	{ "\360\237\232\223", "police car", "travel" },
	{ "\360\237\232\221", "ambulance", "travel" },
	{ "\360\237\232\222", "fire engine", "travel" },
	{ "\360\237\232\220", "minibus", "travel" },
	{ "\360\237\232\232", "truck", "travel" },
	{ "\360\237\232\234", "tractor", "travel" },
	{ "\360\237\233\264", "scooter", "travel" },
	{ "\360\237\232\262", "bicycle bike", "travel" },
	{ "\360\237\233\265", "motor scooter", "travel" },
	{ "\360\237\217\215\357\270\217", "motorcycle", "travel" },
	{ "\360\237\232\250", "siren", "travel" },
	{ "\360\237\232\224", "police", "travel" },
	{ "\360\237\232\215", "bus front", "travel" },
	{ "\360\237\232\230", "car front", "travel" },
	{ "\360\237\232\226", "taxi front", "travel" },
	{ "\360\237\232\241", "tramway", "travel" },
	{ "\360\237\232\240", "cable car", "travel" },
	{ "\360\237\232\237", "railway", "travel" },
	{ "\360\237\232\203", "railway car", "travel" },
	{ "\360\237\232\213", "tram", "travel" },
	{ "\360\237\232\236", "mountain railway", "travel" },
	{ "\360\237\232\235", "monorail", "travel" },
	{ "\360\237\232\204", "high speed train", "travel" },
	{ "\360\237\232\205", "bullet train", "travel" },
	{ "\360\237\232\210", "light rail", "travel" },
	{ "\360\237\232\202", "locomotive", "travel" },
	{ "\360\237\232\206", "train", "travel" },
	{ "\360\237\232\207", "metro", "travel" },
	{ "\360\237\232\212", "tram", "travel" },
	{ "\360\237\232\211", "station", "travel" },
	{ "\342\234\210\357\270\217", "airplane", "travel" },
	{ "\360\237\233\253", "departure", "travel" },
	{ "\360\237\233\254", "arrival", "travel" },
	{ "\360\237\233\251\357\270\217", "small plane", "travel" },
	{ "\360\237\222\272", "seat", "travel" },
	{ "\360\237\233\260\357\270\217", "satellite", "travel" },
	{ "\360\237\232\200", "rocket launch", "travel" },
	{ "\360\237\233\270", "ufo", "travel" },
	{ "\360\237\232\201", "helicopter", "travel" },
	{ "\360\237\233\266", "canoe", "travel" },
	{ "\342\233\265", "sailboat", "travel" },
	{ "\360\237\232\244", "speedboat", "travel" },
	{ "\360\237\233\263\357\270\217", "ship", "travel" },
	{ "\342\233\264\357\270\217", "ferry", "travel" },
	{ "\360\237\232\242", "ship", "travel" },
	{ "\342\232\223", "anchor", "travel" },
	{ "\342\233\275", "fuel", "travel" },
	{ "\360\237\232\247", "construction", "travel" },
	{ "\360\237\232\246", "traffic light", "travel" },
	{ "\360\237\227\272\357\270\217", "map", "travel" },
	{ "\360\237\227\277", "moai", "travel" },
	{ "\360\237\227\275", "statue of liberty", "travel" },
	{ "\360\237\227\274", "tower", "travel" },
	{ "\360\237\217\260", "castle", "travel" },
	{ "\360\237\217\257", "japanese castle", "travel" },
	{ "\360\237\217\237\357\270\217", "stadium", "travel" },
	{ "\360\237\216\241", "ferris wheel", "travel" },
	{ "\360\237\216\242", "roller coaster", "travel" },
	{ "\360\237\216\240", "carousel", "travel" },
	{ "\342\233\262", "fountain", "travel" },
	{ "\342\233\261\357\270\217", "umbrella beach", "travel" },
	{ "\360\237\217\226\357\270\217", "beach", "travel" },
	{ "\360\237\217\235\357\270\217", "island", "travel" },
	{ "\360\237\217\234\357\270\217", "desert", "travel" },
	{ "\360\237\214\213", "volcano", "travel" },
	{ "\342\233\260\357\270\217", "mountain", "travel" },
	{ "\360\237\217\224\357\270\217", "snow mountain", "travel" },
	{ "\360\237\227\273", "fuji", "travel" },
	{ "\360\237\217\225\357\270\217", "camping", "travel" },
	{ "\342\233\272", "tent", "travel" },
	{ "\360\237\217\240", "house home", "travel" },
	{ "\360\237\217\241", "garden house", "travel" },
	{ "\360\237\217\242", "office", "travel" },
	{ "\360\237\217\245", "hospital", "travel" },
	{ "\360\237\217\246", "bank", "travel" },
	{ "\360\237\217\250", "hotel", "travel" },
	{ "\360\237\217\252", "store", "travel" },
	{ "\360\237\217\253", "school", "travel" },
	{ "\342\233\252", "church", "travel" },
	{ "\360\237\225\214", "mosque", "travel" },
	{ "\360\237\214\203", "night city", "travel" },
	{ "\360\237\214\206", "cityscape", "travel" },
	{ "\360\237\214\205", "sunrise", "travel" },
	{ "\360\237\214\204", "mountain sunrise", "travel" },
	{ "\360\237\214\211", "bridge night", "travel" },
	{ "\342\214\232", "watch", "objects" },
	{ "\360\237\223\261", "phone mobile", "objects" },
	{ "\360\237\222\273", "laptop computer", "objects" },
	{ "\342\214\250\357\270\217", "keyboard", "objects" },
	{ "\360\237\226\245\357\270\217", "desktop", "objects" },
	{ "\360\237\226\250\357\270\217", "printer", "objects" },
	{ "\360\237\226\261\357\270\217", "mouse", "objects" },
	{ "\360\237\222\275", "disk", "objects" },
	{ "\360\237\222\276", "floppy save", "objects" },
	{ "\360\237\222\277", "cd", "objects" },
	{ "\360\237\223\200", "dvd", "objects" },
	{ "\360\237\223\267", "camera", "objects" },
	{ "\360\237\223\270", "camera flash", "objects" },
	{ "\360\237\223\271", "video camera", "objects" },
	{ "\360\237\216\245", "movie camera", "objects" },
	{ "\360\237\223\236", "telephone", "objects" },
	{ "\342\230\216\357\270\217", "phone", "objects" },
	{ "\360\237\223\272", "tv", "objects" },
	{ "\360\237\223\273", "radio", "objects" },
	{ "\360\237\216\231\357\270\217", "studio microphone", "objects" },
	{ "\342\217\260", "alarm clock", "objects" },
	{ "\342\217\263", "hourglass", "objects" },
	{ "\360\237\223\241", "satellite antenna", "objects" },
	{ "\360\237\224\213", "battery", "objects" },
	{ "\360\237\224\214", "plug", "objects" },
	{ "\360\237\222\241", "bulb idea", "objects" },
	{ "\360\237\224\246", "flashlight", "objects" },
	{ "\360\237\225\257\357\270\217", "candle", "objects" },
	{ "\360\237\222\270", "money wings", "objects" },
	{ "\360\237\222\265", "dollar", "objects" },
	{ "\360\237\222\266", "euro", "objects" },
	{ "\360\237\222\260", "money bag", "objects" },
	{ "\360\237\222\263", "credit card", "objects" },
	{ "\360\237\222\216", "gem diamond", "objects" },
	{ "\342\232\226\357\270\217", "scale", "objects" },
	{ "\360\237\224\247", "wrench", "objects" },
	{ "\360\237\224\250", "hammer", "objects" },
	{ "\342\232\222\357\270\217", "tools", "objects" },
	{ "\360\237\233\240\357\270\217", "hammer wrench", "objects" },
	{ "\342\233\217\357\270\217", "pick", "objects" },
	{ "\360\237\224\251", "nut bolt", "objects" },
	{ "\342\232\231\357\270\217", "gear settings", "objects" },
	{ "\360\237\247\262", "magnet", "objects" },
	{ "\360\237\224\253", "water pistol", "objects" },
	{ "\360\237\222\243", "bomb", "objects" },
	{ "\360\237\224\252", "knife", "objects" },
	{ "\360\237\227\241\357\270\217", "dagger", "objects" },
	{ "\342\232\224\357\270\217", "swords", "objects" },
	{ "\360\237\233\241\357\270\217", "shield", "objects" },
	{ "\360\237\224\256", "crystal ball", "objects" },
	{ "\360\237\247\277", "nazar", "objects" },
	{ "\360\237\222\210", "barber", "objects" },
	{ "\342\232\227\357\270\217", "alembic", "objects" },
	{ "\360\237\224\255", "telescope", "objects" },
	{ "\360\237\224\254", "microscope", "objects" },
	{ "\360\237\222\212", "pill", "objects" },
	{ "\360\237\222\211", "syringe", "objects" },
	{ "\360\237\247\254", "dna", "objects" },
	{ "\360\237\246\240", "microbe virus", "objects" },
	{ "\360\237\247\252", "test tube", "objects" },
	{ "\360\237\214\241\357\270\217", "thermometer", "objects" },
	{ "\360\237\247\271", "broom", "objects" },
	{ "\360\237\247\272", "basket", "objects" },
	{ "\360\237\247\273", "toilet paper", "objects" },
	{ "\360\237\232\275", "toilet", "objects" },
	{ "\360\237\233\201", "bathtub", "objects" },
	{ "\360\237\224\221", "key", "objects" },
	{ "\360\237\227\235\357\270\217", "old key", "objects" },
	{ "\360\237\232\252", "door", "objects" },
	{ "\360\237\233\213\357\270\217", "couch", "objects" },
	{ "\360\237\233\217\357\270\217", "bed", "objects" },
	{ "\360\237\247\270", "teddy bear", "objects" },
	{ "\360\237\226\274\357\270\217", "picture frame", "objects" },
	{ "\360\237\233\215\357\270\217", "shopping bags", "objects" },
	{ "\360\237\233\222", "cart", "objects" },
	{ "\360\237\216\210", "balloon", "objects" },
	{ "\342\234\211\357\270\217", "envelope mail", "objects" },
	{ "\360\237\223\247", "email", "objects" },
	{ "\360\237\223\246", "package", "objects" },
	{ "\360\237\223\253", "mailbox", "objects" },
	{ "\360\237\223\235", "memo note", "objects" },
	{ "\360\237\223\204", "page", "objects" },
	{ "\360\237\223\205", "calendar", "objects" },
	{ "\360\237\223\206", "calendar", "objects" },
	{ "\360\237\223\210", "chart up", "objects" },
	{ "\360\237\223\211", "chart down", "objects" },
	{ "\360\237\223\212", "bar chart", "objects" },
	{ "\360\237\223\213", "clipboard", "objects" },
	{ "\360\237\223\214", "pushpin", "objects" },
	{ "\360\237\223\215", "pin location", "objects" },
	{ "\360\237\223\216", "paperclip attach", "objects" },
	{ "\342\234\202\357\270\217", "scissors", "objects" },
	{ "\360\237\227\221\357\270\217", "trash", "objects" },
	{ "\360\237\224\222", "lock", "objects" },
	{ "\360\237\224\223", "unlock", "objects" },
	{ "\360\237\224\220", "lock key", "objects" },
	{ "\360\237\223\232", "books", "objects" },
	{ "\360\237\223\226", "book open", "objects" },
	{ "\360\237\224\227", "link", "objects" },
	{ "\342\234\217\357\270\217", "pencil", "objects" },
	{ "\360\237\226\212\357\270\217", "pen", "objects" },
	{ "\360\237\224\215", "search magnifier", "objects" },
	{ "\360\237\224\216", "search", "objects" },
	{ "\342\234\205", "check done yes", "symbols" },
	{ "\342\230\221\357\270\217", "ballot check", "symbols" },
	{ "\342\234\224\357\270\217", "check mark", "symbols" },
	{ "\342\235\214", "x cross no", "symbols" },
	{ "\342\235\216", "cross mark button", "symbols" },
	{ "\342\236\225", "plus", "symbols" },
	{ "\342\236\226", "minus", "symbols" },
	{ "\342\236\227", "divide", "symbols" },
	{ "\342\234\226\357\270\217", "multiply", "symbols" },
	{ "\342\231\276\357\270\217", "infinity", "symbols" },
	{ "\342\235\223", "question", "symbols" },
	{ "\342\235\224", "white question", "symbols" },
	{ "\342\235\227", "exclamation", "symbols" },
	{ "\342\235\225", "white exclamation", "symbols" },
	{ "\342\200\274\357\270\217", "double exclamation", "symbols" },
	{ "\342\201\211\357\270\217", "interrobang", "symbols" },
	{ "\342\232\240\357\270\217", "warning", "symbols" },
	{ "\360\237\232\253", "prohibited", "symbols" },
	{ "\342\233\224", "no entry", "symbols" },
	{ "\360\237\223\233", "name badge", "symbols" },
	{ "\360\237\224\236", "eighteen", "symbols" },
	{ "\360\237\223\265", "no phones", "symbols" },
	{ "\360\237\232\255", "no smoking", "symbols" },
	{ "\342\231\273\357\270\217", "recycle", "symbols" },
	{ "\360\237\224\260", "beginner", "symbols" },
	{ "\360\237\222\240", "diamond dot", "symbols" },
	{ "\360\237\214\200", "cyclone", "symbols" },
	{ "\360\237\224\264", "red circle", "symbols" },
	{ "\360\237\237\240", "orange circle", "symbols" },
	{ "\360\237\237\241", "yellow circle", "symbols" },
	{ "\360\237\237\242", "green circle", "symbols" },
	{ "\360\237\224\265", "blue circle", "symbols" },
	{ "\360\237\237\243", "purple circle", "symbols" },
	{ "\342\232\253", "black circle", "symbols" },
	{ "\342\232\252", "white circle", "symbols" },
	{ "\360\237\237\245", "red square", "symbols" },
	{ "\360\237\237\251", "green square", "symbols" },
	{ "\360\237\237\246", "blue square", "symbols" },
	{ "\342\254\233", "black square", "symbols" },
	{ "\342\254\234", "white square", "symbols" },
	{ "\360\237\224\266", "orange diamond", "symbols" },
	{ "\360\237\224\267", "blue diamond", "symbols" },
	{ "\360\237\224\272", "red triangle", "symbols" },
	{ "\360\237\224\273", "red triangle down", "symbols" },
	{ "\342\236\241\357\270\217", "right arrow", "symbols" },
	{ "\342\254\205\357\270\217", "left arrow", "symbols" },
	{ "\342\254\206\357\270\217", "up arrow", "symbols" },
	{ "\342\254\207\357\270\217", "down arrow", "symbols" },
	{ "\342\206\227\357\270\217", "up right", "symbols" },
	{ "\342\206\230\357\270\217", "down right", "symbols" },
	{ "\342\206\231\357\270\217", "down left", "symbols" },
	{ "\342\206\226\357\270\217", "up left", "symbols" },
	{ "\342\206\225\357\270\217", "up down", "symbols" },
	{ "\342\206\224\357\270\217", "left right", "symbols" },
	{ "\360\237\224\204", "counterclockwise refresh", "symbols" },
	{ "\360\237\224\203", "clockwise", "symbols" },
	{ "\360\237\224\231", "back", "symbols" },
	{ "\360\237\224\232", "end", "symbols" },
	{ "\360\237\224\233", "on", "symbols" },
	{ "\360\237\224\234", "soon", "symbols" },
	{ "\360\237\224\235", "top", "symbols" },
	{ "\360\237\206\227", "ok button", "symbols" },
	{ "\360\237\206\222", "cool button", "symbols" },
	{ "\360\237\206\225", "new", "symbols" },
	{ "\360\237\206\223", "free", "symbols" },
	{ "\360\237\206\231", "up", "symbols" },
	{ "\360\237\206\230", "sos", "symbols" },
	{ "\360\237\224\242", "numbers", "symbols" },
	{ "\360\237\224\244", "abc", "symbols" },
	{ "#\357\270\217\342\203\243", "hash", "symbols" },
	{ "*\357\270\217\342\203\243", "asterisk", "symbols" },
	{ "0\357\270\217\342\203\243", "zero", "symbols" },
	{ "1\357\270\217\342\203\243", "one", "symbols" },
	{ "2\357\270\217\342\203\243", "two", "symbols" },
	{ "3\357\270\217\342\203\243", "three", "symbols" },
	{ "4\357\270\217\342\203\243", "four", "symbols" },
	{ "5\357\270\217\342\203\243", "five", "symbols" },
	{ "6\357\270\217\342\203\243", "six", "symbols" },
	{ "7\357\270\217\342\203\243", "seven", "symbols" },
	{ "8\357\270\217\342\203\243", "eight", "symbols" },
	{ "9\357\270\217\342\203\243", "nine", "symbols" },
	{ "\360\237\224\237", "ten", "symbols" },
	{ "\302\251\357\270\217", "copyright", "symbols" },
	{ "\302\256\357\270\217", "registered", "symbols" },
	{ "\342\204\242\357\270\217", "trademark", "symbols" },
	{ "\342\204\271\357\270\217", "information", "symbols" },
	{ "\360\237\224\224", "bell", "symbols" },
	{ "\360\237\224\225", "no bell", "symbols" },
	{ "\360\237\223\242", "loudspeaker", "symbols" },
	{ "\360\237\223\243", "megaphone", "symbols" },
	{ "\360\237\216\265", "music note", "symbols" },
	{ "\360\237\216\266", "notes", "symbols" },
	{ "\360\237\222\262", "dollar sign", "symbols" },
	{ "\342\234\263\357\270\217", "eight spoked", "symbols" },
	{ "\342\235\207\357\270\217", "sparkle", "symbols" },
	{ "\343\200\260\357\270\217", "wavy dash", "symbols" },
	{ "\342\236\260", "curly loop", "symbols" },
	{ "\360\237\217\201", "checkered flag finish", "symbols" },
	{ "\360\237\232\251", "red flag", "symbols" },
	{ "\360\237\217\263\357\270\217", "white flag", "symbols" },
	{ "\360\237\217\264", "black flag", "symbols" },
	{ "\360\237\217\263\357\270\217\342\200\215\360\237\214\210", "rainbow flag", "symbols" },
	{ "\360\237\217\264\342\200\215\342\230\240\357\270\217", "pirate flag", "symbols" },
};

const char *QUICK[] = { "\360\237\221\215", "\360\237\221\216", "\360\237\230\202", "\342\235\244\357\270\217",
                        "\360\237\216\211", "\360\237\230\256", "\360\237\230\242", "\360\237\231\217" };

// Translated name (tooltip) and search keywords of one emoji.
struct EmojiText { QString name; QString keywords; };

QString emojiLanguage;

// :/bluechat/emoji/<language>.txt, one "emoji<TAB>name<TAB>keywords" per line.
// Empty for English and languages without a file: EMOJI[] is used then.
const QHash<QString, EmojiText> &emojiTexts()
{
	static QString loaded;
	static QHash<QString, EmojiText> texts;
	if (loaded == emojiLanguage) return texts;
	loaded = emojiLanguage;
	texts.clear();
	// "de_DE" falls back to "de", like the translations.
	for (const QString &code : QStringList{loaded, loaded.section('_', 0, 0)})
	{
		QFile f(":/bluechat/emoji/" + code + ".txt");
		if (code.isEmpty() || !f.open(QIODevice::ReadOnly)) continue;
		for (const QString &line : QString::fromUtf8(f.readAll()).split('\n'))
		{
			const QStringList c = line.split('\t');
			if (c.size() == 3) texts.insert(c.at(0), EmojiText{c.at(1), c.at(2).toLower()});
		}
		break;
	}
	return texts;
}

} // namespace

void EmojiStickerPicker::setLanguage(const QString &languageCode)
{
	emojiLanguage = languageCode;
}

EmojiStickerPicker::EmojiStickerPicker(QWidget *parent, bool emoji, bool stickers)
    : QDialog(parent), ui(new Ui::EmojiStickerPicker)
{
	ui->setupUi(this);
	setAttribute(Qt::WA_DeleteOnClose);

	// Category bar (buttons defined in the .ui, the emoji glyph is their text)
	struct Cat { QToolButton *button; const char *id; QString title; };
	const QList<Cat> cats = {
		{ ui->recentButton,   "recent",   tr("Recently used") },
		{ ui->smileysButton,  "smileys",  tr("Smileys & Emotion") },
		{ ui->peopleButton,   "people",   tr("People & Body") },
		{ ui->natureButton,   "nature",   tr("Animals & Nature") },
		{ ui->foodButton,     "food",     tr("Food & Drink") },
		{ ui->activityButton, "activity", tr("Activities") },
		{ ui->travelButton,   "travel",   tr("Travel & Places") },
		{ ui->objectsButton,  "objects",  tr("Objects") },
		{ ui->symbolsButton,  "symbols",  tr("Symbols") },
		{ ui->stickersButton, "stickers", tr("Stickers") }
	};
	QButtonGroup *group = new QButtonGroup(this);
	group->setExclusive(true);
	for (const Cat &c : cats)
	{
		c.button->setFont(emojiFont(1.3));
		c.button->setToolTip(c.title);
		c.button->setProperty("category", QString::fromLatin1(c.id));
		c.button->setProperty("title", c.title);
		group->addButton(c.button);
		const QString id = QString::fromLatin1(c.id);
		connect(c.button, &QToolButton::clicked, this, [this, id]() { showCategory(id); });
	}
	ui->stickersButton->setVisible(stickers);
	for (const Cat &c : cats)
		if (c.button != ui->stickersButton) c.button->setVisible(emoji);

	// Emoji size follows the font size (about 2.4 lines), at least 28 px.
	const int side = qMax(28, int(QFontMetricsF(font()).height() * 2.4));
	ui->emojiList->setIconSize(QSize(side, side));
	ui->emojiList->setGridSize(QSize(side + 10, side + 10));
	connect(ui->emojiList, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { choose(it->data(Qt::UserRole).toString()); });
	connect(ui->searchEdit, &QLineEdit::textChanged, this, &EmojiStickerPicker::search);

	// Quick reactions
	for (const char *q : QUICK)
	{
		QToolButton *b = new QToolButton(ui->quickFrame);
		const QString e = QString::fromUtf8(q);
		b->setText(e);
		b->setFont(emojiFont(1.5));
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, [this, e]() { choose(e); });
		ui->quickLayout->addWidget(b);
	}

	// Stickers: built in pack + one pack per sub folder of the sticker folder
	ui->packCombo->addItem(tr("BlueChat"), QStringLiteral(":/bluechat/stickers"));
	const QString dir = BlueChatSettings::stickersDir();
	if (!QDir(dir).entryList(QStringList() << "*.png" << "*.svg" << "*.webp" << "*.gif" << "*.jpg", QDir::Files).isEmpty())
		ui->packCombo->addItem(tr("My stickers"), dir);
	for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
		ui->packCombo->addItem(fi.fileName(), fi.absoluteFilePath());
	connect(ui->packCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &EmojiStickerPicker::loadPack);
	connect(ui->openFolderButton, &QToolButton::clicked, this, []() {
		QDesktopServices::openUrl(QUrl::fromLocalFile(BlueChatSettings::stickersDir()));
	});
	connect(ui->stickerList, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
		emit stickerSelected(it->data(Qt::UserRole).toString(), it->toolTip());
		close();
	});
	if (stickers) loadPack(0);

	if (!emoji) { ui->stickersButton->setChecked(true); showCategory("stickers"); }
	else if (!BlueChatSettings::recentEmoji().isEmpty()) { ui->recentButton->setChecked(true); showCategory("recent"); }
	else { ui->smileysButton->setChecked(true); showCategory("smileys"); }
	ui->searchEdit->setFocus();
}

EmojiStickerPicker::~EmojiStickerPicker()
{
	delete ui;
}

QIcon EmojiStickerPicker::emojiIcon(const QString &emoji) const
{
	const QSize size = ui->emojiList->iconSize();
	const qreal dpr = devicePixelRatioF();
	QPixmap pm(QSize(int(size.width() * dpr), int(size.height() * dpr)));
	pm.setDevicePixelRatio(dpr);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::TextAntialiasing);
	QFont f = emojiFont(1.0);
	f.setPixelSize(int(size.height() * 0.82));
	p.setFont(f);
	p.drawText(QRect(QPoint(0, 0), size), Qt::AlignCenter, emoji);
	p.end();
	return QIcon(pm);
}

QFont EmojiStickerPicker::emojiFont(qreal scale) const
{
	QFont f = font();
#if QT_VERSION >= QT_VERSION_CHECK(5, 13, 0)
	f.setFamilies(QStringList() << "Segoe UI Emoji" << "Noto Color Emoji" << "Apple Color Emoji" << f.family());
#else
	f.setFamily("Segoe UI Emoji");
#endif
	f.setPointSizeF(f.pointSizeF() * scale);
	return f;
}

void EmojiStickerPicker::fillList(const QStringList &emoji)
{
	ui->emojiList->clear();
	for (const QString &e : emoji)
	{
		// Drawn into an icon: style sheets can't shrink it and every emoji gets the same size.
		QListWidgetItem *it = new QListWidgetItem(emojiIcon(e), QString(), ui->emojiList);
		it->setData(Qt::UserRole, e);
		for (const EmojiEntry &x : EMOJI)
			if (e == QString::fromUtf8(x.emoji)) { it->setToolTip(QString::fromLatin1(x.name)); break; }
		const QString name = emojiTexts().value(e).name;
		if (!name.isEmpty()) it->setToolTip(name);
	}
}

void EmojiStickerPicker::showCategory(const QString &category)
{
	mCategory = category;
	if (category == "stickers")
	{
		ui->pages->setCurrentWidget(ui->stickerPage);
		return;
	}
	ui->pages->setCurrentWidget(ui->emojiPage);
	if (!ui->searchEdit->text().isEmpty())
	{
		ui->searchEdit->blockSignals(true);
		ui->searchEdit->clear();
		ui->searchEdit->blockSignals(false);
	}
	QStringList list;
	if (category == "recent")
	{
		list = BlueChatSettings::recentEmoji();
		ui->categoryLabel->setText(list.isEmpty() ? tr("Recently used (nothing yet)") : tr("Recently used"));
	}
	else
	{
		for (const EmojiEntry &e : EMOJI)
			if (category == QLatin1String(e.category)) list << QString::fromUtf8(e.emoji);
		for (QToolButton *b : findChildren<QToolButton*>())
			if (b->property("category").toString() == category) ui->categoryLabel->setText(b->property("title").toString());
	}
	fillList(list);
}

void EmojiStickerPicker::search(const QString &text)
{
	const QString q = text.trimmed().toLower();
	if (q.isEmpty()) { showCategory(mCategory == "stickers" ? QString("smileys") : mCategory); return; }
	QStringList list;
	// The translated keywords, and always the English ones.
	const QHash<QString, EmojiText> &texts = emojiTexts();
	for (const EmojiEntry &e : EMOJI)
	{
		const QString emoji = QString::fromUtf8(e.emoji);
		if (QString::fromLatin1(e.name).contains(q) || texts.value(emoji).keywords.contains(q)) list << emoji;
	}
	ui->categoryLabel->setText(list.isEmpty() ? tr("No emoji found") : tr("Search results"));
	fillList(list);
}

void EmojiStickerPicker::choose(const QString &emoji)
{
	BlueChatSettings::addRecentEmoji(emoji);
	emit emojiSelected(emoji);
	close();
}

void EmojiStickerPicker::loadPack(int index)
{
	ui->stickerList->clear();
	const QString dir = ui->packCombo->itemData(index).toString();
	if (dir.isEmpty()) return;
	QDirIterator it(dir, QStringList() << "*.png" << "*.svg" << "*.webp" << "*.gif" << "*.jpg", QDir::Files);
	QStringList files;
	while (it.hasNext()) files << it.next();
	files.sort();
	for (const QString &f : files)
	{
		QImageReader reader(f);
		if (f.endsWith(".svg", Qt::CaseInsensitive)) reader.setScaledSize(QSize(64, 64));
		const QImage img = reader.read();
		if (img.isNull()) continue;
		QListWidgetItem *item = new QListWidgetItem(QIcon(QPixmap::fromImage(
		        img.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation))), QString(), ui->stickerList);
		item->setData(Qt::UserRole, f);
		item->setToolTip(QFileInfo(f).completeBaseName());
	}
}

void EmojiStickerPicker::popup(const QPoint &globalPos)
{
	setWindowFlags(Qt::Popup);
	// 8 emoji per row, like the Windows panel
	const int cell = ui->emojiList->gridSize().width();
	resize(qMax(380, cell * 8 + 40), qMax(440, cell * 7 + 160));
	QPoint p(globalPos.x(), globalPos.y() - height() - 4);
	if (QScreen *s = QGuiApplication::screenAt(globalPos))
	{
		const QRect r = s->availableGeometry();
		if (p.y() < r.top()) p.setY(globalPos.y() + 24);
		if (p.x() + width() > r.right()) p.setX(r.right() - width());
	}
	move(p);
	show();
}
