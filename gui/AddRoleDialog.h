/*******************************************************************************
 * gui/AddRoleDialog.h                                                         *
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
/* Picks identities and the role to give them (Roles tab of the room settings). */
#pragma once

#include <QDialog>
#include <set>

#include <retroshare/rstypes.h>
#include "services/BlueChatProtocol.h"

namespace Ui { class AddRoleDialog; }

class AddRoleDialog : public QDialog
{
	Q_OBJECT

public:
	AddRoleDialog(QWidget *parent, BlueChat::Role myRole);
	~AddRoleDialog() override;

	std::set<RsGxsId> identities() const { return mIds; }
	BlueChat::Role role() const;

private slots:
	void collect();

private:
	Ui::AddRoleDialog *ui;
	std::set<RsGxsId> mIds;
};
