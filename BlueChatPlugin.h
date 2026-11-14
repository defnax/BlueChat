/*******************************************************************************
 * BlueChatPlugin.h                                                            *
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
/* Entry point of the BlueChat plugin. */
#pragma once

#include <retroshare/rsplugin.h>

class p3BlueChat;
class BlueChatNotify;
class BlueChatMainPage;
class RsGixs;

class BlueChatPlugin : public RsPlugin
{
public:
	BlueChatPlugin();
	~BlueChatPlugin() override;

	p3Service *p3_service() const override;
	p3Config *p3_config() const override;
	uint16_t rs_service_id() const override;

	MainPage *qt_page() const override;
	QIcon *qt_icon() const override;
	QDialog *qt_about_page() const override;
	QTranslator *qt_translator(QApplication *app, const QString &languageCode, const QString &externalDir) const override;

	void getPluginVersion(int &major, int &minor, int &build, int &svn_rev) const override;
	void setPlugInHandler(RsPluginHandler *pgHandler) override;
	void setInterfaces(RsPlugInInterfaces &interfaces) override;
	std::string configurationFileName() const override { return "BlueChat.cfg"; }
	std::string getShortPluginDescription() const override;
	std::string getPluginName() const override;
	void stop() override;

private:
	void ensureService() const;

	mutable p3BlueChat       *mService = nullptr;
	mutable BlueChatMainPage *mPage = nullptr;
	mutable QIcon            *mIcon = nullptr;
	BlueChatNotify           *mNotify = nullptr;
	RsPluginHandler          *mHandler = nullptr;
	RsGixs                   *mGixs = nullptr;
};
