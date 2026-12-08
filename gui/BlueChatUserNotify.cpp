/*******************************************************************************
 * gui/BlueChatUserNotify.cpp                                                  *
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

#include "gui/BlueChatUserNotify.h"
#include "gui/BlueChatMainPage.h"
#include "gui/MainWindow.h"

BlueChatUserNotify::BlueChatUserNotify(BlueChatMainPage *page, QObject *parent)
    : UserNotify(parent), mPage(page)
{
	connect(page, &BlueChatMainPage::notificationCountChanged, this, &UserNotify::updateIcon);
}

QIcon BlueChatUserNotify::getIcon()
{
	return QIcon(":/bluechat/images/bluechat-notify.svg");
}

QIcon BlueChatUserNotify::getMainIcon(bool hasNew)
{
	// RetroShare puts this icon on the toolbar: use the 128 px SVGs, the
	// 24 px bluechat.svg would stay small there.
	return QIcon(hasNew ? ":/bluechat/images/bluechat-notify.svg" : ":/bluechat/images/bluechat-big.svg");
}

unsigned int BlueChatUserNotify::getNewCount()
{
	return mPage->notificationCount();
}

void BlueChatUserNotify::iconClicked()
{
	MainWindow::showWindow(mPage);
}
