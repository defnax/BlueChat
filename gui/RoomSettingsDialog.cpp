/*******************************************************************************
 * gui/RoomSettingsDialog.cpp                                                  *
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

#include "gui/RoomSettingsDialog.h"
#include "gui/BlueChatCoreText.h"
#include "gui/BlueChatSafe.h"
#include "ui_RoomSettingsDialog.h"
#include "gui/AddRoleDialog.h"

#include <QDateTime>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <initializer_list>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>

#include <retroshare/rsidentity.h>
#include "gui/gxs/GxsIdDetails.h"

// Round avatar of an identity, or its RetroShare identicon when it has none.
static QIcon identityIcon(const std::string &id)
{
	QImage img;
	RsIdentityDetails d;
	if (rsIdentity && rsIdentity->getIdDetails(RsGxsId(id), d) && d.mAvatar.mSize > 0)
		img = BlueChatSafe::readImage(QByteArray(reinterpret_cast<const char*>(d.mAvatar.mData), int(d.mAvatar.mSize)));
	QPixmap src = img.isNull() ? GxsIdDetails::makeDefaultIcon(RsGxsId(id), GxsIdDetails::LARGE)
	                           : QPixmap::fromImage(img);
	QPixmap out(64, 64);
	out.fill(Qt::transparent);
	if (src.isNull()) return QIcon(out);
	QPainter p(&out);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::SmoothPixmapTransform);
	QPainterPath clip;
	clip.addEllipse(0, 0, 64, 64);
	p.setClipPath(clip);
	p.drawPixmap(QRect(0, 0, 64, 64), src.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
	p.end();
	return QIcon(out);
}

using namespace BlueChat;

static QString qs(const std::string &s) { return QString::fromStdString(s); }

static QString nameOf(const std::string &id)
{
	RsIdentityDetails d;
	if (rsIdentity && rsIdentity->getIdDetails(RsGxsId(id), d) && !d.mNickname.empty())
		return QString("%1 (%2)").arg(qs(d.mNickname), qs(id).left(8));
	return qs(id);
}

RoomSettingsDialog::RoomSettingsDialog(QWidget *parent, const QString &roomId)
    : QDialog(parent), ui(new Ui::RoomSettingsDialog), mRoomId(roomId)
{
	ui->setupUi(this);
	connect(ui->buttonBox->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this]() { if (apply()) load(); });
	connect(ui->buttonBox->button(QDialogButtonBox::Ok), &QPushButton::clicked, this, [this]() { if (apply()) accept(); });
	connect(ui->setPasswordButton, &QPushButton::clicked, this, &RoomSettingsDialog::setPassword);
	connect(ui->clearPasswordButton, &QPushButton::clicked, this, &RoomSettingsDialog::clearPassword);
	connect(ui->unbanButton, &QPushButton::clicked, this, &RoomSettingsDialog::unban);
	connect(ui->uninviteButton, &QPushButton::clicked, this, &RoomSettingsDialog::uninvite);
	connect(ui->addRoleButton, &QPushButton::clicked, this, [this]() {
		AddRoleDialog dlg(this, mInfo.myRole);
		if (dlg.exec() != QDialog::Accepted) return;
		for (const RsGxsId &id : dlg.identities())
			if (!send(AdminOp::SetRole, id.toStdString(), std::string(), uint64_t(dlg.role()))) break;
		load();
	});
	connect(ui->promoteButton, &QPushButton::clicked, this, [this]() { changeRole(Role::Moderator); });
	connect(ui->adminButton, &QPushButton::clicked, this, [this]() { changeRole(Role::Admin); });
	connect(ui->removeRoleButton, &QPushButton::clicked, this, [this]() { changeRole(Role::Member); });
	load();
}

RoomSettingsDialog::~RoomSettingsDialog()
{
	delete ui;
}

void RoomSettingsDialog::load()
{
	if (!rsBlueChat->getRoom(mRoomId.toStdString(), mInfo)) { reject(); return; }
	const RoomState &s = mInfo.state;
	const Role me = mInfo.myRole;
	setWindowTitle(tr("Administrate %1").arg(qs(s.name)));

	ui->nameEdit->setText(qs(s.name));
	ui->topicEdit->setText(qs(s.topic));
	ui->welcomeEdit->setText(qs(s.welcome));
	ui->linkEdit->setText(qs(rsBlueChat->roomLink(s.roomId)));
	ui->roleInfoLabel->setText(tr("Your role: %1").arg(BlueChatCore::role(me)));

	ui->filesCheck->setChecked(s.hasFeature(FEAT_FILES));
	ui->picturesCheck->setChecked(s.hasFeature(FEAT_PICTURES));
	ui->stickersCheck->setChecked(s.hasFeature(FEAT_STICKERS));
	ui->rsLinksCheck->setChecked(s.hasFeature(FEAT_RS_LINKS));
	ui->keyLinksCheck->setChecked(s.hasFeature(FEAT_KEY_LINKS));
	ui->httpLinksCheck->setChecked(s.hasFeature(FEAT_HTTP_LINKS));
	ui->markupCheck->setChecked(s.hasFeature(FEAT_MARKUP));
	ui->colorsCheck->setChecked(s.hasFeature(FEAT_COLORS));
	ui->emojiCheck->setChecked(s.hasFeature(FEAT_EMOJI));

	ui->topicLockCheck->setChecked(s.hasMode(MODE_TOPIC_LOCK));
	ui->moderatedCheck->setChecked(s.hasMode(MODE_MODERATED));
	ui->inviteOnlyCheck->setChecked(s.hasMode(MODE_INVITE_ONLY));
	ui->membersInviteCheck->setChecked(s.hasMode(MODE_MEMBERS_INVITE));
	ui->listedCheck->setChecked(s.hasMode(MODE_LISTED));
	ui->pgpCheck->setChecked(s.hasMode(MODE_PGP_SIGNED));
	ui->reputationCheck->setChecked(s.hasMode(MODE_NO_BAD_REP));
	ui->noColorsCheck->setChecked(s.hasMode(MODE_NO_COLORS));
	ui->limitSpin->setValue(int(s.userLimit));
	ui->slowSpin->setValue(int(s.slowMode));
	ui->passwordLabel->setText(s.hasMode(MODE_KEY) ? tr("Password (+k, set):") : tr("Password (+k):"));

	{
		const int side = qMax(24, int(QFontMetrics(font()).height() * 1.6));
		ui->rolesTree->setIconSize(QSize(side, side));
		ui->bansTree->setIconSize(QSize(side, side));
		ui->invitedList->setIconSize(QSize(side, side));
	}
	ui->rolesTree->clear();
	for (const auto &r : s.roles)
	{
		QTreeWidgetItem *it = new QTreeWidgetItem(ui->rolesTree);
		it->setText(0, nameOf(r.first));
		it->setIcon(0, identityIcon(r.first));
		it->setText(1, BlueChatCore::role(r.second));
		it->setData(0, Qt::UserRole, qs(r.first));
		it->setData(1, Qt::UserRole, int(r.second));
	}
	ui->bansTree->clear();
	for (const auto &b : s.bans)
	{
		QTreeWidgetItem *it = new QTreeWidgetItem(ui->bansTree);
		it->setText(0, nameOf(b.first));
		it->setIcon(0, identityIcon(b.first));
		it->setText(1, nameOf(b.second.by));
		it->setText(2, qs(b.second.reason));
		it->setText(3, b.second.until ? QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(b.second.until)), QLocale::ShortFormat)
		                              : tr("never"));
		it->setData(0, Qt::UserRole, qs(b.first));
	}
	ui->invitedList->clear();
	for (const std::string &i : s.invited)
	{
		QListWidgetItem *it = new QListWidgetItem(nameOf(i), ui->invitedList);
		it->setIcon(identityIcon(i));
		it->setData(Qt::UserRole, qs(i));
	}

	// Permissions follow the host rules (canAdmin): disable what we may not change.
	const bool admin = me >= Role::Admin;
	const bool mod = me >= Role::Moderator;
	ui->nameEdit->setEnabled(admin);
	ui->welcomeEdit->setEnabled(admin);
	ui->topicEdit->setEnabled(canSetTopic(s, me));
	ui->featuresTab->setEnabled(admin);
	for (QWidget *w : std::initializer_list<QWidget*>{ ui->topicLockCheck, ui->moderatedCheck, ui->inviteOnlyCheck,
	        ui->membersInviteCheck, ui->listedCheck, ui->pgpCheck, ui->reputationCheck, ui->noColorsCheck,
	        ui->limitSpin, ui->passwordEdit, ui->setPasswordButton, ui->clearPasswordButton })
		w->setEnabled(admin);
	ui->slowSpin->setEnabled(mod);
	ui->promoteButton->setEnabled(admin);
	ui->addRoleButton->setEnabled(admin);
	ui->adminButton->setEnabled(me == Role::Owner);
	ui->removeRoleButton->setEnabled(admin);
	ui->unbanButton->setEnabled(mod);
	ui->uninviteButton->setEnabled(mod);
}

uint32_t RoomSettingsDialog::features() const
{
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
	return f;
}

uint32_t RoomSettingsDialog::modes() const
{
	uint32_t m = mInfo.state.modes & MODE_KEY;
	if (ui->topicLockCheck->isChecked())     m |= MODE_TOPIC_LOCK;
	if (ui->moderatedCheck->isChecked())     m |= MODE_MODERATED;
	if (ui->inviteOnlyCheck->isChecked())    m |= MODE_INVITE_ONLY;
	if (ui->membersInviteCheck->isChecked()) m |= MODE_MEMBERS_INVITE;
	if (ui->listedCheck->isChecked())        m |= MODE_LISTED;
	if (ui->pgpCheck->isChecked())           m |= MODE_PGP_SIGNED;
	if (ui->reputationCheck->isChecked())    m |= MODE_NO_BAD_REP;
	if (ui->noColorsCheck->isChecked())      m |= MODE_NO_COLORS;
	return m;
}

bool RoomSettingsDialog::send(AdminOp op, const std::string &target, const std::string &arg, uint64_t num, uint64_t num2)
{
	AdminCommand c;
	c.roomId = mRoomId.toStdString();
	c.op = op;
	c.target = target;
	c.arg = arg;
	c.num = num;
	c.num2 = num2;
	std::string error;
	if (!rsBlueChat->sendAdmin(c, error))
	{
		BlueChatSafe::plainBox(this, QMessageBox::Warning, windowTitle(), BlueChatCore::text(error));
		return false;
	}
	return true;
}

bool RoomSettingsDialog::apply()
{
	const RoomState &s = mInfo.state;
	bool ok = true;
	const std::string name = ui->nameEdit->text().trimmed().toStdString();
	if (ui->nameEdit->isEnabled() && name != s.name) ok &= send(AdminOp::SetName, std::string(), name);
	const std::string topic = ui->topicEdit->text().toStdString();
	if (ui->topicEdit->isEnabled() && topic != s.topic) ok &= send(AdminOp::SetTopic, std::string(), topic);
	const std::string welcome = ui->welcomeEdit->text().toStdString();
	if (ui->welcomeEdit->isEnabled() && welcome != s.welcome) ok &= send(AdminOp::SetWelcome, std::string(), welcome);
	if (ui->featuresTab->isEnabled() && features() != s.features) ok &= send(AdminOp::SetFeatures, std::string(), std::string(), features());
	const uint32_t m = modes();
	if (ui->topicLockCheck->isEnabled() && m != s.modes)
		ok &= send(AdminOp::SetModes, std::string(), std::string(), m & ~s.modes, s.modes & ~m & ~MODE_KEY);
	if (ui->limitSpin->isEnabled() && uint32_t(ui->limitSpin->value()) != s.userLimit)
		ok &= send(AdminOp::SetLimit, std::string(), std::string(), uint64_t(ui->limitSpin->value()));
	if (ui->slowSpin->isEnabled() && uint32_t(ui->slowSpin->value()) != s.slowMode)
		ok &= send(AdminOp::SetSlowMode, std::string(), std::string(), uint64_t(ui->slowSpin->value()));
	return ok;
}

void RoomSettingsDialog::setPassword()
{
	if (ui->passwordEdit->text().isEmpty()) return;
	if (send(AdminOp::SetKey, std::string(), ui->passwordEdit->text().toStdString()))
	{
		ui->passwordEdit->clear();
		QMessageBox::information(this, windowTitle(), tr("Password set. Members already in the room stay connected."));
	}
}

void RoomSettingsDialog::clearPassword()
{
	send(AdminOp::SetKey, std::string(), std::string());
}

void RoomSettingsDialog::unban()
{
	QTreeWidgetItem *it = ui->bansTree->currentItem();
	if (it && send(AdminOp::Unban, it->data(0, Qt::UserRole).toString().toStdString())) delete it;
}

void RoomSettingsDialog::uninvite()
{
	QListWidgetItem *it = ui->invitedList->currentItem();
	if (it && send(AdminOp::Uninvite, it->data(Qt::UserRole).toString().toStdString())) delete it;
}

void RoomSettingsDialog::changeRole(Role role)
{
	QTreeWidgetItem *it = ui->rolesTree->currentItem();
	if (!it) return;
	if (send(AdminOp::SetRole, it->data(0, Qt::UserRole).toString().toStdString(), std::string(), uint64_t(role)))
	{
		if (role == Role::Member) delete it;
		else it->setText(1, BlueChatCore::role(role));
	}
}
