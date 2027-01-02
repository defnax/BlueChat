/*******************************************************************************
 * gui/JoinRoomDialog.h                                                        *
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

#include <retroshare/rsgxsifacetypes.h>

namespace Ui { class JoinRoomDialog; }

class JoinRoomDialog : public QDialog
{
	Q_OBJECT

public:
	JoinRoomDialog(QWidget *parent, const QString &link = QString());
	~JoinRoomDialog() override;

	QString joinedRoomId() const { return mRoomId; }

	/** Only one identity per room: asks before a room we are already in gets
	 *  another one. True when there is nothing to ask or the user agrees. */
	static bool confirmIdentitySwitch(QWidget *parent, const QString &roomId, const RsGxsId &newId);

private slots:
	void linkChanged();
	void join();

private:
	Ui::JoinRoomDialog *ui;
	QString mRoomId;
};
