/*******************************************************************************
 * gui/BlueChatMainPage.h                                                      *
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

#include <retroshare-gui/mainpage.h>

#include <QIcon>
#include <QHash>
#include <QByteArray>
#include <QSize>
#include <QUrl>
#include <QImage>
#include <QMap>
#include <QSet>
#include <QStringList>

#include "interface/rsBlueChat.h"

class BlueChatNotify;
class QTimer;
class QTreeWidgetItem;
class QMenu;
class QMovie;
class QBuffer;
class QAction;
class UserNotify;

namespace Ui { class BlueChatMainPage; }

class BlueChatMainPage : public MainPage
{
	Q_OBJECT

public:
	BlueChatMainPage(QWidget *parent, BlueChatNotify *notify);
	~BlueChatMainPage() override;

	UserNotify *createUserNotify(QObject *parent) override;
	unsigned int notificationCount() const { return mNotificationCount; }

signals:
	void notificationCountChanged();

protected:
	void showEvent(QShowEvent *e) override;
	void changeEvent(QEvent *e) override;
	void hideEvent(QHideEvent *e) override;
	bool eventFilter(QObject *obj, QEvent *ev) override;

private slots:
	// from the service
	void onRoomListChanged();
	void onRoomChanged(const QString &roomId);
	void onMembersChanged(const QString &roomId);
	void onMessage(const QString &roomId, const QString &msgId, bool mentionsMe);
	void onMessageUpdated(const QString &roomId, const QString &msgId);
	void onError(const QString &roomId, int code, const QString &text);
	void onTyping(const QString &roomId, const QString &id, const QString &nick);
	void onInvite(const QString &roomId);
	void onPublicRoomsChanged();

	// user interface
	void createRoom();
	void joinWithLink(const QString &link = QString());
	void openSettings();
	void roomSelected();
	void roomContextMenu(const QPoint &pos);
	void sendCurrent();
	void composerTyping();
	void composerChanged();
	void anchorClicked(const QUrl &url);
	void chatContextMenu(const QPoint &pos);
	void memberContextMenu(const QPoint &pos);
	void memberDoubleClicked(QTreeWidgetItem *item, int column);
	void inviteClicked();
	void copyLink();
	void roomSettingsClicked();
	void bannerClicked();
	void chooseColor();
	void chooseBgColor();
	void showEmojiPicker();
	void sendPicture();
	void shareFile();
	void previewJoin();
	void previewDecline();
	void imagePasted(const QImage &image);
	void historyUp();
	void cancelReply();
	void checkPendingFiles();
	void refreshTyping();
	void rerender();

private:
	struct GifAnim { QByteArray data; QBuffer *buffer = nullptr; QMovie *movie = nullptr; QUrl url; QSize size; };
	void startGif(const QString &msgId, const QByteArray &data, const QUrl &url, const QSize &size);
	void clearGifs();
	void scheduleGifPlayback();
	void updateGifPlayback();   // plays only visible GIFs, at most MAX_PLAYING_GIFS
	QHash<QString, GifAnim*> mGifs;
	QStringList mGifOrder;
	QTimer *mGifTimer = nullptr;
	QObject *mWatchedWindow = nullptr;

	struct PendingFile { QString roomId; QString path; QString name; qint64 started = 0; };

	// rendering
	void fillRoomTree();
	void showRoom(const QString &roomId);
	void updateHeader(const BlueChatRoomInfo &info);
	void fillMembers(const BlueChatRoomInfo &info);
	void renderRoom(bool keepScroll);
	void applyChatFont(double pt);   // 0 = default size, saved for the next start
	void appendMessage(const BlueChatMessage &m);
	QString messageHtml(const BlueChatMessage &m, const BlueChatMessage *previous);
	QString systemLineHtml(const QString &time, const QString &html, const QString &color) const;
	QString bodyHtml(const BlueChatMessage &m);
	QString renderText(const std::string &text, const QString &msgId, bool *mention = nullptr);
	QImage avatarFor(const QString &id, const QString &nick);
	QIcon roomIcon(const QString &roomId, bool active) const;
	bool isDark() const;
	QIcon themedIcon(const QString &name) const;
	void updateIcons();
	void scheduleRerender();
	void updateNotificationCount();
	void updateComposerState(const BlueChatRoomInfo &info);

	// actions
	bool runCommand(const QString &line);
	bool sendAdmin(BlueChat::AdminOp op, const QString &target = QString(), const QString &arg = QString(),
	               quint64 num = 0, quint64 num2 = 0);
	QString findMember(const QString &nickOrId, QString *nick = nullptr) const;
	void moderate(const QString &id, const QString &nick, int action);
	void privateChat(const QString &id);
	void showWhois(const QString &id);
	void sendImage(const QImage &image, BlueChat::MsgKind kind, const QString &name = QString());
	void sendRawImage(const QByteArray &data, const QString &mime, BlueChat::MsgKind kind, const QString &name);
	void sendSticker(const QString &path, const QString &name);
	void showSystemNote(const QString &text, bool error = false);
	void showPreview(int kind, const QString &roomId);
	void startReply(const QString &msgId);
	void openPicture(const QString &msgId);
	void leaveOrClose(const QString &roomId);

	Ui::BlueChatMainPage *ui;
	BlueChatNotify *mNotify;

	QString mCurrentRoom;
	BlueChatRoomInfo mCurrentInfo;
	QString mLastAuthor;
	quint64 mLastTs = 0;
	QString mReplyTo;
	QString mPreviewRoom;
	int mPreviewKind = 0;
	QStringList mSentHistory;
	QSet<QString> mRevealedSpoilers;
	QHash<QString, QImage> mAvatarCache;
	QMap<QString, QMap<QString, qint64> > mTyping;   // room -> nick -> expiry (ms)
	QList<PendingFile> mPendingFiles;
	QTimer *mRerenderTimer;
	QTimer *mTypingTimer;
	QTimer *mFileTimer;
	unsigned int mNotificationCount = 0;
	bool mRoomTreeUpdating = false;
	QAction *mPictureAction = nullptr;
	int mIconsDark = -1;   // theme of the current icons, -1 = not set yet
	QAction *mFileAction = nullptr;
};
