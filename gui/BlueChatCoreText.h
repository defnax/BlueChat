/*******************************************************************************
 * gui/BlueChatCoreText.h                                                      *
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
 * Translation of the texts made by the Qt free core (services/): room events
 * ("X joined the room"), connection status, error messages, role and feature
 * names. The core keeps English (it is stored in the history and shared with
 * other members), the GUI translates it when it shows it.
 */
#pragma once

#include <QCoreApplication>
#include <QString>

#include <cstdint>
#include <string>

#include "services/BlueChatProtocol.h"

class BlueChatCore
{
	Q_DECLARE_TR_FUNCTIONS(BlueChatCore)

public:
	// Any English text from the core: system lines, status, errors.
	// Unknown text is returned unchanged.
	static QString text(const std::string &english);
	static QString text(const QString &english);

	static QString role(BlueChat::Role r);
	static QString features(uint32_t features);
	static QString duration(uint64_t seconds);
};
