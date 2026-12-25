/*******************************************************************************
 * BlueChatPlugin.cpp                                                          *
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

#include "BlueChatPlugin.h"

#include <cstdlib>

#include <QApplication>
#include <QIcon>
#include <QMessageBox>
#include <QStringList>
#include <QTranslator>

#include "gxs/rsgixs.h"
#include <retroshare/rsversion.h>
#include "bluechat_version.h"   // generated from bluechat_version.h.in

#include "gui/BlueChatMainPage.h"
#include "gui/BlueChatNotify.h"
#include "gui/EmojiStickerPicker.h"
#include "services/p3BlueChat.h"
#include "services/rsBlueChatItems.h"

extern "C" {
	// Required by the RetroShare plugin system. Keep the C linkage and
	// always return an RsPlugin*.
	void *RETROSHARE_PLUGIN_provide()
	{
		static BlueChatPlugin *p = new BlueChatPlugin();
		return (void*)p;
	}

	// Plugins are loaded automatically when built against the same revision.
	uint32_t RETROSHARE_PLUGIN_revision = abs(atoi(RS_EXTRA_VERSION));
	uint32_t RETROSHARE_PLUGIN_api = RS_PLUGIN_API_VERSION;
}

BlueChatPlugin::BlueChatPlugin()
{
	mNotify = new BlueChatNotify();
}

BlueChatPlugin::~BlueChatPlugin()
{
	delete mIcon;
	// mNotify and the service are intentionally not deleted: RetroShare keeps
	// a pointer to the service until RetroShare stops.
}

void BlueChatPlugin::getPluginVersion(int &major, int &minor, int &build, int &svn_rev) const
{
	// BlueChat's own version (bluechat_version.h.in); svn_rev is the first
	// 7 hex digits of the git commit. RETROSHARE_PLUGIN_revision above stays
	// the RetroShare one: it is the load compatibility check.
	major = BLUECHAT_VERSION_MAJOR;
	minor = BLUECHAT_VERSION_MINOR;
	build = BLUECHAT_VERSION_BUILD;
	svn_rev = BLUECHAT_GIT_REV_NUM;
}

void BlueChatPlugin::setPlugInHandler(RsPluginHandler *pgHandler)
{
	mHandler = pgHandler;
}

void BlueChatPlugin::setInterfaces(RsPlugInInterfaces &interfaces)
{
	mGixs = interfaces.mGxsIdService;   // RsGxsIdExchange is an RsGixs: signatures and sealing
	if (mService) mService->setGixs(mGixs);
}

void BlueChatPlugin::ensureService() const
{
	if (mService) return;
	mService = new p3BlueChat(mHandler);
	rsBlueChat = mService;
	mService->setNotifyClient(mNotify);
	if (mGixs) mService->setGixs(mGixs);
}

p3Service *BlueChatPlugin::p3_service() const
{
	ensureService();
	return mService;
}

p3Config *BlueChatPlugin::p3_config() const
{
	ensureService();
	return mService;
}

uint16_t BlueChatPlugin::rs_service_id() const
{
	return RS_SERVICE_TYPE_BLUECHAT_PLUGIN;
}

void BlueChatPlugin::stop()
{
	if (mService) mService->shutdown();
}

MainPage *BlueChatPlugin::qt_page() const
{
	if (!mPage)
	{
		ensureService();
		Q_INIT_RESOURCE(BlueChat_images);
		mPage = new BlueChatMainPage(nullptr, mNotify);
		// The toolbar and the page list take the page's own icon: give it the
		// multi-size one, otherwise RetroShare uses a small default size.
		if (QIcon *icon = qt_icon()) mPage->setIconPixmap(*icon);
	}
	return mPage;
}

QIcon *BlueChatPlugin::qt_icon() const
{
	if (!mIcon)
	{
		Q_INIT_RESOURCE(BlueChat_images);
		mIcon = new QIcon(":/bluechat/images/bluechat-big.svg");
	}
	return mIcon;
}

QDialog *BlueChatPlugin::qt_about_page() const
{
	static QMessageBox *about = nullptr;
	if (!about)
	{
		about = new QMessageBox();
		about->setWindowTitle(QObject::tr("About BlueChat"));
		about->setText(QObject::tr(
		        "<h3>BlueChat</h3>"
		        "<p>Secure group chat rooms between distant identities.</p>"
		        "<ul><li>No central server: rooms live on the computers of their members, "
		        "like chat lobbies, and keep working while the owner is offline</li>"
		        "<li>Everything said in a room is encrypted with a room key; friends that only relay cannot read it</li>"
		        "<li>Every message is signed by its author</li>"
		        "<li>Owner, admins, moderators and voice, IRC like modes and commands</li>"
		        "<li>Editable name and topic, chat features chosen by the admins</li>"
		        "<li>Colors without HTML, markup, emoji, stickers and pictures</li></ul>")
		        + QObject::tr("<p>Version %1.%2.%3 (commit %4)</p>")
		          .arg(BLUECHAT_VERSION_MAJOR).arg(BLUECHAT_VERSION_MINOR)
		          .arg(BLUECHAT_VERSION_BUILD)
		          .arg(BLUECHAT_GIT_REV_NUM, 7, 16, QChar('0')));
		about->setStandardButtons(QMessageBox::Ok);
	}
	return about;
}

QTranslator *BlueChatPlugin::qt_translator(QApplication *, const QString &languageCode, const QString &externalDir) const
{
	EmojiStickerPicker::setLanguage(languageCode);
	if (languageCode.isEmpty() || languageCode == "en") return nullptr;

	// "de_DE" falls back to "de". A file in RetroShare's translation folder
	// wins over the one built into the plugin (:/i18n, made by lrelease).
	QStringList codes{languageCode};
	const QString shortCode = languageCode.section('_', 0, 0);
	if (shortCode != languageCode) codes << shortCode;

	QTranslator *translator = new QTranslator();
	for (const QString &code : codes)
	{
		const QString file = "BlueChat_" + code + ".qm";
		if ((!externalDir.isEmpty() && translator->load(externalDir + "/" + file))
		        || translator->load(":/i18n/" + file))
			return translator;
	}
	delete translator;
	return nullptr;
}

std::string BlueChatPlugin::getShortPluginDescription() const
{
	return QObject::tr("BlueChat: secure, encrypted group chat rooms between distant identities, with moderation.").toStdString();
}

std::string BlueChatPlugin::getPluginName() const
{
	return "BlueChat";
}
