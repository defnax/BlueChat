/*******************************************************************************
 * gui/InviteDialog.cpp                                                        *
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

#include "gui/InviteDialog.h"
#include "gui/BlueChatCoreText.h"
#include "gui/BlueChatSafe.h"
#include "ui_InviteDialog.h"

#include <QMessageBox>
#include <QPushButton>

#include "gui/common/FriendSelectionWidget.h"
#include "interface/rsBlueChat.h"

InviteDialog::InviteDialog(QWidget *parent, const QString &roomId)
    : QDialog(parent), ui(new Ui::InviteDialog), mRoomId(roomId)
{
	ui->setupUi(this);
	ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Invite"));
	ui->selectionWidget->setModus(FriendSelectionWidget::MODUS_CHECK);
	ui->selectionWidget->setShowType(FriendSelectionWidget::SHOW_GXS);
	ui->selectionWidget->start();
	BlueChatRoomInfo info;
	if (rsBlueChat->getRoom(roomId.toStdString(), info))
		setWindowTitle(tr("Invite to %1").arg(QString::fromStdString(info.state.name)));
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &InviteDialog::invite);
}

InviteDialog::~InviteDialog()
{
	delete ui;
}

void InviteDialog::invite()
{
	std::set<RsGxsId> ids;
	ui->selectionWidget->selectedIds<RsGxsId, FriendSelectionWidget::IDTYPE_GXS>(ids, false);
	const std::string manual = ui->idEdit->text().trimmed().toStdString();
	if (!manual.empty())
	{
		if (!BlueChat::isHexId(manual, 32))
		{
			QMessageBox::warning(this, windowTitle(), tr("This is not a valid identity ID."));
			return;
		}
		ids.insert(RsGxsId(manual));
	}
	if (ids.empty()) { reject(); return; }

	QStringList errors;
	for (const RsGxsId &id : ids)
	{
		std::string error;
		if (!rsBlueChat->inviteToRoom(mRoomId.toStdString(), id, error))
			errors << BlueChatCore::text(error);
	}
	if (!errors.isEmpty())
		BlueChatSafe::plainBox(this, QMessageBox::Warning, windowTitle(), errors.join("\n"));
	accept();
}
