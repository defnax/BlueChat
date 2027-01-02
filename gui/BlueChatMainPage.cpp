/*******************************************************************************
 * gui/BlueChatMainPage.cpp                                                    *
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

#include "gui/BlueChatMainPage.h"
#include "gui/BlueChatCoreText.h"
#include "services/BlueChatDiceRoller.h"
#include "ui_BlueChatMainPage.h"

#include <QEvent>
#include <QHash>
#include <QIcon>
#include <QApplication>
#include <QMovie>
#include <QBuffer>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QHeaderView>
#include <QImageReader>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QFontInfo>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QShowEvent>
#include <QHideEvent>
#include <QTextImageFormat>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QTreeWidgetItem>
#include <QUrl>

#include <retroshare/rschats.h>
#include <retroshare/rsfiles.h>
#include <retroshare/rsidentity.h>

#include "gui/chat/ChatDialog.h"
#include "gui/RetroShareLink.h"
#include "gui/gxs/GxsIdChooser.h"
#include "gui/gxs/GxsIdDetails.h"
#include "util/misc.h"

#include "gui/BlueChatComposer.h"
#include "gui/BlueChatNotify.h"
#include "gui/BlueChatSafe.h"
#include "gui/BlueChatSettings.h"
#include "gui/BlueChatUserNotify.h"
#include "gui/ColorPaletteDialog.h"
#include "gui/CreateRoomDialog.h"
#include "gui/EmojiStickerPicker.h"
#include "gui/InviteDialog.h"
#include "gui/JoinRoomDialog.h"
#include "gui/ModerationDialog.h"
#include "gui/PictureViewerDialog.h"
#include "gui/RoomSettingsDialog.h"
#include "gui/BlueChatSettingsDialog.h"
#include "services/BlueChatMarkup.h"

using namespace BlueChat;

namespace {

enum TreeKind { KIND_GROUP = 0, KIND_ROOM = 1, KIND_INVITE = 2, KIND_PUBLIC = 3 };
enum { ROLE_KIND = Qt::UserRole, ROLE_ID = Qt::UserRole + 1, ROLE_HOST = Qt::UserRole + 2 };

QString qs(const std::string &s) { return QString::fromStdString(s); }
std::string ss(const QString &s) { return s.toStdString(); }

QString esc(const QString &s) { return s.toHtmlEscaped(); }

// Tool tips have no plain text mode: a nickname must not be read as HTML.
QString plainToolTip(const QString &text) { return "<qt>" + esc(text).replace("\n", "<br/>") + "</qt>"; }

QString shortId(const std::string &id) { return qs(id).left(8); }

// Parses "10m", "2h", "1d", "30" (minutes), "perm" -> seconds (0 = permanent).
bool parseDuration(const QString &s, quint64 &secs)
{
	const QString t = s.trimmed().toLower();
	if (t == "perm" || t == "permanent" || t == "0") { secs = 0; return true; }
	if (t.isEmpty()) return false;
	quint64 mult = 60;
	QString num = t;
	const QChar last = t.at(t.size() - 1);
	if (last == 's') { mult = 1; num.chop(1); }
	else if (last == 'm') { mult = 60; num.chop(1); }
	else if (last == 'h') { mult = 3600; num.chop(1); }
	else if (last == 'd') { mult = 86400; num.chop(1); }
	else if (last == 'w') { mult = 7 * 86400; num.chop(1); }
	bool ok = false;
	const quint64 v = num.toULongLong(&ok);
	if (!ok || v == 0) return false;
	secs = v * mult;
	return true;
}

} // namespace

/*****************************************************************************
 * Construction
 *****************************************************************************/

BlueChatMainPage::BlueChatMainPage(QWidget *parent, BlueChatNotify *notify)
    : MainPage(parent), ui(new Ui::BlueChatMainPage), mNotify(notify)
{
	ui->setupUi(this);

	// Put the quick actions on the left, like the BlueChat composer mockup.
	ui->inputLayout->removeWidget(ui->emojiButton);
	ui->inputLayout->removeWidget(ui->attachButton);
	ui->inputLayout->removeWidget(ui->composer);
	ui->inputLayout->removeWidget(ui->sendButton);
	ui->inputLayout->addWidget(ui->emojiButton);
	ui->inputLayout->addWidget(ui->attachButton);
	ui->inputLayout->addWidget(ui->composer, 1);
	ui->inputLayout->addWidget(ui->sendButton);

	setPageName(tr("BlueChat"));
	setIconPixmap(QIcon(":/bluechat/images/bluechat-big.svg"));

	ui->mainSplitter->setStretchFactor(0, 0);
	ui->mainSplitter->setStretchFactor(1, 1);
	ui->mainSplitter->setSizes(QList<int>() << 240 << 860);
	ui->chatSplitter->setStretchFactor(0, 1);
	ui->chatSplitter->setStretchFactor(1, 0);
	ui->chatSplitter->setSizes(QList<int>() << 700 << 190);
	// Member avatars: at least 34 px, bigger with larger fonts / high DPI screens.
	{
		const int side = qMax(34, int(QFontMetricsF(ui->memberTree->font()).height() * 2.2));
		ui->memberTree->setIconSize(QSize(side, side));
	}
	ui->chatVSplitter->setStretchFactor(0, 1);
	ui->chatVSplitter->setStretchFactor(1, 0);
	ui->chatVSplitter->setSizes(QList<int>() << 600 << 70);
	ui->formatBar->setVisible(BlueChatSettings::showFormatBar());
	ui->roomTree->header()->setStretchLastSection(false);
	ui->roomTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	ui->roomTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	ui->bannerFrame->hide();
	ui->replyFrame->hide();
	ui->chatBrowser->document()->setDocumentMargin(8);
	ui->chatBrowser->viewport()->installEventFilter(this);
	ui->chatBrowser->installEventFilter(this);
	mGifTimer = new QTimer(this);
	mGifTimer->setSingleShot(true);
	mGifTimer->setInterval(80);
	connect(mGifTimer, &QTimer::timeout, this, &BlueChatMainPage::updateGifPlayback);
	connect(ui->chatBrowser->verticalScrollBar(), &QScrollBar::valueChanged, this, &BlueChatMainPage::scheduleGifPlayback);
	applyChatFont(BlueChatSettings::chatFontSize());
	ui->previewIdChooser->loadIds(IDCHOOSER_ID_REQUIRED, RsGxsId());

	mRerenderTimer = new QTimer(this);
	mRerenderTimer->setSingleShot(true);
	mRerenderTimer->setInterval(80);
	connect(mRerenderTimer, &QTimer::timeout, this, &BlueChatMainPage::rerender);

	mTypingTimer = new QTimer(this);
	mTypingTimer->setInterval(1000);
	connect(mTypingTimer, &QTimer::timeout, this, &BlueChatMainPage::refreshTyping);
	mTypingTimer->start();

	mFileTimer = new QTimer(this);
	mFileTimer->setInterval(1000);
	connect(mFileTimer, &QTimer::timeout, this, &BlueChatMainPage::checkPendingFiles);

	// Service notifications (queued from RetroShare threads)
	connect(mNotify, &BlueChatNotify::roomListChanged, this, &BlueChatMainPage::onRoomListChanged);
	connect(mNotify, &BlueChatNotify::roomChanged, this, &BlueChatMainPage::onRoomChanged);
	connect(mNotify, &BlueChatNotify::membersChanged, this, &BlueChatMainPage::onMembersChanged);
	connect(mNotify, &BlueChatNotify::messageReceived, this, &BlueChatMainPage::onMessage);
	connect(mNotify, &BlueChatNotify::messageUpdated, this, &BlueChatMainPage::onMessageUpdated);
	connect(mNotify, &BlueChatNotify::errorReceived, this, &BlueChatMainPage::onError);
	connect(mNotify, &BlueChatNotify::typing, this, &BlueChatMainPage::onTyping);
	connect(mNotify, &BlueChatNotify::inviteReceived, this, &BlueChatMainPage::onInvite);
	connect(mNotify, &BlueChatNotify::publicRoomsChanged, this, &BlueChatMainPage::onPublicRoomsChanged);

	// Left panel
	connect(ui->createButton, &QToolButton::clicked, this, &BlueChatMainPage::createRoom);
	connect(ui->welcomeCreateButton, &QPushButton::clicked, this, &BlueChatMainPage::createRoom);
	connect(ui->joinButton, &QToolButton::clicked, this, [this]() { joinWithLink(); });
	connect(ui->welcomeJoinButton, &QPushButton::clicked, this, [this]() { joinWithLink(); });
	connect(ui->settingsButton, &QToolButton::clicked, this, &BlueChatMainPage::openSettings);
	connect(ui->filterEdit, &QLineEdit::textChanged, this, &BlueChatMainPage::fillRoomTree);
	connect(ui->roomTree, &QTreeWidget::itemSelectionChanged, this, &BlueChatMainPage::roomSelected);
	connect(ui->roomTree, &QTreeWidget::customContextMenuRequested, this, &BlueChatMainPage::roomContextMenu);

	// Room header
	connect(ui->inviteButton, &QToolButton::clicked, this, &BlueChatMainPage::inviteClicked);
	connect(ui->linkButton, &QToolButton::clicked, this, &BlueChatMainPage::copyLink);
	connect(ui->roomSettingsButton, &QToolButton::clicked, this, &BlueChatMainPage::roomSettingsClicked);
	connect(ui->membersButton, &QToolButton::toggled, ui->memberTree, &QWidget::setVisible);
	connect(ui->bannerButton, &QPushButton::clicked, this, &BlueChatMainPage::bannerClicked);
	connect(ui->topicLabel, &QLabel::linkActivated, this, [this](const QString &l) { anchorClicked(QUrl(l)); });

	QMenu *more = new QMenu(this);
	ui->moreButton->setMenu(more);
	connect(more, &QMenu::aboutToShow, this, [this, more]() {
		more->clear();
		if (mCurrentRoom.isEmpty()) return;
		const QString roomId = mCurrentRoom;
		if (!mCurrentInfo.hosted)
			more->addAction(themedIcon("join"), tr("Reconnect"), this, [roomId]() { rsBlueChat->reconnectRoom(ss(roomId)); });
		QAction *auto_ = more->addAction(tr("Join automatically"));
		auto_->setCheckable(true);
		auto_->setChecked(mCurrentInfo.autoJoin);
		auto_->setEnabled(!mCurrentInfo.hosted);
		connect(auto_, &QAction::toggled, this, [roomId](bool on) { rsBlueChat->setAutoJoin(ss(roomId), on); });
		more->addAction(tr("Copy room ID"), this, [roomId]() { QApplication::clipboard()->setText(roomId); });
		more->addSeparator();
		more->addAction(themedIcon("clear"), tr("Clear my history"), this, [this, roomId]() {
			if (QMessageBox::question(this, tr("Clear history"), tr("Remove the messages of this room from this computer?"))
			        == QMessageBox::Yes)
			{
				rsBlueChat->clearHistory(ss(roomId));
				if (roomId == mCurrentRoom) renderRoom(false);   // the room-changed signal doesn't redraw the messages
			}
		});
		more->addSeparator();
		more->addAction(themedIcon("leave"),
		                mCurrentInfo.hosted ? tr("Close room for everybody") : tr("Leave room"),
		                this, [this, roomId]() { leaveOrClose(roomId); });
	});

	// Chat area
	connect(ui->chatBrowser, &QTextBrowser::anchorClicked, this, &BlueChatMainPage::anchorClicked);
	connect(ui->chatBrowser, &QTextBrowser::customContextMenuRequested, this, &BlueChatMainPage::chatContextMenu);
	connect(ui->memberTree, &QTreeWidget::customContextMenuRequested, this, &BlueChatMainPage::memberContextMenu);
	connect(ui->memberTree, &QTreeWidget::itemDoubleClicked, this, &BlueChatMainPage::memberDoubleClicked);

	// Composer
	connect(ui->sendButton, &QToolButton::clicked, this, &BlueChatMainPage::sendCurrent);
	connect(ui->composer, &BlueChatComposer::sendRequested, this, &BlueChatMainPage::sendCurrent);
	connect(ui->composer, &BlueChatComposer::typingActivity, this, &BlueChatMainPage::composerTyping);
	connect(ui->composer, &BlueChatComposer::textChanged, this, &BlueChatMainPage::composerChanged);
	connect(ui->composer, &BlueChatComposer::imagePasted, this, &BlueChatMainPage::imagePasted);
	connect(ui->composer, &BlueChatComposer::historyUp, this, &BlueChatMainPage::historyUp);
	connect(ui->boldButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::toggleBold);
	connect(ui->italicButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::toggleItalic);
	connect(ui->underlineButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::toggleUnderline);
	connect(ui->strikeButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::toggleStrike);
	connect(ui->monoButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::toggleMono);
	connect(ui->codeButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::insertCode);
	connect(ui->clearFormatButton, &QToolButton::clicked, ui->composer, &BlueChatComposer::clearFormatting);
	connect(ui->colorButton, &QToolButton::clicked, this, &BlueChatMainPage::chooseColor);
	connect(ui->bgColorButton, &QToolButton::clicked, this, &BlueChatMainPage::chooseBgColor);
	connect(ui->emojiButton, &QToolButton::clicked, this, &BlueChatMainPage::showEmojiPicker);
	QMenu *attachMenu = new QMenu(this);
	mPictureAction = attachMenu->addAction(QIcon(":/bluechat/images/picture.svg"), tr("Send a picture..."), this, &BlueChatMainPage::sendPicture);
	mFileAction = attachMenu->addAction(QIcon(":/bluechat/images/attach.svg"), tr("Share a file..."), this, &BlueChatMainPage::shareFile);
	ui->attachButton->setMenu(attachMenu);
	connect(ui->replyCancelButton, &QToolButton::clicked, this, &BlueChatMainPage::cancelReply);

	// Preview (invitation / public room)
	connect(ui->previewJoinButton, &QPushButton::clicked, this, &BlueChatMainPage::previewJoin);
	connect(ui->previewDeclineButton, &QPushButton::clicked, this, &BlueChatMainPage::previewDecline);

	ui->stack->setCurrentWidget(ui->welcomePage);
	fillRoomTree();
}

BlueChatMainPage::~BlueChatMainPage()
{
	clearGifs();
	delete ui;
}

// QTextBrowser only shows the first frame of a GIF: play it with a QMovie and
// replace the image resource on every frame.
static const int MAX_LOADED_GIFS  = 40;  // movies kept (only the GIF bytes, no frames)
static const int MAX_PLAYING_GIFS = 8;   // animations running at the same time

void BlueChatMainPage::startGif(const QString &msgId, const QByteArray &data, const QUrl &url, const QSize &size)
{
	if (mGifs.contains(msgId)) return;
	if (mGifs.size() >= MAX_LOADED_GIFS)
	{
		GifAnim *oldest = mGifs.take(mGifOrder.takeFirst());
		if (oldest) { oldest->movie->stop(); delete oldest->movie; delete oldest->buffer; delete oldest; }
	}
	GifAnim *g = new GifAnim;
	g->data = data;
	g->buffer = new QBuffer(&g->data);
	g->buffer->open(QIODevice::ReadOnly);
	g->movie = new QMovie(g->buffer, QByteArray("gif"));
	// No frame cache: frames are decoded one at a time, straight at display size.
	g->movie->setCacheMode(QMovie::CacheNone);
	g->movie->setScaledSize(size);
	g->url = url;
	g->size = size;
	if (!g->movie->isValid() || g->movie->frameCount() == 1)
	{
		delete g->movie; delete g->buffer; delete g;
		return;
	}
	connect(g->movie, &QMovie::frameChanged, this, [this, g](int) {
		ui->chatBrowser->document()->addResource(QTextDocument::ImageResource, g->url, QVariant(g->movie->currentImage()));
		ui->chatBrowser->viewport()->update();
	});
	mGifs.insert(msgId, g);
	mGifOrder << msgId;
	scheduleGifPlayback();   // started by updateGifPlayback() if visible
}

void BlueChatMainPage::clearGifs()
{
	for (GifAnim *g : mGifs)
	{
		g->movie->stop();
		delete g->movie;
		delete g->buffer;
		delete g;
	}
	mGifs.clear();
	mGifOrder.clear();
}

void BlueChatMainPage::scheduleGifPlayback()
{
	if (mGifTimer && !mGifTimer->isActive()) mGifTimer->start();
}

void BlueChatMainPage::updateGifPlayback()
{
	if (mGifs.isEmpty()) return;
	const bool pageShown = isVisible() && !window()->isMinimized();

	// Which GIF images are inside the visible part of the chat?
	QSet<QString> visible;
	if (pageShown)
	{
		QHash<QString, QString> byUrl;   // url -> msgId
		for (auto it = mGifs.constBegin(); it != mGifs.constEnd(); ++it) byUrl.insert(it.value()->url.toString(), it.key());
		const QRect view = ui->chatBrowser->viewport()->rect();
		QTextDocument *doc = ui->chatBrowser->document();
		for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
		{
			for (QTextBlock::iterator f = b.begin(); !f.atEnd(); ++f)
			{
				const QTextFragment frag = f.fragment();
				if (!frag.isValid() || !frag.charFormat().isImageFormat()) continue;
				const QTextImageFormat img = frag.charFormat().toImageFormat();
				auto hit = byUrl.constFind(img.name());
				if (hit == byUrl.constEnd()) continue;
				QTextCursor c(doc);
				c.setPosition(frag.position());
				const QRect r = ui->chatBrowser->cursorRect(c);
				const QRect imgRect(r.left(), r.bottom() - int(img.height()), int(img.width()), int(img.height()) + r.height());
				if (imgRect.intersects(view)) visible.insert(hit.value());
			}
		}
	}

	// Newest visible ones play, the rest pause (keeping their current frame).
	int playing = 0;
	for (int i = mGifOrder.size() - 1; i >= 0; --i)
	{
		GifAnim *g = mGifs.value(mGifOrder.at(i));
		if (!g) continue;
		const bool play = visible.contains(mGifOrder.at(i)) && playing < MAX_PLAYING_GIFS;
		if (play)
		{
			++playing;
			if (g->movie->state() == QMovie::NotRunning) g->movie->start();
			else if (g->movie->state() == QMovie::Paused) g->movie->setPaused(false);
		}
		else if (g->movie->state() == QMovie::Running)
			g->movie->setPaused(true);
	}
}

UserNotify *BlueChatMainPage::createUserNotify(QObject *parent)
{
	return new BlueChatUserNotify(this, parent);
}

void BlueChatMainPage::hideEvent(QHideEvent *e)
{
	MainPage::hideEvent(e);
	updateGifPlayback();   // pauses everything
}

void BlueChatMainPage::changeEvent(QEvent *e)
{
	MainPage::changeEvent(e);
	// Hidden (or still being built): showEvent() does it.
	if (isVisible() && (e->type() == QEvent::StyleChange || e->type() == QEvent::PaletteChange)) updateIcons();
}

void BlueChatMainPage::showEvent(QShowEvent *e)
{
	MainPage::showEvent(e);
	updateIcons();   // style sheets set the palette when the page is shown
	// Follow minimize / restore of the RetroShare window.
	if (window() != mWatchedWindow)
	{
		if (mWatchedWindow) mWatchedWindow->removeEventFilter(this);
		mWatchedWindow = window();
		mWatchedWindow->installEventFilter(this);
	}
	scheduleGifPlayback();
	if (!mCurrentRoom.isEmpty())
	{
		rsBlueChat->markRead(ss(mCurrentRoom));
		ui->composer->setFocus();
	}
}

static double defaultChatFontSize()
{
	const QFont app = QApplication::font();
	const double pt = app.pointSizeF() > 0 ? app.pointSizeF() : 9.0;
	return qRound(pt * 1.2 * 2) / 2.0;   // 1.2 x the window font, in half points
}

void BlueChatMainPage::applyChatFont(double pt)
{
	if (pt <= 0) pt = defaultChatFontSize();
	pt = qBound(6.0, pt, 48.0);
	QFont f = ui->chatBrowser->font();
	if (qFuzzyCompare(f.pointSizeF(), pt)) return;
	f.setPointSizeF(pt);
	ui->chatBrowser->setFont(f);
	ui->chatBrowser->document()->setDefaultFont(f);
	renderRoom(true);   // emoji size and the time column depend on the font
}

bool BlueChatMainPage::eventFilter(QObject *obj, QEvent *ev)
{
	if (obj == mWatchedWindow && ev->type() == QEvent::WindowStateChange)
		scheduleGifPlayback();
	if (obj == ui->chatBrowser->viewport() && ev->type() == QEvent::Resize)
		scheduleGifPlayback();
	// Ctrl + mouse wheel zooms the chat, Ctrl+0 goes back to the default size.
	// The size is saved, so it is kept after a restart.
	if (obj == ui->chatBrowser->viewport() && ev->type() == QEvent::Wheel)
	{
		QWheelEvent *we = static_cast<QWheelEvent*>(ev);
		if (we->modifiers() & Qt::ControlModifier)
		{
			const int delta = we->angleDelta().y();
			if (delta != 0)
			{
				const double pt = ui->chatBrowser->font().pointSizeF() + (delta > 0 ? 1.0 : -1.0);
				applyChatFont(pt);
				BlueChatSettings::setChatFontSize(ui->chatBrowser->font().pointSizeF());
			}
			return true;
		}
	}
	if (obj == ui->chatBrowser && ev->type() == QEvent::KeyPress)
	{
		QKeyEvent *ke = static_cast<QKeyEvent*>(ev);
		if (ke->modifiers() & Qt::ControlModifier)
		{
			const double cur = ui->chatBrowser->font().pointSizeF();
			double pt = -1;
			if (ke->key() == Qt::Key_0) pt = 0;
			else if (ke->key() == Qt::Key_Plus || ke->key() == Qt::Key_Equal) pt = cur + 1;
			else if (ke->key() == Qt::Key_Minus) pt = cur - 1;
			if (pt >= 0)
			{
				applyChatFont(pt);
				BlueChatSettings::setChatFontSize(pt == 0 ? 0.0 : ui->chatBrowser->font().pointSizeF());
				return true;
			}
		}
	}
	// Keep the view at the bottom when the browser is resized.
	if (obj == ui->chatBrowser->viewport() && ev->type() == QEvent::Resize)
	{
		QScrollBar *sb = ui->chatBrowser->verticalScrollBar();
		const bool atBottom = sb->value() >= sb->maximum() - 4;
		if (atBottom) QTimer::singleShot(0, this, [sb]() { sb->setValue(sb->maximum()); });
	}
	return MainPage::eventFilter(obj, ev);
}

bool BlueChatMainPage::isDark() const
{
	return palette().color(QPalette::Base).lightness() < 128;
}

// The icons are dark gray lines. On a dark theme the gray is replaced with a
// light one, the other colors (red, orange, blue...) stay.
QIcon BlueChatMainPage::themedIcon(const QString &name) const
{
	const QString path = ":/bluechat/images/" + name + ".svg";
	if (!isDark()) return QIcon(path);

	static QHash<QString, QIcon> cache;
	auto it = cache.constFind(name);
	if (it != cache.constEnd()) return it.value();

	QFile f(path);
	if (!f.open(QIODevice::ReadOnly)) return QIcon(path);
	QByteArray svg = f.readAll();
	svg.replace("#4a5868", "#d5dde6");
	QIcon icon;
	for (int side : {16, 20, 22, 24, 32, 40, 48, 64})
	{
		QBuffer buffer(&svg);
		buffer.open(QIODevice::ReadOnly);
		QImageReader reader(&buffer, "svg");
		reader.setScaledSize(QSize(side, side));
		const QImage img = reader.read();
		if (!img.isNull()) icon.addPixmap(QPixmap::fromImage(img));
	}
	if (icon.isNull()) return QIcon(path);
	cache.insert(name, icon);
	return icon;
}

// The icons of the .ui file, for a light or a dark theme.
void BlueChatMainPage::updateIcons()
{
	const int dark = isDark() ? 1 : 0;
	if (dark == mIconsDark) return;
	const bool first = mIconsDark < 0;
	mIconsDark = dark;

	ui->createButton->setIcon(themedIcon("add"));
	ui->joinButton->setIcon(themedIcon("join"));
	ui->settingsButton->setIcon(themedIcon("settings"));
	ui->welcomeCreateButton->setIcon(themedIcon("add"));
	ui->welcomeJoinButton->setIcon(themedIcon("join"));
	ui->previewJoinButton->setIcon(themedIcon("join"));
	ui->inviteButton->setIcon(themedIcon("invite"));
	ui->linkButton->setIcon(themedIcon("link"));
	ui->roomSettingsButton->setIcon(themedIcon("admin"));
	ui->membersButton->setIcon(themedIcon("members"));
	ui->moreButton->setIcon(themedIcon("more"));
	ui->colorButton->setIcon(themedIcon("color"));
	ui->bgColorButton->setIcon(themedIcon("highlight"));
	ui->clearFormatButton->setIcon(themedIcon("clear"));
	ui->emojiButton->setIcon(themedIcon("emoji"));
	ui->attachButton->setIcon(themedIcon("attach"));
	mPictureAction->setIcon(themedIcon("picture"));
	mFileAction->setIcon(themedIcon("attach"));

	// Nicknames, room icons and message backgrounds depend on the theme too.
	if (first && !dark) return;
	fillRoomTree();
	scheduleRerender();
}

/*****************************************************************************
 * Room list
 *****************************************************************************/

QIcon BlueChatMainPage::roomIcon(const QString &roomId, bool active) const
{
	QPixmap pm(36, 36);
	pm.fill(Qt::transparent);
	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);
	p.setRenderHint(QPainter::TextAntialiasing);
	QColor c(qs(nickColor(ss(roomId), isDark())));
	if (!active) c = QColor(140, 140, 140);
	QFont f = font();
	f.setBold(true);
	f.setPixelSize(30);
	p.setFont(f);
	p.setPen(c);
	// "#" is narrower than the square icon: keep it at the right edge so the
	// gap to the room name is small (the free space goes to the left).
	p.drawText(pm.rect().adjusted(0, 0, -2, 0), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("#"));
	return QIcon(pm);
}

void BlueChatMainPage::fillRoomTree()
{
	mRoomTreeUpdating = true;
	QString selectedId;
	int selectedKind = -1;
	if (QTreeWidgetItem *cur = ui->roomTree->currentItem())
	{
		selectedId = cur->data(0, ROLE_ID).toString();
		selectedKind = cur->data(0, ROLE_KIND).toInt();
	}
	const QString filter = ui->filterEdit->text().trimmed();
	ui->roomTree->clear();

	auto group = [this](const QString &title) {
		QTreeWidgetItem *g = new QTreeWidgetItem(ui->roomTree);
		g->setText(0, title);
		g->setData(0, ROLE_KIND, KIND_GROUP);
		g->setFlags(Qt::ItemIsEnabled);
		QFont f = g->font(0);
		f.setBold(true);
		f.setPointSizeF(f.pointSizeF() * 0.9);
		g->setFont(0, f);
		g->setForeground(0, QBrush(QColor(128, 128, 128)));
		g->setFirstColumnSpanned(true);
		return g;
	};

	std::list<BlueChatRoomInfo> rooms;
	rsBlueChat->getRooms(rooms);
	rooms.sort([](const BlueChatRoomInfo &a, const BlueChatRoomInfo &b) {
		return QString::compare(qs(a.state.name), qs(b.state.name), Qt::CaseInsensitive) < 0; });

	QTreeWidgetItem *hostedGroup = nullptr, *joinedGroup = nullptr;
	QTreeWidgetItem *toSelect = nullptr;
	unsigned int notifications = 0;
	QFont roomFont = ui->roomTree->font();
	roomFont.setPointSizeF(roomFont.pointSizeF() * 1.25);
	{
		const int side = qMax(20, int(QFontMetricsF(roomFont).height() * 1.3));
		ui->roomTree->setIconSize(QSize(side, side));
	}
	for (const BlueChatRoomInfo &r : rooms)
	{
		const QString name = qs(r.state.name);
		if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive)) continue;
		QTreeWidgetItem *&g = r.mine ? hostedGroup : joinedGroup;
		if (!g) g = group(r.mine ? tr("MY ROOMS") : tr("ROOMS"));
		QTreeWidgetItem *it = new QTreeWidgetItem(g);
		it->setFont(0, roomFont);
		it->setFont(1, roomFont);
		const bool active = r.hosted || r.status == BlueChatRoomStatus::Joined;
		it->setText(0, name);
		it->setIcon(0, roomIcon(qs(r.roomId), active));
		it->setData(0, ROLE_KIND, KIND_ROOM);
		it->setData(0, ROLE_ID, qs(r.roomId));
		QString tip = QString("<b>%1</b><br/>%2<br/>%3").arg(esc(name),
		        esc(qs(stripFormatting(r.state.topic))).left(200),
		        r.hosted ? tr("You own this room") : esc(BlueChatCore::text(r.statusText)));
		it->setToolTip(0, tip);
		if (!active) it->setForeground(0, QBrush(QColor(140, 140, 140)));
		if (r.mentions)
		{
			it->setText(1, QString("@%1").arg(r.mentions));
			it->setForeground(1, QBrush(QColor(220, 50, 50)));
		}
		else if (r.unread)
			it->setText(1, QString::number(r.unread));
		if (r.unread)
		{
			QFont f = it->font(0);
			f.setBold(true);
			it->setFont(0, f);
			it->setFont(1, f);
			notifications += r.unread;   // count unread messages, not rooms
		}
		if (selectedKind == KIND_ROOM && selectedId == qs(r.roomId)) toSelect = it;
	}

	std::list<BlueChatInvite> invites;
	rsBlueChat->getInvites(invites);
	QTreeWidgetItem *inviteGroup = nullptr;
	for (const BlueChatInvite &i : invites)
	{
		if (!inviteGroup) inviteGroup = group(tr("INVITATIONS"));
		QTreeWidgetItem *it = new QTreeWidgetItem(inviteGroup);
		it->setFont(0, roomFont);
		it->setFont(1, roomFont);
		it->setText(0, qs(i.info.name));
		it->setIcon(0, themedIcon("invite"));
		it->setData(0, ROLE_KIND, KIND_INVITE);
		it->setData(0, ROLE_ID, qs(i.info.roomId));
		it->setToolTip(0, plainToolTip(tr("Invited by %1").arg(qs(i.info.inviterNick))));
		it->setText(1, QStringLiteral("•"));
		if (selectedKind == KIND_INVITE && selectedId == qs(i.info.roomId)) toSelect = it;
		++notifications;
	}

	std::vector<PublicRoom> pub;
	rsBlueChat->getPublicRooms(pub);
	std::sort(pub.begin(), pub.end(), [](const PublicRoom &a, const PublicRoom &b) { return a.members > b.members; });
	QTreeWidgetItem *pubGroup = nullptr;
	for (const PublicRoom &p : pub)
	{
		BlueChatRoomInfo known;
		if (rsBlueChat->getRoom(p.roomId, known)) continue;
		const QString name = qs(p.name);
		if (!filter.isEmpty() && !name.contains(filter, Qt::CaseInsensitive)) continue;
		if (!pubGroup) pubGroup = group(tr("DISCOVER (FROM FRIENDS)"));
		QTreeWidgetItem *it = new QTreeWidgetItem(pubGroup);
		it->setFont(0, roomFont);
		it->setFont(1, roomFont);
		it->setText(0, name);
		it->setIcon(0, roomIcon(qs(p.roomId), false));
		it->setText(1, QString::number(p.members));
		it->setData(0, ROLE_KIND, KIND_PUBLIC);
		it->setData(0, ROLE_ID, qs(p.roomId));
		it->setData(0, ROLE_HOST, qs(p.hostId));
		it->setToolTip(0, QString("<b>%1</b><br/>%2<br/>%3").arg(esc(name), esc(qs(p.topic)),
		        tr("%1 members, modes %2").arg(p.members).arg(qs(modeString(p.modes)))));
		if (selectedKind == KIND_PUBLIC && selectedId == qs(p.roomId)) toSelect = it;
	}

	ui->roomTree->expandAll();
	if (toSelect) ui->roomTree->setCurrentItem(toSelect);
	mRoomTreeUpdating = false;

	if (notifications != mNotificationCount)
	{
		mNotificationCount = notifications;
		emit notificationCountChanged();
	}
}

void BlueChatMainPage::updateNotificationCount()
{
	fillRoomTree();
}

void BlueChatMainPage::roomSelected()
{
	if (mRoomTreeUpdating) return;
	QTreeWidgetItem *it = ui->roomTree->currentItem();
	if (!it) return;
	const int kind = it->data(0, ROLE_KIND).toInt();
	const QString id = it->data(0, ROLE_ID).toString();
	if (kind == KIND_ROOM) showRoom(id);
	else if (kind == KIND_INVITE || kind == KIND_PUBLIC) showPreview(kind, id);
}

void BlueChatMainPage::roomContextMenu(const QPoint &pos)
{
	// Creating and joining rooms have their own buttons, the menu is only for a room.
	QTreeWidgetItem *it = ui->roomTree->itemAt(pos);
	if (!it || it->data(0, ROLE_KIND).toInt() != KIND_ROOM) return;
	const QString roomId = it->data(0, ROLE_ID).toString();
	BlueChatRoomInfo info;
	if (!rsBlueChat->getRoom(ss(roomId), info)) return;

	QMenu menu(this);
	if (info.myRole >= Role::Moderator)   // same as the button in the room header
	{
		menu.addAction(themedIcon("admin"), tr("Administrate the room"), this, [this, roomId]() {
			RoomSettingsDialog dlg(this, roomId);
			dlg.exec(); });
		menu.addSeparator();
	}
	menu.addAction(themedIcon("link"), tr("Copy room link"), this, [roomId]() {
		QApplication::clipboard()->setText(qs(rsBlueChat->roomLink(ss(roomId)))); });
	if (!info.hosted)
		menu.addAction(tr("Reconnect"), this, [roomId]() { rsBlueChat->reconnectRoom(ss(roomId)); });
	menu.addAction(themedIcon("leave"), info.hosted ? tr("Close room for everybody") : tr("Leave room"),
	               this, [this, roomId]() { leaveOrClose(roomId); });
	menu.exec(ui->roomTree->viewport()->mapToGlobal(pos));
}

void BlueChatMainPage::leaveOrClose(const QString &roomId)
{
	BlueChatRoomInfo info;
	if (!rsBlueChat->getRoom(ss(roomId), info)) return;
	if (info.hosted)
	{
		if (BlueChatSafe::plainBox(this, QMessageBox::Warning, tr("Close room"),
		        tr("Close \"%1\" for everybody? Members will be disconnected and the room will be deleted.")
		        .arg(qs(info.state.name)), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
			return;
		rsBlueChat->deleteRoom(ss(roomId));
	}
	else
	{
		QString text = tr("Leave \"%1\"?").arg(qs(info.state.name));
		if (info.mine)
			text += "\n\n" + tr("You own this room with another identity. It stays in your list and you continue there as the owner.");
		if (BlueChatSafe::plainBox(this, QMessageBox::Question, tr("Leave room"), text, QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
			return;
		rsBlueChat->leaveRoom(ss(roomId));
		if (rsBlueChat->getRoom(ss(roomId), info)) return;   // still there, as the owner
	}
	if (mCurrentRoom == roomId)
	{
		mCurrentRoom.clear();
		ui->stack->setCurrentWidget(ui->welcomePage);
	}
}

void BlueChatMainPage::showPreview(int kind, const QString &roomId)
{
	mPreviewKind = kind;
	mPreviewRoom = roomId;
	mCurrentRoom.clear();
	ui->previewPasswordEdit->clear();
	if (kind == KIND_INVITE)
	{
		std::list<BlueChatInvite> invites;
		rsBlueChat->getInvites(invites);
		for (const BlueChatInvite &i : invites)
		{
			if (qs(i.info.roomId) != roomId) continue;
			ui->previewKindLabel->setText(tr("Invitation from %1").arg(qs(i.info.inviterNick)));
			ui->previewTitleLabel->setText(qs(i.info.name));
			ui->previewTopicLabel->setText(renderText(i.info.topic, QString()));
			ui->previewInfoLabel->setText(tr("%1 members · modes %2 · host %3")
			        .arg(i.info.members).arg(qs(modeString(i.info.modes))).arg(qs(i.info.hostId)));
			ui->previewIdChooser->setChosenId(i.toId);
			ui->previewPasswordEdit->setVisible(i.info.modes & MODE_KEY);
			ui->previewPasswordLabel->setVisible(i.info.modes & MODE_KEY);
			ui->previewDeclineButton->show();
		}
	}
	else
	{
		std::vector<PublicRoom> pub;
		rsBlueChat->getPublicRooms(pub);
		for (const PublicRoom &p : pub)
		{
			if (qs(p.roomId) != roomId) continue;
			ui->previewKindLabel->setText(p.hops <= 1 ? tr("Public room announced by a friend")
			                                          : tr("Public room announced by a friend of a friend"));
			ui->previewTitleLabel->setText(qs(p.name));
			ui->previewTopicLabel->setText(esc(qs(p.topic)));
			ui->previewInfoLabel->setText(tr("%1 members · modes %2 · features: %3 · host %4")
			        .arg(p.members).arg(qs(modeString(p.modes))).arg(BlueChatCore::features(p.features)).arg(qs(p.hostId)));
			const RsGxsId def = rsBlueChat->defaultIdentity();
			if (!def.isNull()) ui->previewIdChooser->setChosenId(def);
			ui->previewPasswordEdit->setVisible(p.modes & MODE_KEY);
			ui->previewPasswordLabel->setVisible(p.modes & MODE_KEY);
			ui->previewDeclineButton->hide();
		}
	}
	ui->stack->setCurrentWidget(ui->previewPage);
}

void BlueChatMainPage::previewJoin()
{
	RsGxsId own;
	if (ui->previewIdChooser->getChosenId(own) != GxsIdChooser::KnowId || own.isNull())
	{
		QMessageBox::warning(this, tr("BlueChat"), tr("Please choose one of your identities."));
		return;
	}
	std::string error;
	bool ok;
	const QString roomId = mPreviewRoom;
	if (!JoinRoomDialog::confirmIdentitySwitch(this, roomId, own)) return;
	if (mPreviewKind == KIND_INVITE)
	{
		std::list<BlueChatInvite> invites;
		rsBlueChat->getInvites(invites);
		RsGxsId host;
		for (const BlueChatInvite &i : invites) if (qs(i.info.roomId) == roomId) host = RsGxsId(i.info.hostId);
		ok = rsBlueChat->joinRoom(ss(roomId), host, own, ss(ui->previewPasswordEdit->text()), error);
	}
	else
	{
		std::vector<PublicRoom> pub;
		rsBlueChat->getPublicRooms(pub);
		RsGxsId host;
		for (const PublicRoom &p : pub) if (qs(p.roomId) == roomId) host = RsGxsId(p.hostId);
		ok = rsBlueChat->joinRoom(ss(roomId), host, own, ss(ui->previewPasswordEdit->text()), error);
	}
	if (!ok) { BlueChatSafe::plainBox(this, QMessageBox::Warning, tr("BlueChat"), BlueChatCore::text(error)); return; }
	fillRoomTree();
	showRoom(roomId);
}

void BlueChatMainPage::previewDecline()
{
	rsBlueChat->declineInvite(ss(mPreviewRoom));
	mPreviewRoom.clear();
	ui->stack->setCurrentWidget(ui->welcomePage);
	fillRoomTree();
}

/*****************************************************************************
 * Current room
 *****************************************************************************/

void BlueChatMainPage::showRoom(const QString &roomId)
{
	BlueChatRoomInfo info;
	if (!rsBlueChat->getRoom(ss(roomId), info))
	{
		ui->stack->setCurrentWidget(ui->welcomePage);
		return;
	}
	const bool changed = mCurrentRoom != roomId;
	mCurrentRoom = roomId;
	mCurrentInfo = info;
	if (changed)
	{
		mRevealedSpoilers.clear();
		cancelReply();
		ui->typingLabel->clear();
	}
	ui->stack->setCurrentWidget(ui->roomPage);
	updateHeader(info);
	fillMembers(info);
	updateComposerState(info);
	renderRoom(!changed);
	rsBlueChat->markRead(ss(roomId));

	// select it in the tree
	for (int g = 0; g < ui->roomTree->topLevelItemCount(); ++g)
	{
		QTreeWidgetItem *grp = ui->roomTree->topLevelItem(g);
		for (int i = 0; i < grp->childCount(); ++i)
			if (grp->child(i)->data(0, ROLE_KIND).toInt() == KIND_ROOM && grp->child(i)->data(0, ROLE_ID).toString() == roomId
			        && ui->roomTree->currentItem() != grp->child(i))
			{
				mRoomTreeUpdating = true;
				ui->roomTree->setCurrentItem(grp->child(i));
				mRoomTreeUpdating = false;
			}
	}
	if (changed) ui->composer->setFocus();
}

void BlueChatMainPage::updateHeader(const BlueChatRoomInfo &info)
{
	ui->roomNameLabel->setText(qs(info.state.name));   // plain text label
	ui->roomIconLabel->setPixmap(roomIcon(qs(info.roomId), true).pixmap(36, 36));
	const QString topic = info.state.topic.empty() ? QString("<i style='color:gray'>%1</i>").arg(tr("No topic"))
	                                               : renderText(info.state.topic, QString());
	ui->topicLabel->setText(topic);
	if (!info.state.topicBy.empty() && info.state.topicTs)
		ui->topicLabel->setToolTip(tr("Set by %1 on %2").arg(shortId(info.state.topicBy),
		        QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(info.state.topicTs)), QLocale::ShortFormat)));

	ui->roomSettingsButton->setVisible(info.myRole >= Role::Moderator);
	ui->inviteButton->setEnabled(canInvite(info.state, info.myRole));

	const bool connected = info.hosted || info.status == BlueChatRoomStatus::Joined;
	if (connected)
		ui->bannerFrame->hide();
	else
	{
		ui->bannerLabel->setText(BlueChatCore::text(info.statusText.empty() ? std::string("Connecting...") : info.statusText));
		ui->bannerButton->setVisible(info.status != BlueChatRoomStatus::Connecting);
		ui->bannerButton->setText(info.status == BlueChatRoomStatus::Removed || info.status == BlueChatRoomStatus::Rejected
		                          ? tr("Try again") : tr("Reconnect"));
		ui->bannerFrame->show();
	}
}

void BlueChatMainPage::updateComposerState(const BlueChatRoomInfo &info)
{
	const bool connected = info.hosted || info.status == BlueChatRoomStatus::Joined;
	ErrorCode why = ErrorCode::None;
	const bool may = canPost(info.state, info.ownId.toStdString(), quint64(QDateTime::currentSecsSinceEpoch()), &why);
	ui->composerFrame->setEnabled(connected && may);
	if (!connected) ui->composer->setPlaceholderText(tr("Not connected to the room"));
	else if (why == ErrorCode::Muted) ui->composer->setPlaceholderText(tr("You are muted in this room"));
	else if (why == ErrorCode::Moderated) ui->composer->setPlaceholderText(tr("The room is moderated (+m): only voiced members can talk"));
	else ui->composer->setPlaceholderText(tr("Message #%1   (Enter sends, Shift+Enter new line, Tab completes nicknames, %2)")
	                                      .arg(qs(info.state.name), QStringLiteral("/help")));

	const bool colors = info.state.hasFeature(FEAT_COLORS) && !info.state.hasMode(MODE_NO_COLORS);
	ui->colorButton->setVisible(colors);
	ui->bgColorButton->setVisible(colors);
	ui->composer->setColorsAllowed(colors);
	// Always listed, greyed out when the room admins disabled the feature.
	const bool pictures = info.state.hasFeature(FEAT_PICTURES);
	const bool files = info.state.hasFeature(FEAT_FILES);
	mPictureAction->setEnabled(pictures);
	mPictureAction->setText(pictures ? tr("Send a picture...") : tr("Send a picture (disabled in this room)"));
	mFileAction->setEnabled(files);
	mFileAction->setText(files ? tr("Share a file...") : tr("Share a file (disabled in this room)"));
	ui->attachButton->setToolTip(tr("Send a picture or share a file. You can also paste a picture with Ctrl+V."));
	ui->emojiButton->setVisible(info.state.hasFeature(FEAT_EMOJI) || info.state.hasFeature(FEAT_STICKERS));

	QStringList nicks;
	for (const MemberInfo &m : info.members) nicks << qs(m.nick);
	ui->composer->setNickCompletions(nicks);
}

void BlueChatMainPage::fillMembers(const BlueChatRoomInfo &info)
{
	ui->memberTree->clear();
	const Role order[] = { Role::Owner, Role::Admin, Role::Moderator, Role::Voice, Role::Member };
	const QString titles[] = { tr("OWNER"), tr("ADMINS"), tr("MODERATORS"), tr("VOICE"), tr("MEMBERS") };
	for (int r = 0; r < 5; ++r)
	{
		std::vector<MemberInfo> list;
		for (const MemberInfo &m : info.members) if (m.role == order[r]) list.push_back(m);
		if (list.empty()) continue;
		std::sort(list.begin(), list.end(), [](const MemberInfo &a, const MemberInfo &b) {
			return QString::compare(qs(a.nick), qs(b.nick), Qt::CaseInsensitive) < 0; });
		QTreeWidgetItem *g = new QTreeWidgetItem(ui->memberTree);
		g->setText(0, QString("%1 — %2").arg(titles[r]).arg(list.size()));
		g->setFlags(Qt::ItemIsEnabled);
		QFont f = g->font(0);
		f.setBold(true);
		f.setPointSizeF(f.pointSizeF() * 0.85);
		g->setFont(0, f);
		g->setForeground(0, QBrush(QColor(128, 128, 128)));
		for (const MemberInfo &m : list)
		{
			QTreeWidgetItem *it = new QTreeWidgetItem(g);
			const QString nick = qs(m.nick);
			it->setText(0, qs(rolePrefix(m.role)) + nick);
			it->setIcon(0, QIcon(QPixmap::fromImage(avatarFor(qs(m.id), nick))));
			it->setData(0, ROLE_ID, qs(m.id));
			it->setData(0, ROLE_HOST, nick);
			it->setToolTip(0, plainToolTip(tr("%1\n%2\nRole: %3%4").arg(nick, qs(m.id), BlueChatCore::role(m.role),
			                                                            m.muted ? tr("\nMuted") : QString())));
			it->setForeground(0, QBrush(m.muted ? QColor(150, 150, 150) : QColor(qs(nickColor(m.id, isDark())))));
			// Readable nicknames: 20% bigger than the list font, bold for ourselves.
			QFont nf = ui->memberTree->font();
			nf.setPointSizeF(nf.pointSizeF() * 1.2);
			nf.setBold(m.id == info.ownId.toStdString());
			it->setFont(0, nf);
		}
	}
	ui->memberTree->expandAll();
}

/*****************************************************************************
 * Message rendering
 *****************************************************************************/

QImage BlueChatMainPage::avatarFor(const QString &id, const QString &nick)
{
	auto cached = mAvatarCache.find(id);
	if (cached != mAvatarCache.end()) return cached.value();

	QImage img;
	RsIdentityDetails d;
	if (rsIdentity && rsIdentity->getIdDetails(RsGxsId(ss(id)), d) && d.mAvatar.mSize > 0)
		img = BlueChatSafe::readImage(QByteArray(reinterpret_cast<const char*>(d.mAvatar.mData), int(d.mAvatar.mSize)));

	QImage out(64, 64, QImage::Format_ARGB32_Premultiplied);
	out.fill(Qt::transparent);
	QPainter p(&out);
	p.setRenderHint(QPainter::Antialiasing);
	QPainterPath clip;
	clip.addEllipse(0, 0, 64, 64);
	p.setClipPath(clip);
	if (!img.isNull())
		p.drawImage(QRect(0, 0, 64, 64), img.scaled(64, 64, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
	else
	{
		// No avatar: the same identicon RetroShare shows for this identity in chat rooms.
		const QPixmap identicon = GxsIdDetails::makeDefaultIcon(RsGxsId(ss(id)), GxsIdDetails::LARGE);
		if (!identicon.isNull())
			p.drawPixmap(QRect(0, 0, 64, 64), identicon);
		else
		{
			p.fillRect(out.rect(), QColor(qs(nickColor(ss(id), false))));
			QFont f = font();
			f.setBold(true);
			f.setPixelSize(30);
			p.setFont(f);
			p.setPen(Qt::white);
			p.drawText(out.rect(), Qt::AlignCenter, nick.isEmpty() ? QStringLiteral("?") : nick.left(1).toUpper());
		}
	}
	p.end();
	if (!d.mNickname.empty() || !img.isNull()) mAvatarCache.insert(id, out);   // retried until the identity is loaded
	return out;
}

/* Emoji are drawn at the text size by default, which looks tiny next to the
 * other clients: wrap them in a bigger span. A message made only of a few
 * emoji is shown "jumbo", like in other messengers. */
static bool isEmojiBase(uint c)
{
	return (c >= 0x1F000 && c <= 0x1FAFF) || (c >= 0x2600 && c <= 0x27BF)
	        || (c >= 0x2300 && c <= 0x23FF) || (c >= 0x2B00 && c <= 0x2BFF)
	        || c == 0x00A9 || c == 0x00AE || c == 0x203C || c == 0x2049 || c == 0x2122
	        || c == 0x2139 || (c >= 0x2194 && c <= 0x21AA) || c == 0x3030 || c == 0x303D;
}

static bool isEmojiJoiner(uint c)   // parts that stay with the previous emoji
{
	return c == 0x200D || c == 0xFE0F || c == 0xFE0E || c == 0x20E3
	        || (c >= 0x1F3FB && c <= 0x1F3FF) || (c >= 0xE0020 && c <= 0xE007F);
}

static uint codePointAt(const QString &s, int i, int &len)
{
	const QChar c = s.at(i);
	if (c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate())
	{
		len = 2;
		return QChar::surrogateToUcs4(c, s.at(i + 1));
	}
	len = 1;
	return c.unicode();
}

// Number of emoji if the text is only emoji and spaces, 0 otherwise.
static int emojiOnlyCount(const QString &text)
{
	int count = 0;
	for (int i = 0; i < text.size();)
	{
		int len;
		const uint c = codePointAt(text, i, len);
		i += len;
		if (QChar::isSpace(c) || isEmojiJoiner(c)) continue;
		if (!isEmojiBase(c)) return 0;
		// a ZWJ sequence counts as one emoji
		if (!(i - len >= 1 && text.at(i - len - 1).unicode() == 0x200D)) ++count;
	}
	return count;
}

static QString enlargeEmoji(const QString &html, int px)
{
	QString out;
	out.reserve(html.size() + 64);
	const QString open = QString("<span style='font-size:%1px'>").arg(px);
	bool inTag = false, inSpan = false;
	for (int i = 0; i < html.size();)
	{
		int len;
		const uint c = codePointAt(html, i, len);
		const QString piece = html.mid(i, len);
		i += len;
		if (inTag) { out += piece; if (c == '>') inTag = false; continue; }
		const bool emoji = isEmojiBase(c) || (inSpan && isEmojiJoiner(c));
		if (emoji && !inSpan) { out += open; inSpan = true; }
		else if (!emoji && inSpan) { out += "</span>"; inSpan = false; }
		if (c == '<') inTag = true;
		out += piece;
	}
	if (inSpan) out += "</span>";
	return out;
}

QString BlueChatMainPage::renderText(const std::string &text, const QString &msgId, bool *mention)
{
	RenderOptions o;
	o.features = mCurrentInfo.state.roomId.empty() ? 0xFFFFFFFF : mCurrentInfo.state.features;
	o.colors = !mCurrentInfo.state.hasMode(MODE_NO_COLORS) && (o.features & FEAT_COLORS);
	o.darkTheme = isDark();
	o.revealSpoilers = !msgId.isEmpty() && mRevealedSpoilers.contains(msgId);
	if (!msgId.isEmpty()) o.spoilerHref = "bcspoiler:" + ss(msgId);
	if (!mCurrentInfo.ownId.isNull() && rsIdentity)
	{
		RsIdentityDetails d;
		if (rsIdentity->getIdDetails(mCurrentInfo.ownId, d)) o.ownNick = d.mNickname;
	}
	const QString html = qs(renderToHtml(text, o, mention));
	const int base = QFontInfo(ui->chatBrowser->font()).pixelSize();
	const int n = emojiOnlyCount(qs(stripFormatting(text)));
	const double scale = (n > 0 && n <= 8) ? 2.4 : 1.4;
	return enlargeEmoji(html, qMax(16, int(base * scale)));
}

QString BlueChatMainPage::bodyHtml(const BlueChatMessage &m)
{
	const BlueChat::ChatMessage &c = m.msg;
	const QString msgId = qs(c.msgId);
	if (m.deleted)
		return QString("<i style='color:gray'>%1</i>").arg(tr("message deleted"));
	if (m.verify == BlueChatVerify::Invalid)
		return QString("<span style='color:#d33'>⚠ %1</span>").arg(tr("Invalid signature: this message was not written by this identity and is hidden."));
	// Dice results are sent as a small, backwards-compatible text payload and
	// rendered as a visual card by BlueChat clients that know this format.
	const QString rawText = qs(c.text);
	if (rawText.startsWith(QStringLiteral("DICE:")))
	{
		const QStringList fields = rawText.mid(5).split('|');
		if (fields.size() == 3)
		{
			QString dice = "<table cellspacing='0' cellpadding='0'><tr>";
			for (const QString& value : fields.at(1).split(',', Qt::SkipEmptyParts))
				dice += QString("<td width='44' align='center' bgcolor='%1'><table cellspacing='0' cellpadding='0' width='38'><tr><td align='center'><font size='+2'><b>%2</b></font></td></tr></table></td><td width='6'></td>")
				        .arg(isDark() ? "#332653" : "#eee4ff", esc(value));
			dice += "</tr></table>";
			return QString("<table width='430px' align='left' cellspacing='0' cellpadding='0' bgcolor='%1' style='margin-top:6px; border:1px solid %2'>"
			               "<tr><td colspan='2' bgcolor='%3' style='padding:12px'>"
			               "<font color='%4' size='+2'><b>🎲 %5</b></font><br/>"
			               "<font color='%6'>%7</font></td></tr>"
			               "<tr><td colspan='2' style='padding:14px 12px 10px'>%8</td></tr>"
			               "<tr><td colspan='2' bgcolor='%9' align='center' style='padding:10px'>"
			               "<font color='%10' size='+2'><b>%11: %12</b></font></td></tr></table>")
			        .arg(isDark() ? "#211936" : "#ffffff", isDark() ? "#7650a8" : "#c9b8a0",
			             isDark() ? "#302044" : "#f4ead8", isDark() ? "#f5e8ff" : "#4d4034",
			             esc(fields.at(0)), isDark() ? "#cbb8df" : "#816b54", tr("Dice result"), dice,
			             isDark() ? "#2b2140" : "#f7f0e5", isDark() ? "#ffd76a" : "#70552d", tr("Total"), esc(fields.at(2)));
		}
	}

	QString reply;
	if (!c.replyTo.empty())
	{
		BlueChatMessage orig;
		if (rsBlueChat->getMessage(c.roomId, c.replyTo, orig))
		{
			const QString snippet = qs(utf8Truncate(stripFormatting(orig.msg.text), 120));
			reply = QString("<div style='color:gray'>↪ <b>%1</b>: %2</div>")
			        .arg(esc(qs(orig.msg.authorNick)), esc(snippet.isEmpty() ? tr("[picture]") : snippet));
		}
	}

	switch (c.kind)
	{
	case MsgKind::Picture:
	case MsgKind::Sticker:
	{
		const QByteArray blob(c.blob.data(), int(c.blob.size()));
		QByteArray format;
		QImage img = BlueChatSafe::readImage(blob, &format);
		if (img.isNull()) return reply + QString("<i style='color:gray'>%1</i>").arg(tr("[picture not available]"));
		const int maxW = c.kind == MsgKind::Sticker ? 128 : 360;
		const int maxH = c.kind == MsgKind::Sticker ? 128 : 300;
		if (img.width() > maxW || img.height() > maxH)
			img = img.scaled(maxW, maxH, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		const QUrl res("bcimg://" + msgId);
		ui->chatBrowser->document()->addResource(QTextDocument::ImageResource, res, QVariant(img));
		if (format == "gif" && !m.deleted)
			startGif(msgId, blob, res, img.size());
		QString html = reply + QString("<a href='bcopen:%1'><img src='%2' width='%3' height='%4'></a>")
		        .arg(msgId, res.toString()).arg(img.width()).arg(img.height());
		if (c.kind == MsgKind::Picture && !c.text.empty()) html += "<br/>" + renderText(c.text, msgId);
		return html;
	}
	case MsgKind::File:
	{
		RetroShareLink link(qs(c.text));
		if (link.valid())
			return reply + QString("📎 <a href='%1'>%2</a> <span style='color:gray'>(%3)</span>")
			        .arg(esc(link.toString()), esc(link.name()), esc(misc::friendlyUnit(float(link.size()))));
		return reply + renderText(c.text, msgId);
	}
	case MsgKind::Notice:
		return reply + QString("<span style='background-color:%1'>📢 %2</span>")
		        .arg(isDark() ? "#3d3420" : "#fff4d6", renderText(c.text, msgId));
	case MsgKind::Action:
	case MsgKind::Text:
		break;
	}
	return reply + renderText(c.text, msgId);
}

// Events (joined, left, kicked...) and local notes: same columns as the messages.
QString BlueChatMainPage::systemLineHtml(const QString &time, const QString &html, const QString &color) const
{
	if (BlueChatSettings::compactMode())
	{
		const QFontMetrics fm(ui->chatBrowser->font());
		return QString("<table width='100%' cellspacing='0' cellpadding='1'><tr>"
		               "<td width='%1' valign='top' style='white-space:nowrap; color:gray'>%2</td>"
		               "<td valign='top' style='color:%3'>%4</td></tr></table>")
		        .arg(fm.horizontalAdvance(QStringLiteral("00:00")) + fm.averageCharWidth()).arg(time, color, html);
	}
	return QString("<table width='100%' cellspacing='0' cellpadding='1'><tr>"
	               "<td width='44' align='right' valign='top' style='color:gray; font-size:small'>%1</td>"
	               "<td valign='top' style='color:%2; font-size:small'>%3</td></tr></table>")
	        .arg(time, color, html);
}

QString BlueChatMainPage::messageHtml(const BlueChatMessage &m, const BlueChatMessage *previous)
{
	const BlueChat::ChatMessage &c = m.msg;
	const QDateTime when = QDateTime::fromSecsSinceEpoch(qint64(c.hostTs ? c.hostTs : c.ts));
	const QString time = when.toString("HH:mm");
	const QString msgId = qs(c.msgId);

	// System line (events)
	if (c.authorId.empty())
	{
		if (!BlueChatSettings::showJoinPart()
		        && (c.text.find(" joined the room") != std::string::npos || c.text.find(" left the room") != std::string::npos))
			return QString();
		return systemLineHtml(time, esc(BlueChatCore::text(c.text)), "gray");
	}

	const QString nick = qs(c.authorNick.empty() ? c.authorId.substr(0, 8) : c.authorNick);
	const QString color = qs(nickColor(c.authorId, isDark()));
	QString shield;
	switch (m.verify)
	{
	case BlueChatVerify::Valid:        shield = QString("<span title='%1' style='color:#2e9d50'>✔</span>").arg(tr("Signature verified")); break;
	case BlueChatVerify::HostVerified:   // the key of the author is not known yet: no check mark
	case BlueChatVerify::Pending:      shield = QString("<span style='color:gray'>⏳</span>"); break;
	case BlueChatVerify::Invalid:      shield = QString("<span style='color:#d33'>✖</span>"); break;
	}

	const bool compact = BlueChatSettings::compactMode();
	const bool grouped = previous && previous->msg.authorId == c.authorId && !previous->msg.authorId.empty()
	        && c.kind != MsgKind::Action && previous->msg.kind != MsgKind::Action
	        && (c.hostTs >= previous->msg.hostTs) && (c.hostTs - previous->msg.hostTs) < 300 && c.replyTo.empty();

	const QString rowStyle = m.mentionsMe ? QString(" bgcolor='%1'").arg(isDark() ? "#3a3420" : "#fff8dc") : QString();
	const QString timeLink = QString("<a href='bcmsg:%1' style='color:gray; text-decoration:none; font-size:small'>%2</a>").arg(msgId, time);

	if (c.kind == MsgKind::Action)
	{
		return QString("<table width='100%' cellspacing='0' cellpadding='2'%1><tr><td width='44' align='right' valign='top'>%2</td>"
		               "<td style='font-style:italic'><span style='color:%3'>* <a href='bcuser:%4' style='color:%3; text-decoration:none'><b>%5</b></a> %6</span> %7</td></tr></table>")
		        .arg(rowStyle, timeLink, color, qs(c.authorId), esc(nick), bodyHtml(m), shield);
	}

	// Pictures, stickers and code blocks go on their own line below the nickname:
	// inline, Qt aligns the nickname with the middle/bottom of the image.
	const QString body = bodyHtml(m);
	const bool blockBody = !m.deleted && (c.kind == MsgKind::Picture || c.kind == MsgKind::Sticker
	                                      || body.contains(QLatin1String("<table")));

	if (compact)
	{
		const QString nickHtml = QString("<a href='bcuser:%1' style='color:%2; text-decoration:none'><b>%3</b></a>")
		        .arg(qs(c.authorId), color, esc(nick));
		// Time column just as wide as "00:00": no gap before the nickname, and
		// long text / pictures stay indented under the message. The time uses
		// the text font size: a smaller font in its own cell sits higher than
		// the nickname (cells are top aligned, Qt has no baseline alignment).
		const QFontMetrics fm(ui->chatBrowser->font());
		const QString timeTd = QString("<td width='%1' valign='top' style='white-space:nowrap'>"
		                               "<a href='bcmsg:%2' style='color:gray; text-decoration:none'>%3</a></td>")
		        .arg(fm.horizontalAdvance(QStringLiteral("00:00")) + fm.averageCharWidth()).arg(msgId, time);
		if (blockBody)
			return QString("<table width='100%' cellspacing='0' cellpadding='1'%1><tr>%2"
			               "<td valign='top'>%3 %4<br/>%5</td></tr></table>")
			        .arg(rowStyle, timeTd, nickHtml, shield, body);
		return QString("<table width='100%' cellspacing='0' cellpadding='1'%1><tr>%2"
		               "<td valign='top'>%3 %4 %5</td></tr></table>")
		        .arg(rowStyle, timeTd, nickHtml, body, shield);
	}

	if (grouped)
	{
		return QString("<table width='100%' cellspacing='0' cellpadding='1'%1><tr><td width='44' align='right' valign='top'>%2</td>"
		               "<td valign='top'>%3</td></tr></table>")
		        .arg(rowStyle, timeLink, blockBody ? body : body + " " + shield);
	}

	const QUrl av("bcav://" + qs(c.authorId));
	ui->chatBrowser->document()->addResource(QTextDocument::ImageResource, av,
	        QVariant(avatarFor(qs(c.authorId), nick).scaled(36, 36, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
	return QString("<table width='100%' cellspacing='0' cellpadding='1' style='margin-top:8px'%1><tr>"
	               "<td width='44' valign='top'><img src='%2' width='36' height='36'></td>"
	               "<td valign='top'><a href='bcuser:%3' style='color:%4; text-decoration:none'><b>%5</b></a> "
	               "&nbsp;%6 %7<br/>%8</td></tr></table>")
	        .arg(rowStyle, av.toString(), qs(c.authorId), color, esc(nick), timeLink, shield, body);
}

void BlueChatMainPage::renderRoom(bool keepScroll)
{
	if (mCurrentRoom.isEmpty()) return;
	clearGifs();
	QScrollBar *sb = ui->chatBrowser->verticalScrollBar();
	const bool atBottom = sb->value() >= sb->maximum() - 4;
	const int oldValue = sb->value();

	std::vector<BlueChatMessage> msgs;
	rsBlueChat->getMessages(ss(mCurrentRoom), msgs);
	QString html;
	html.reserve(int(msgs.size()) * 400);
	const BlueChatMessage *prev = nullptr;
	for (const BlueChatMessage &m : msgs)
	{
		html += messageHtml(m, prev);
		prev = &m;
	}
	ui->chatBrowser->setHtml(html);
	scheduleGifPlayback();
	if (!msgs.empty())
	{
		mLastAuthor = qs(msgs.back().msg.authorId);
		mLastTs = msgs.back().msg.hostTs;
	}
	if (!keepScroll || atBottom) sb->setValue(sb->maximum());
	else sb->setValue(oldValue);
}

void BlueChatMainPage::appendMessage(const BlueChatMessage &m)
{
	std::vector<BlueChatMessage> msgs;
	rsBlueChat->getMessages(ss(mCurrentRoom), msgs);
	const BlueChatMessage *prev = nullptr;
	for (size_t i = 0; i < msgs.size(); ++i)
		if (msgs[i].msg.msgId == m.msg.msgId) { prev = i > 0 ? &msgs[i - 1] : nullptr; break; }

	QScrollBar *sb = ui->chatBrowser->verticalScrollBar();
	const bool atBottom = sb->value() >= sb->maximum() - 4;
	const QString html = messageHtml(m, prev);
	if (!html.isEmpty())
	{
		QTextCursor c(ui->chatBrowser->document());
		c.movePosition(QTextCursor::End);
		c.insertHtml(html);
	}
	if (atBottom || m.local) sb->setValue(sb->maximum());
}

void BlueChatMainPage::scheduleRerender()
{
	mRerenderTimer->start();
}

void BlueChatMainPage::rerender()
{
	renderRoom(true);
}

/*****************************************************************************
 * Service notifications
 *****************************************************************************/

void BlueChatMainPage::onRoomListChanged()
{
	fillRoomTree();
	if (!mCurrentRoom.isEmpty())
	{
		BlueChatRoomInfo info;
		if (!rsBlueChat->getRoom(ss(mCurrentRoom), info))
		{
			mCurrentRoom.clear();
			ui->stack->setCurrentWidget(ui->welcomePage);
			return;
		}
		mCurrentInfo = info;
		updateHeader(info);
		updateComposerState(info);
	}
}

void BlueChatMainPage::onRoomChanged(const QString &roomId)
{
	if (roomId != mCurrentRoom) return;
	BlueChatRoomInfo info;
	if (!rsBlueChat->getRoom(ss(roomId), info)) return;
	const bool featuresChanged = info.state.features != mCurrentInfo.state.features || info.state.modes != mCurrentInfo.state.modes;
	mCurrentInfo = info;
	updateHeader(info);
	updateComposerState(info);
	fillMembers(info);
	if (featuresChanged) scheduleRerender();
}

void BlueChatMainPage::onMembersChanged(const QString &roomId)
{
	if (roomId != mCurrentRoom) return;
	BlueChatRoomInfo info;
	if (!rsBlueChat->getRoom(ss(roomId), info)) return;
	mCurrentInfo = info;
	fillMembers(info);
	updateComposerState(info);
	updateHeader(info);
}

void BlueChatMainPage::onMessage(const QString &roomId, const QString &msgId, bool mentionsMe)
{
	if (roomId == mCurrentRoom && ui->stack->currentWidget() == ui->roomPage)
	{
		BlueChatMessage m;
		if (rsBlueChat->getMessage(ss(roomId), ss(msgId), m))
		{
			if (mRerenderTimer->isActive()) { /* full render pending anyway */ }
			else appendMessage(m);
		}
		if (isVisible() && window()->isActiveWindow())
		{
			rsBlueChat->markRead(ss(roomId));
			return;
		}
	}
	if (mentionsMe && BlueChatSettings::alertOnMention()) QApplication::alert(window());
	fillRoomTree();
}

void BlueChatMainPage::onMessageUpdated(const QString &roomId, const QString &)
{
	if (roomId == mCurrentRoom) scheduleRerender();
}

void BlueChatMainPage::onError(const QString &roomId, int, const QString &text)
{
	if (roomId == mCurrentRoom) showSystemNote(text, true);
}

void BlueChatMainPage::onTyping(const QString &roomId, const QString &, const QString &nick)
{
	mTyping[roomId][nick] = QDateTime::currentMSecsSinceEpoch() + 6000;
	if (roomId == mCurrentRoom) refreshTyping();
}

void BlueChatMainPage::refreshTyping()
{
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	for (auto r = mTyping.begin(); r != mTyping.end(); ++r)
		for (auto it = r.value().begin(); it != r.value().end();)
			if (it.value() < now) it = r.value().erase(it); else ++it;
	if (mCurrentRoom.isEmpty()) return;
	const QStringList who = mTyping.value(mCurrentRoom).keys();
	if (who.isEmpty()) ui->typingLabel->clear();
	else if (who.size() == 1) ui->typingLabel->setText(tr("%1 is typing...").arg(who.first()));
	else if (who.size() <= 3) ui->typingLabel->setText(tr("%1 are typing...").arg(who.join(", ")));
	else ui->typingLabel->setText(tr("Several people are typing..."));
}

void BlueChatMainPage::onInvite(const QString &)
{
	fillRoomTree();
	QApplication::alert(window());
}

void BlueChatMainPage::onPublicRoomsChanged()
{
	fillRoomTree();
}

/*****************************************************************************
 * Composer / sending
 *****************************************************************************/

void BlueChatMainPage::showSystemNote(const QString &text, bool error)
{
	QTextCursor c(ui->chatBrowser->document());
	c.movePosition(QTextCursor::End);
	c.insertHtml(systemLineHtml(QTime::currentTime().toString("HH:mm"), esc(text), error ? "#d33" : "gray"));
	ui->chatBrowser->verticalScrollBar()->setValue(ui->chatBrowser->verticalScrollBar()->maximum());
}

void BlueChatMainPage::composerTyping()
{
	if (!mCurrentRoom.isEmpty() && !ui->composer->toPlainText().startsWith('/'))
		rsBlueChat->sendTyping(ss(mCurrentRoom));
}

void BlueChatMainPage::composerChanged()
{
	const int n = ui->composer->toIrcText().toUtf8().size();
	ui->charCountLabel->setText(n > int(MAX_MESSAGE_LEN) * 3 / 4 ? QString("%1 / %2").arg(n).arg(MAX_MESSAGE_LEN) : QString());
	ui->charCountLabel->setStyleSheet(n > int(MAX_MESSAGE_LEN) ? "color: #d33;" : "color: gray;");
}

void BlueChatMainPage::historyUp()
{
	if (!mSentHistory.isEmpty()) ui->composer->setPlainText(mSentHistory.last());
	ui->composer->moveCursor(QTextCursor::End);
}

void BlueChatMainPage::sendCurrent()
{
	if (mCurrentRoom.isEmpty() || ui->composer->isBlank()) return;
	const QString plain = ui->composer->toPlainText().trimmed();
	if (plain.startsWith('/') && !plain.startsWith("//"))
	{
		if (runCommand(plain))
		{
			mSentHistory << plain;
			ui->composer->clear();
		}
		return;
	}

	QString text = ui->composer->toIrcText();
	if (text.startsWith("//")) text.remove(0, 1);
	// trim leading/trailing blank lines but keep formatting codes
	while (text.endsWith('\n') || text.endsWith(' ')) text.chop(1);
	std::string error;
	if (!rsBlueChat->sendMessage(ss(mCurrentRoom), MsgKind::Text, ss(text), std::string(), std::string(), ss(mReplyTo), error))
	{
		showSystemNote(BlueChatCore::text(error), true);
		return;
	}
	mSentHistory << plain;
	while (mSentHistory.size() > 50) mSentHistory.removeFirst();
	ui->composer->clear();
	ui->composer->setCurrentCharFormat(QTextCharFormat());
	cancelReply();
}

QString BlueChatMainPage::findMember(const QString &nickOrId, QString *nick) const
{
	QString found;
	int matches = 0;
	for (const MemberInfo &m : mCurrentInfo.members)
	{
		if (qs(m.id) == nickOrId) { if (nick) *nick = qs(m.nick); return qs(m.id); }
		if (qs(m.nick).compare(nickOrId, Qt::CaseInsensitive) == 0 || (nickOrId.size() >= 6 && qs(m.id).startsWith(nickOrId)))
		{
			found = qs(m.id);
			if (nick) *nick = qs(m.nick);
			++matches;
		}
	}
	if (matches == 1) return found;
	// offline identities: banned list or full id
	for (const auto &b : mCurrentInfo.state.bans)
		if (nickOrId.size() >= 6 && qs(b.first).startsWith(nickOrId)) { if (nick) *nick = shortId(b.first); return qs(b.first); }
	if (isHexId(ss(nickOrId), 32)) { if (nick) *nick = nickOrId.left(8); return nickOrId; }
	return QString();
}

bool BlueChatMainPage::sendAdmin(AdminOp op, const QString &target, const QString &arg, quint64 num, quint64 num2)
{
	AdminCommand cmd;
	cmd.roomId = ss(mCurrentRoom);
	cmd.op = op;
	cmd.target = ss(target);
	cmd.arg = ss(arg);
	cmd.num = num;
	cmd.num2 = num2;
	std::string error;
	if (!rsBlueChat->sendAdmin(cmd, error))
	{
		showSystemNote(BlueChatCore::text(error), true);
		return false;
	}
	return true;
}

bool BlueChatMainPage::runCommand(const QString &line)
{
	const int sp = line.indexOf(' ');
	const QString cmd = (sp < 0 ? line.mid(1) : line.mid(1, sp - 1)).toLower();
	const QString rest = sp < 0 ? QString() : line.mid(sp + 1).trimmed();
	const QStringList args = rest.split(' ', Qt::SkipEmptyParts);
	std::string error;

	auto needTarget = [&](QString &id, QString &nick) -> bool {
		if (args.isEmpty()) { showSystemNote(tr("Usage: /%1 <nick>").arg(cmd), true); return false; }
		id = findMember(args.at(0), &nick);
		if (id.isEmpty()) { showSystemNote(tr("Unknown or ambiguous nick: %1").arg(args.at(0)), true); return false; }
		return true;
	};
	auto restAfter = [&](int n) {
		QStringList l = args;
		for (int i = 0; i < n && !l.isEmpty(); ++i) l.removeFirst();
		return l.join(' ');
	};
	QString id, nick;
	if (cmd == "roll")
	{
		QString rolled, diceError;
		if (!BlueChatDiceRoller::roll(rest, rolled, diceError)) { showSystemNote(diceError, true); return false; }
		if (!rsBlueChat->sendMessage(ss(mCurrentRoom), MsgKind::Text, ss(rolled), std::string(), std::string(), std::string(), error))
		{ showSystemNote(BlueChatCore::text(error), true); return false; }
		return true;
	}

	if (cmd == "me")
	{
		if (rest.isEmpty()) return false;
		if (!rsBlueChat->sendMessage(ss(mCurrentRoom), MsgKind::Action, ss(rest), std::string(), std::string(), std::string(), error))
		{ showSystemNote(BlueChatCore::text(error), true); return false; }
		return true;
	}
	if (cmd == "notice")
	{
		if (!rsBlueChat->sendMessage(ss(mCurrentRoom), MsgKind::Notice, ss(rest), std::string(), std::string(), std::string(), error))
		{ showSystemNote(BlueChatCore::text(error), true); return false; }
		return true;
	}
	if (cmd == "topic")
	{
		if (rest.isEmpty()) { showSystemNote(tr("Topic: %1").arg(qs(stripFormatting(mCurrentInfo.state.topic)))); return true; }
		return sendAdmin(AdminOp::SetTopic, QString(), rest == "-" ? QString() : rest);
	}
	if (cmd == "name" || cmd == "rename") return sendAdmin(AdminOp::SetName, QString(), rest);
	if (cmd == "welcome") return sendAdmin(AdminOp::SetWelcome, QString(), rest);
	if (cmd == "kick") return needTarget(id, nick) && sendAdmin(AdminOp::Kick, id, restAfter(1));
	if (cmd == "ban")
	{
		if (!needTarget(id, nick)) return false;
		quint64 secs = 0;
		int used = 1;
		if (args.size() > 1 && parseDuration(args.at(1), secs)) used = 2;
		else secs = mCurrentInfo.myRole == Role::Moderator ? 3600 : 0;
		return sendAdmin(AdminOp::Ban, id, restAfter(used), secs);
	}
	if (cmd == "unban") return needTarget(id, nick) && sendAdmin(AdminOp::Unban, id);
	if (cmd == "mute")
	{
		if (!needTarget(id, nick)) return false;
		quint64 secs = 0;
		if (args.size() > 1) parseDuration(args.at(1), secs);
		return sendAdmin(AdminOp::Mute, id, QString(), secs);
	}
	if (cmd == "unmute") return needTarget(id, nick) && sendAdmin(AdminOp::Unmute, id);
	if (cmd == "voice") return needTarget(id, nick) && sendAdmin(AdminOp::SetRole, id, QString(), quint64(Role::Voice));
	if (cmd == "op" || cmd == "mod") return needTarget(id, nick) && sendAdmin(AdminOp::SetRole, id, QString(), quint64(Role::Moderator));
	if (cmd == "admin") return needTarget(id, nick) && sendAdmin(AdminOp::SetRole, id, QString(), quint64(Role::Admin));
	if (cmd == "devoice" || cmd == "deop" || cmd == "demod" || cmd == "deadmin")
		return needTarget(id, nick) && sendAdmin(AdminOp::SetRole, id, QString(), quint64(Role::Member));
	if (cmd == "invite")
	{
		if (args.isEmpty()) { inviteClicked(); return true; }
		if (!isHexId(ss(args.at(0)), 32)) { showSystemNote(tr("Usage: %1").arg(QStringLiteral("/invite <identity id>")), true); return false; }
		if (!rsBlueChat->inviteToRoom(ss(mCurrentRoom), RsGxsId(ss(args.at(0))), error)) { showSystemNote(BlueChatCore::text(error), true); return false; }
		showSystemNote(tr("Invitation sent."));
		return true;
	}
	if (cmd == "mode")
	{
		if (args.isEmpty()) { showSystemNote(tr("Modes: %1").arg(qs(modeString(mCurrentInfo.state.modes)))); return true; }
		const QString spec = args.at(0);
		if (spec == "+k") return args.size() > 1 && sendAdmin(AdminOp::SetKey, QString(), args.at(1));
		if (spec == "-k") return sendAdmin(AdminOp::SetKey, QString(), QString());
		if (spec == "+l") return args.size() > 1 && sendAdmin(AdminOp::SetLimit, QString(), QString(), args.at(1).toULongLong());
		if (spec == "-l") return sendAdmin(AdminOp::SetLimit, QString(), QString(), 0);
		uint32_t add, rem;
		if (!parseModeChange(ss(spec), add, rem))
		{
			showSystemNote(tr("Unknown mode. Modes: m (moderated) t (topic lock) i (invite only) p (PGP signed ids) "
			                  "r (no bad reputation) L (listed) I (members invite) c (no colors) k <password> l <limit>"), true);
			return false;
		}
		return sendAdmin(AdminOp::SetModes, QString(), QString(), add, rem);
	}
	if (cmd == "slow")
	{
		quint64 secs = 0;
		if (!args.isEmpty() && args.at(0) != "off") parseDuration(args.at(0).endsWith('s') || args.at(0).endsWith('m') ? args.at(0) : args.at(0) + "s", secs);
		return sendAdmin(AdminOp::SetSlowMode, QString(), QString(), secs);
	}
	if (cmd == "whois") { if (needTarget(id, nick)) showWhois(id); return true; }
	if (cmd == "msg" || cmd == "query") { if (needTarget(id, nick)) privateChat(id); return true; }
	if (cmd == "clear") { rsBlueChat->clearHistory(ss(mCurrentRoom)); renderRoom(false); return true; }
	if (cmd == "part" || cmd == "leave") { leaveOrClose(mCurrentRoom); return true; }
	if (cmd == "join") { joinWithLink(rest); return true; }
	if (cmd == "nick")
	{
		showSystemNote(tr("Nicknames come from your identity. Create another identity in People to use another nickname."));
		return true;
	}
	if (cmd == "help")
	{
		// Commands are not translated: only the "Commands:" label is.
		showSystemNote(tr("Commands: %1").arg(QStringLiteral(
		        "/me /notice /topic /name /welcome /kick /ban <nick> [10m|2h|1d|perm] [reason] /unban "
		        "/mute <nick> [time] /unmute /voice /devoice /op /deop /admin /mode [+-mtiprLIc] [+k pass] [+l n] "
		        "/slow <seconds|off> /roll [count]d[sides] /invite <id> /whois /msg /clear /part /join <link>")));
		return true;
	}
	showSystemNote(tr("Unknown command %1, try %2").arg("/" + cmd, QStringLiteral("/help")), true);
	return false;
}

/*****************************************************************************
 * Links and context menus
 *****************************************************************************/

void BlueChatMainPage::anchorClicked(const QUrl &url)
{
	const QString scheme = url.scheme();
	const QString s = url.toString();
	if (scheme == "bcspoiler")
	{
		mRevealedSpoilers.insert(s.mid(10));
		scheduleRerender();
		return;
	}
	if (scheme == "bcopen") { openPicture(s.mid(7)); return; }
	if (scheme == "bcuser")
	{
		const QString id = s.mid(7);
		for (const MemberInfo &m : mCurrentInfo.members)
			if (qs(m.id) == id)
			{
				ui->composer->insertPlainText(qs(m.nick) + (ui->composer->document()->isEmpty() ? ": " : " "));
				ui->composer->setFocus();
				return;
			}
		showWhois(id);
		return;
	}
	if (scheme == "bcmsg")
	{
		const QString msgId = s.mid(6);
		QMenu menu(this);
		menu.addAction(tr("Reply"), this, [this, msgId]() { startReply(msgId); });
		menu.addAction(tr("Copy text"), this, [this, msgId]() {
			BlueChatMessage m;
			if (rsBlueChat->getMessage(ss(mCurrentRoom), ss(msgId), m))
				QApplication::clipboard()->setText(qs(stripFormatting(m.msg.text)));
		});
		BlueChatMessage m;
		if (rsBlueChat->getMessage(ss(mCurrentRoom), ss(msgId), m) && !m.deleted)
		{
			const Role authorRole = mCurrentInfo.state.roleOf(m.msg.authorId);
			const bool own = m.msg.authorId == mCurrentInfo.ownId.toStdString();
			if (own || (mCurrentInfo.myRole >= Role::Moderator && mCurrentInfo.myRole > authorRole))
				menu.addAction(themedIcon("clear"), tr("Delete message"), this, [this, msgId]() {
					sendAdmin(AdminOp::DeleteMsg, QString(), msgId); });
			menu.addAction(tr("Who is %1?").arg(qs(m.msg.authorNick)), this, [this, m]() { showWhois(qs(m.msg.authorId)); });
		}
		menu.exec(QCursor::pos());
		return;
	}
	if (scheme == "bluechat") { joinWithLink(s); return; }
	if (scheme == "retroshare") { RetroShareLink::process(QStringList() << s); return; }
	if (scheme == "http" || scheme == "https")
	{
		if (BlueChatSafe::plainBox(this, QMessageBox::Question, tr("Open link"), tr("Open this link in your browser?\n\n%1").arg(s),
		                           QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes)
			QDesktopServices::openUrl(url);
	}
}

void BlueChatMainPage::chatContextMenu(const QPoint &pos)
{
	QMenu *menu = ui->chatBrowser->createStandardContextMenu(pos);
	const QString anchor = ui->chatBrowser->anchorAt(pos);
	if (anchor.startsWith("bcmsg:"))
	{
		menu->addSeparator();
		const QString msgId = anchor.mid(6);
		menu->addAction(tr("Reply"), this, [this, msgId]() { startReply(msgId); });
	}
	menu->addSeparator();
	menu->addAction(tr("Clear my history"), this, [this]() { rsBlueChat->clearHistory(ss(mCurrentRoom)); renderRoom(false); });
	menu->exec(ui->chatBrowser->viewport()->mapToGlobal(pos));
	delete menu;
}

void BlueChatMainPage::startReply(const QString &msgId)
{
	BlueChatMessage m;
	if (!rsBlueChat->getMessage(ss(mCurrentRoom), ss(msgId), m) || m.msg.authorId.empty()) return;
	mReplyTo = msgId;
	ui->replyLabel->setText(tr("Replying to <b>%1</b>: %2").arg(esc(qs(m.msg.authorNick)),
	        esc(qs(utf8Truncate(stripFormatting(m.msg.text), 80)))));
	ui->replyFrame->show();
	ui->composer->setFocus();
}

void BlueChatMainPage::cancelReply()
{
	mReplyTo.clear();
	ui->replyFrame->hide();
}

void BlueChatMainPage::memberDoubleClicked(QTreeWidgetItem *item, int)
{
	if (!item || item->data(0, ROLE_ID).toString().isEmpty()) return;
	ui->composer->insertPlainText(item->data(0, ROLE_HOST).toString() + ": ");
	ui->composer->setFocus();
}

void BlueChatMainPage::memberContextMenu(const QPoint &pos)
{
	QTreeWidgetItem *item = ui->memberTree->itemAt(pos);
	if (!item) return;
	const QString id = item->data(0, ROLE_ID).toString();
	const QString nick = item->data(0, ROLE_HOST).toString();
	if (id.isEmpty()) return;
	const bool self = id == qs(mCurrentInfo.ownId.toStdString());
	const RoomState &s = mCurrentInfo.state;
	const Role me = mCurrentInfo.myRole;
	const Role target = s.roleOf(ss(id));

	QMenu menu(this);
	menu.addAction(tr("Mention"), this, [this, nick]() { ui->composer->insertPlainText(nick + " "); ui->composer->setFocus(); });
	if (!self)
		menu.addAction(themedIcon("chat"), tr("Private chat (distant)"), this, [this, id]() { privateChat(id); });
	menu.addAction(tr("Who is this?"), this, [this, id]() { showWhois(id); });
	menu.addAction(tr("Copy identity ID"), this, [id]() { QApplication::clipboard()->setText(id); });

	if (!self && me >= Role::Moderator && me > target)
	{
		menu.addSeparator();
		QMenu *roles = menu.addMenu(themedIcon("admin"), tr("Role"));
		auto roleAction = [&](Role r, const QString &label) {
			QAction *a = roles->addAction(label, this, [this, id, r]() { sendAdmin(AdminOp::SetRole, id, QString(), quint64(r)); });
			a->setCheckable(true);
			a->setChecked(target == r);
			a->setEnabled(canAdmin(s, me, AdminOp::SetRole, target, quint64(r)));
		};
		roleAction(Role::Member, tr("Member"));
		roleAction(Role::Voice, tr("Voice (+v)"));
		roleAction(Role::Moderator, tr("Moderator (@)"));
		roleAction(Role::Admin, tr("Admin (&)"));

		if (s.isMuted(ss(id), quint64(QDateTime::currentSecsSinceEpoch())))
			menu.addAction(tr("Unmute"), this, [this, id]() { sendAdmin(AdminOp::Unmute, id); });
		else
			menu.addAction(tr("Mute..."), this, [this, id, nick]() { moderate(id, nick, ModerationDialog::Mute); });
		menu.addAction(themedIcon("kick"), tr("Kick..."), this, [this, id, nick]() { moderate(id, nick, ModerationDialog::Kick); });
		menu.addAction(themedIcon("ban"), tr("Ban..."), this, [this, id, nick]() { moderate(id, nick, ModerationDialog::Ban); });
	}
	menu.exec(ui->memberTree->viewport()->mapToGlobal(pos));
}

void BlueChatMainPage::moderate(const QString &id, const QString &nick, int action)
{
	ModerationDialog dlg(this, nick, ModerationDialog::Action(action), mCurrentInfo.myRole);
	if (dlg.exec() != QDialog::Accepted) return;
	switch (action)
	{
	case ModerationDialog::Kick: sendAdmin(AdminOp::Kick, id, dlg.reason()); break;
	case ModerationDialog::Ban:  sendAdmin(AdminOp::Ban, id, dlg.reason(), dlg.durationSeconds()); break;
	case ModerationDialog::Mute: sendAdmin(AdminOp::Mute, id, dlg.reason(), dlg.durationSeconds()); break;
	}
}

void BlueChatMainPage::privateChat(const QString &id)
{
	if (!rsChats) return;
	DistantChatPeerId pid;
	uint32_t error = 0;
	if (!rsChats->initiateDistantChatConnexion(RsGxsId(ss(id)), mCurrentInfo.ownId, pid, error))
	{
		QMessageBox::warning(this, tr("Private chat"), tr("Could not start a distant chat (error %1).").arg(error));
		return;
	}
	ChatDialog::chatFriend(ChatId(pid), true);
}

void BlueChatMainPage::showWhois(const QString &id)
{
	RsIdentityDetails d;
	QString text = tr("Identity %1").arg(id);
	if (rsIdentity && rsIdentity->getIdDetails(RsGxsId(ss(id)), d))
	{
		text = tr("%1 — %2\n%3\nCreated: %4")
		       .arg(qs(d.mNickname), id,
		            (d.mFlags & RS_IDENTITY_FLAGS_PGP_LINKED) ? tr("Signed by a PGP key (%1)").arg(qs(d.mPgpId.toStdString()))
		                                                      : tr("Anonymous identity"),
		            QLocale().toString(QDateTime::fromSecsSinceEpoch(qint64(d.mPublishTS)), QLocale::ShortFormat));
	}
	for (const MemberInfo &m : mCurrentInfo.members)
		if (qs(m.id) == id)
			text += tr("\nRole: %1, in the room since %2").arg(BlueChatCore::role(m.role),
			        QDateTime::fromSecsSinceEpoch(qint64(m.joined)).toString("HH:mm"));
	showSystemNote(text);
}

/*****************************************************************************
 * Buttons
 *****************************************************************************/

void BlueChatMainPage::createRoom()
{
	CreateRoomDialog dlg(this);
	if (dlg.exec() == QDialog::Accepted && !dlg.createdRoomId().isEmpty())
	{
		fillRoomTree();
		showRoom(dlg.createdRoomId());
	}
}

void BlueChatMainPage::joinWithLink(const QString &link)
{
	JoinRoomDialog dlg(this, link);
	if (dlg.exec() == QDialog::Accepted && !dlg.joinedRoomId().isEmpty())
	{
		fillRoomTree();
		showRoom(dlg.joinedRoomId());
	}
}

void BlueChatMainPage::openSettings()
{
	BlueChatSettingsDialog dlg(this);
	if (dlg.exec() == QDialog::Accepted)
	{
		ui->formatBar->setVisible(BlueChatSettings::showFormatBar());
		scheduleRerender();
	}
}

void BlueChatMainPage::inviteClicked()
{
	if (mCurrentRoom.isEmpty()) return;
	InviteDialog dlg(this, mCurrentRoom);
	dlg.exec();
}

void BlueChatMainPage::copyLink()
{
	if (mCurrentRoom.isEmpty()) return;
	QApplication::clipboard()->setText(qs(rsBlueChat->roomLink(ss(mCurrentRoom))));
	showSystemNote(tr("Room link copied to the clipboard. Anyone with it can ask to join%1.")
	               .arg(mCurrentInfo.state.hasMode(MODE_INVITE_ONLY) ? tr(" (invited identities only: +i)") : QString()));
}

void BlueChatMainPage::roomSettingsClicked()
{
	if (mCurrentRoom.isEmpty()) return;
	RoomSettingsDialog dlg(this, mCurrentRoom);
	dlg.exec();
}

void BlueChatMainPage::bannerClicked()
{
	if (!mCurrentRoom.isEmpty()) rsBlueChat->reconnectRoom(ss(mCurrentRoom));
}

void BlueChatMainPage::chooseColor()
{
	ColorPaletteDialog *dlg = new ColorPaletteDialog(this, false);
	connect(dlg, &ColorPaletteDialog::colorSelected, ui->composer, &BlueChatComposer::setTextColor);
	dlg->popup(ui->colorButton->mapToGlobal(QPoint(0, 0)));
}

void BlueChatMainPage::chooseBgColor()
{
	ColorPaletteDialog *dlg = new ColorPaletteDialog(this, true);
	connect(dlg, &ColorPaletteDialog::colorSelected, ui->composer, &BlueChatComposer::setTextBackground);
	dlg->popup(ui->bgColorButton->mapToGlobal(QPoint(0, 0)));
}

void BlueChatMainPage::showEmojiPicker()
{
	EmojiStickerPicker *picker = new EmojiStickerPicker(this, mCurrentInfo.state.hasFeature(FEAT_EMOJI),
	                                                    mCurrentInfo.state.hasFeature(FEAT_STICKERS));
	connect(picker, &EmojiStickerPicker::emojiSelected, this, [this](const QString &e) {
		ui->composer->insertPlainText(e);
		ui->composer->setFocus();
	});
	connect(picker, &EmojiStickerPicker::stickerSelected, this, &BlueChatMainPage::sendSticker);
	picker->popup(ui->emojiButton->mapToGlobal(QPoint(0, 0)));
}

/*****************************************************************************
 * Pictures, stickers, files
 *****************************************************************************/

void BlueChatMainPage::sendRawImage(const QByteArray &data, const QString &mime, MsgKind kind, const QString &name)
{
	std::string error;
	if (!rsBlueChat->sendMessage(ss(mCurrentRoom), kind, kind == MsgKind::Sticker ? ss(name) : std::string(),
	                             std::string(data.constData(), size_t(data.size())), ss(mime), ss(mReplyTo), error))
		showSystemNote(BlueChatCore::text(error), true);
	else
		cancelReply();
}

void BlueChatMainPage::sendImage(const QImage &source, MsgKind kind, const QString &name)
{
	if (mCurrentRoom.isEmpty() || source.isNull()) return;
	// Re-encode: strips metadata (EXIF, GPS...) and keeps it below the size limit.
	QImage img = source;
	const int maxSide = kind == MsgKind::Sticker ? 256 : 1600;
	if (img.width() > maxSide || img.height() > maxSide)
		img = img.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);

	QByteArray data;
	QString mime;
	const bool alpha = img.hasAlphaChannel();
	if (alpha || kind == MsgKind::Sticker)
	{
		QBuffer b(&data);
		b.open(QIODevice::WriteOnly);
		img.save(&b, "PNG");
		mime = "image/png";
	}
	if (data.isEmpty() || data.size() > int(MAX_BLOB) - 4096)
	{
		int quality = 85;
		for (int pass = 0; pass < 12; ++pass)
		{
			data.clear();
			QBuffer b(&data);
			b.open(QIODevice::WriteOnly);
			QImage flat = img;
			if (flat.hasAlphaChannel())
			{
				QImage bg(flat.size(), QImage::Format_RGB32);
				bg.fill(Qt::white);
				QPainter p(&bg);
				p.drawImage(0, 0, flat);
				p.end();
				flat = bg;
			}
			flat.save(&b, "JPG", quality);
			mime = "image/jpeg";
			if (data.size() <= int(MAX_BLOB) - 4096) break;
			if (quality > 50) quality -= 10;
			else img = img.scaled(img.width() * 3 / 4, img.height() * 3 / 4, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
	}
	if (data.size() > int(MAX_BLOB) - 4096) { showSystemNote(tr("The picture is too big."), true); return; }
	sendRawImage(data, mime, kind, name);
}

void BlueChatMainPage::sendPicture()
{
	const QString path = QFileDialog::getOpenFileName(this, tr("Send a picture"), QString(),
	        tr("Pictures (*.png *.jpg *.jpeg *.gif *.webp *.bmp)"));
	if (path.isEmpty()) return;
	QFile f(path);
	if (path.endsWith(".gif", Qt::CaseInsensitive) && f.size() < qint64(MAX_BLOB) - 4096 && f.open(QIODevice::ReadOnly))
	{
		// Small GIFs are sent as they are (keeps the animation for clients that can play it).
		sendRawImage(f.readAll(), "image/gif", MsgKind::Picture, QFileInfo(path).fileName());
		return;
	}
	QImageReader reader(path);
	reader.setAutoTransform(true);
	const QImage img = reader.read();
	if (img.isNull()) { showSystemNote(tr("Cannot read this picture."), true); return; }
	sendImage(img, MsgKind::Picture);
}

void BlueChatMainPage::imagePasted(const QImage &image)
{
	if (!mCurrentInfo.state.hasFeature(FEAT_PICTURES)) { showSystemNote(tr("Pictures are disabled in this room."), true); return; }
	if (QMessageBox::question(this, tr("Send picture"), tr("Send the pasted picture to the room?")) == QMessageBox::Yes)
		sendImage(image, MsgKind::Picture);
}

void BlueChatMainPage::sendSticker(const QString &path, const QString &name)
{
	QImageReader reader(path);
	QImage img = reader.read();
	if (img.isNull())
	{
		// SVG stickers need a size before rendering.
		reader.setFileName(path);
		reader.setScaledSize(QSize(160, 160));
		img = reader.read();
	}
	sendImage(img, MsgKind::Sticker, name);
}

void BlueChatMainPage::openPicture(const QString &msgId)
{
	BlueChatMessage m;
	if (!rsBlueChat->getMessage(ss(mCurrentRoom), ss(msgId), m) || m.msg.blob.empty()) return;
	PictureViewerDialog *dlg = new PictureViewerDialog(this,
	        QByteArray(m.msg.blob.data(), int(m.msg.blob.size())), qs(m.msg.blobMime),
	        tr("%1 — %2").arg(qs(m.msg.authorNick), QDateTime::fromSecsSinceEpoch(qint64(m.msg.hostTs)).toString()));
	dlg->setAttribute(Qt::WA_DeleteOnClose);
	dlg->show();
}

void BlueChatMainPage::shareFile()
{
	if (mCurrentRoom.isEmpty() || !rsFiles) return;
	const QString path = QFileDialog::getOpenFileName(this, tr("Share a file with the room"));
	if (path.isEmpty()) return;
	// Shared as an "extra" file reachable through anonymous tunnels, so members
	// that are not friends can download it.
	if (!rsFiles->ExtraFileHash(ss(QDir::toNativeSeparators(path)), 30 * 24 * 3600, RS_FILE_REQ_ANONYMOUS_ROUTING))
	{
		showSystemNote(tr("Could not share this file."), true);
		return;
	}
	PendingFile p;
	p.roomId = mCurrentRoom;
	p.path = QDir::toNativeSeparators(path);
	p.name = QFileInfo(path).fileName();
	p.started = QDateTime::currentSecsSinceEpoch();
	mPendingFiles << p;
	mFileTimer->start();
	showSystemNote(tr("Preparing %1 (hashing)... the link is sent when it is ready.").arg(p.name));
}

void BlueChatMainPage::checkPendingFiles()
{
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	for (int i = mPendingFiles.size() - 1; i >= 0; --i)
	{
		const PendingFile p = mPendingFiles.at(i);
		FileInfo info;
		if (rsFiles && rsFiles->ExtraFileStatus(ss(p.path), info) && !info.hash.isNull())
		{
			const RetroShareLink link = RetroShareLink::createFile(p.name, info.size, qs(info.hash.toStdString()));
			std::string error;
			if (!rsBlueChat->sendMessage(ss(p.roomId), MsgKind::File, ss(link.toString()), std::string(), std::string(),
			                             std::string(), error) && p.roomId == mCurrentRoom)
				showSystemNote(BlueChatCore::text(error), true);
			mPendingFiles.removeAt(i);
		}
		else if (now > p.started + 600)
		{
			if (p.roomId == mCurrentRoom) showSystemNote(tr("Hashing %1 takes too long, giving up.").arg(p.name), true);
			mPendingFiles.removeAt(i);
		}
	}
	if (mPendingFiles.isEmpty()) mFileTimer->stop();
}
