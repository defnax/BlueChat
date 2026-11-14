/*******************************************************************************
 * gui/ModerationDialog.cpp                                                    *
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

#include "gui/ModerationDialog.h"
#include "ui_ModerationDialog.h"

#include <QPushButton>

ModerationDialog::ModerationDialog(QWidget *parent, const QString &nick, Action action, BlueChat::Role myRole)
    : QDialog(parent), ui(new Ui::ModerationDialog)
{
	ui->setupUi(this);
	const QString n = nick.toHtmlEscaped();
	switch (action)
	{
	case Kick:
		setWindowTitle(tr("Kick"));
		ui->titleLabel->setText(tr("Kick %1 out of the room? They can join again.").arg(n));
		ui->durationLabel->hide();
		ui->durationCombo->hide();
		ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Kick"));
		break;
	case Ban:
		setWindowTitle(tr("Ban"));
		ui->titleLabel->setText(tr("Ban %1 from the room?").arg(n));
		ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Ban"));
		break;
	case Mute:
		setWindowTitle(tr("Mute"));
		ui->titleLabel->setText(tr("Mute %1? They stay in the room but cannot talk.").arg(n));
		ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Mute"));
		break;
	}
	ui->durationCombo->addItem(tr("10 minutes"), 600);
	ui->durationCombo->addItem(tr("1 hour"), 3600);
	ui->durationCombo->addItem(tr("1 day"), 86400);
	// Moderators can only ban for a limited time; mutes can be permanent.
	if (action == Mute || myRole >= BlueChat::Role::Admin)
	{
		ui->durationCombo->addItem(tr("1 week"), 7 * 86400);
		ui->durationCombo->addItem(tr("Permanently"), 0);
	}
	ui->durationCombo->setCurrentIndex(1);
}

ModerationDialog::~ModerationDialog()
{
	delete ui;
}

QString ModerationDialog::reason() const
{
	return ui->reasonEdit->text().trimmed();
}

quint64 ModerationDialog::durationSeconds() const
{
	return ui->durationCombo->currentData().toULongLong();
}
