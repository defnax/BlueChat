/*******************************************************************************
 * gui/BlueChatSettingsDialog.cpp                                              *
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

#include "gui/BlueChatSettingsDialog.h"
#include "ui_BlueChatSettingsDialog.h"

#include <QDesktopServices>
#include <QUrl>

#include "gui/BlueChatSettings.h"
#include "gui/gxs/GxsIdChooser.h"
#include "interface/rsBlueChat.h"

BlueChatSettingsDialog::BlueChatSettingsDialog(QWidget *parent) : QDialog(parent), ui(new Ui::BlueChatSettingsDialog)
{
	ui->setupUi(this);
	ui->defaultIdChooser->loadIds(IDCHOOSER_ID_REQUIRED, rsBlueChat->defaultIdentity());
	ui->keepHistoryCheck->setChecked(rsBlueChat->keepHistory());
	ui->joinPartCheck->setChecked(BlueChatSettings::showJoinPart());
	ui->compactCheck->setChecked(BlueChatSettings::compactMode());
	ui->alertCheck->setChecked(BlueChatSettings::alertOnMention());
	ui->formatBarCheck->setChecked(BlueChatSettings::showFormatBar());
	connect(ui->openStickersButton, &QPushButton::clicked, this, []() {
		QDesktopServices::openUrl(QUrl::fromLocalFile(BlueChatSettings::stickersDir()));
	});
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &BlueChatSettingsDialog::save);
}

BlueChatSettingsDialog::~BlueChatSettingsDialog()
{
	delete ui;
}

void BlueChatSettingsDialog::save()
{
	RsGxsId id;
	if (ui->defaultIdChooser->getChosenId(id) == GxsIdChooser::KnowId && !id.isNull())
		rsBlueChat->setDefaultIdentity(id);
	rsBlueChat->setKeepHistory(ui->keepHistoryCheck->isChecked());
	BlueChatSettings::setShowJoinPart(ui->joinPartCheck->isChecked());
	BlueChatSettings::setCompactMode(ui->compactCheck->isChecked());
	BlueChatSettings::setAlertOnMention(ui->alertCheck->isChecked());
	BlueChatSettings::setShowFormatBar(ui->formatBarCheck->isChecked());
	accept();
}
