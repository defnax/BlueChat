/*******************************************************************************
 * gui/JoinRoomDialog.cpp                                                      *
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

#include "gui/JoinRoomDialog.h"
#include "gui/BlueChatCoreText.h"
#include "ui_JoinRoomDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QMessageBox>
#include <QPushButton>

#include "gui/gxs/GxsIdChooser.h"
#include "interface/rsBlueChat.h"

JoinRoomDialog::JoinRoomDialog(QWidget *parent, const QString &link) : QDialog(parent), ui(new Ui::JoinRoomDialog)
{
	ui->setupUi(this);
	ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Join"));
	ui->identityChooser->loadIds(IDCHOOSER_ID_REQUIRED, rsBlueChat->defaultIdentity());

	connect(ui->linkEdit, &QLineEdit::textChanged, this, &JoinRoomDialog::linkChanged);
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &JoinRoomDialog::join);

	QString initial = link;
	if (initial.isEmpty())
	{
		const QString clip = QApplication::clipboard()->text().trimmed();
		if (clip.startsWith("bluechat://")) initial = clip;
	}
	ui->linkEdit->setText(initial);
	linkChanged();
}

JoinRoomDialog::~JoinRoomDialog()
{
	delete ui;
}

void JoinRoomDialog::linkChanged()
{
	std::string roomId, name;
	RsGxsId host;
	const bool ok = rsBlueChat->parseRoomLink(ui->linkEdit->text().trimmed().toStdString(), roomId, host, name);
	ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(ok);
	if (!ok)
	{
		ui->roomInfoLabel->setText(ui->linkEdit->text().isEmpty() ? QString("-") : tr("Not a valid BlueChat room link"));
		return;
	}
	ui->roomInfoLabel->setText(tr("%1\nHosted by identity %2")
	        .arg(name.empty() ? tr("(unnamed)") : QString::fromStdString(name), QString::fromStdString(host.toStdString())));
}

void JoinRoomDialog::join()
{
	std::string roomId, name, error;
	RsGxsId host;
	if (!rsBlueChat->parseRoomLink(ui->linkEdit->text().trimmed().toStdString(), roomId, host, name)) return;
	RsGxsId own;
	if (ui->identityChooser->getChosenId(own) != GxsIdChooser::KnowId || own.isNull())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please choose one of your identities."));
		return;
	}
	if (!rsBlueChat->joinRoom(roomId, host, own, ui->passwordEdit->text().toStdString(), error, name))
	{
		QMessageBox::warning(this, windowTitle(), BlueChatCore::text(error));
		return;
	}
	mRoomId = QString::fromStdString(roomId);
	accept();
}
