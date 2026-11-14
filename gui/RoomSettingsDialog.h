/*******************************************************************************
 * gui/RoomSettingsDialog.h                                                    *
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
#pragma once

#include <QDialog>

#include "interface/rsBlueChat.h"

namespace Ui { class RoomSettingsDialog; }

class RoomSettingsDialog : public QDialog
{
	Q_OBJECT

public:
	RoomSettingsDialog(QWidget *parent, const QString &roomId);
	~RoomSettingsDialog() override;

private slots:
	void load();
	bool apply();
	void setPassword();
	void clearPassword();
	void unban();
	void uninvite();
	void changeRole(BlueChat::Role role);

private:
	bool send(BlueChat::AdminOp op, const std::string &target = std::string(), const std::string &arg = std::string(),
	          uint64_t num = 0, uint64_t num2 = 0);
	uint32_t features() const;
	uint32_t modes() const;

	Ui::RoomSettingsDialog *ui;
	QString mRoomId;
	BlueChatRoomInfo mInfo;
};
