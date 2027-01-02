/*******************************************************************************
 * gui/CreateRoomDialog.cpp                                                    *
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

#include "gui/CreateRoomDialog.h"
#include "gui/BlueChatCoreText.h"
#include "gui/BlueChatSafe.h"
#include "ui_CreateRoomDialog.h"

#include <QMessageBox>
#include <QPushButton>

#include "gui/common/FriendSelectionWidget.h"
#include "gui/gxs/GxsIdChooser.h"
#include "interface/rsBlueChat.h"

using namespace BlueChat;

CreateRoomDialog::CreateRoomDialog(QWidget *parent) : QDialog(parent), ui(new Ui::CreateRoomDialog)
{
	ui->setupUi(this);
	ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Create"));
	ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(false);

	ui->ownerChooser->loadIds(IDCHOOSER_ID_REQUIRED, rsBlueChat->defaultIdentity());

	for (FriendSelectionWidget *w : { ui->inviteWidget, ui->moderatorWidget })
	{
		w->setModus(FriendSelectionWidget::MODUS_CHECK);
		w->setShowType(FriendSelectionWidget::SHOW_GXS);
		w->start();
	}

	connect(ui->nameEdit, &QLineEdit::textChanged, this, &CreateRoomDialog::validate);
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &CreateRoomDialog::create);
	connect(ui->visibilityCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int i) {
		// Private rooms: members cannot invite by default
		if (i == 2) ui->membersInviteCheck->setChecked(false);
	});
	ui->nameEdit->setFocus();
}

CreateRoomDialog::~CreateRoomDialog()
{
	delete ui;
}

void CreateRoomDialog::validate()
{
	ui->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(!ui->nameEdit->text().trimmed().isEmpty());
}

void CreateRoomDialog::create()
{
	BlueChatCreateParams p;
	p.name = ui->nameEdit->text().trimmed().toStdString();
	p.topic = ui->topicEdit->text().trimmed().toStdString();
	p.welcome = ui->welcomeEdit->text().trimmed().toStdString();
	p.password = ui->passwordEdit->text().toStdString();
	p.userLimit = uint32_t(ui->limitSpin->value());
	p.slowMode = uint32_t(ui->slowSpin->value());

	RsGxsId owner;
	if (ui->ownerChooser->getChosenId(owner) != GxsIdChooser::KnowId || owner.isNull())
	{
		QMessageBox::warning(this, windowTitle(), tr("Please choose an identity to own the room."));
		return;
	}
	p.ownerId = owner;

	uint32_t f = 0;
	if (ui->filesCheck->isChecked())     f |= FEAT_FILES;
	if (ui->picturesCheck->isChecked())  f |= FEAT_PICTURES;
	if (ui->stickersCheck->isChecked())  f |= FEAT_STICKERS;
	if (ui->rsLinksCheck->isChecked())   f |= FEAT_RS_LINKS;
	if (ui->keyLinksCheck->isChecked())  f |= FEAT_KEY_LINKS;
	if (ui->httpLinksCheck->isChecked()) f |= FEAT_HTTP_LINKS;
	if (ui->markupCheck->isChecked())    f |= FEAT_MARKUP;
	if (ui->colorsCheck->isChecked())    f |= FEAT_COLORS;
	if (ui->emojiCheck->isChecked())     f |= FEAT_EMOJI;
	p.features = f;

	uint32_t m = 0;
	if (ui->visibilityCombo->currentIndex() == 0) m |= MODE_LISTED;
	if (ui->visibilityCombo->currentIndex() == 2) m |= MODE_INVITE_ONLY;
	if (ui->pgpCheck->isChecked())           m |= MODE_PGP_SIGNED;
	if (ui->reputationCheck->isChecked())    m |= MODE_NO_BAD_REP;
	if (ui->topicLockCheck->isChecked())     m |= MODE_TOPIC_LOCK;
	if (ui->moderatedCheck->isChecked())     m |= MODE_MODERATED;
	if (ui->membersInviteCheck->isChecked()) m |= MODE_MEMBERS_INVITE;
	p.modes = m;

	ui->inviteWidget->selectedIds<RsGxsId, FriendSelectionWidget::IDTYPE_GXS>(p.invites, false);
	ui->moderatorWidget->selectedIds<RsGxsId, FriendSelectionWidget::IDTYPE_GXS>(p.moderators, false);

	std::string roomId, error;
	if (!rsBlueChat->createRoom(p, roomId, error))
	{
		BlueChatSafe::plainBox(this, QMessageBox::Warning, windowTitle(), BlueChatCore::text(error));
		return;
	}
	if (rsBlueChat->defaultIdentity().isNull()) rsBlueChat->setDefaultIdentity(owner);
	mRoomId = QString::fromStdString(roomId);
	accept();
}
