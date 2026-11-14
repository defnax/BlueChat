/*******************************************************************************
 * gui/AddRoleDialog.cpp                                                       *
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

#include "gui/AddRoleDialog.h"
#include "ui_AddRoleDialog.h"

#include <QMessageBox>
#include <QPushButton>

#include "gui/common/FriendSelectionWidget.h"

using namespace BlueChat;

AddRoleDialog::AddRoleDialog(QWidget *parent, Role myRole) : QDialog(parent), ui(new Ui::AddRoleDialog)
{
	ui->setupUi(this);
	// Only roles below our own can be given; admins only by the owner.
	ui->roleCombo->addItem(tr("Moderator (@)"), int(Role::Moderator));
	if (myRole == Role::Owner) ui->roleCombo->addItem(tr("Admin (&)"), int(Role::Admin));
	ui->roleCombo->addItem(tr("Voice (+)"), int(Role::Voice));

	ui->selectionWidget->setModus(FriendSelectionWidget::MODUS_CHECK);
	ui->selectionWidget->setShowType(FriendSelectionWidget::SHOW_GXS);
	ui->selectionWidget->start();
	ui->buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Add"));
	connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &AddRoleDialog::collect);
}

AddRoleDialog::~AddRoleDialog()
{
	delete ui;
}

Role AddRoleDialog::role() const
{
	Role r = Role::Moderator;
	roleFromInt(uint64_t(ui->roleCombo->currentData().toInt()), r);
	return r;
}

void AddRoleDialog::collect()
{
	mIds.clear();
	ui->selectionWidget->selectedIds<RsGxsId, FriendSelectionWidget::IDTYPE_GXS>(mIds, false);
	const std::string manual = ui->idEdit->text().trimmed().toStdString();
	if (!manual.empty())
	{
		if (!isHexId(manual, 32))
		{
			QMessageBox::warning(this, windowTitle(), tr("This is not a valid identity ID."));
			return;
		}
		mIds.insert(RsGxsId(manual));
	}
	if (mIds.empty())
	{
		QMessageBox::information(this, windowTitle(), tr("Please select at least one identity."));
		return;
	}
	accept();
}
