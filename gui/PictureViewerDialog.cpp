/*******************************************************************************
 * gui/PictureViewerDialog.cpp                                                 *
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

#include "gui/PictureViewerDialog.h"
#include "gui/BlueChatSafe.h"
#include "ui_PictureViewerDialog.h"

#include <QBuffer>
#include <QFile>
#include <QMovie>
#include <QFileDialog>
#include <QMessageBox>
#include <QResizeEvent>
#include <QScrollBar>
#include <QShowEvent>
#include <QTimer>

PictureViewerDialog::PictureViewerDialog(QWidget *parent, const QByteArray &data, const QString &mime, const QString &info)
    : QDialog(parent), ui(new Ui::PictureViewerDialog), mData(data), mMime(mime)
{
	ui->setupUi(this);
	// The format is checked, the type told by the sender is not used.
	QByteArray format;
	mImage = BlueChatSafe::readImage(data, &format);
	mMime = "image/" + QString::fromLatin1(format);
	ui->infoLabel->setText(QString("%1 · %2×%3 · %4 KB").arg(info).arg(mImage.width()).arg(mImage.height()).arg(data.size() / 1024));
	connect(ui->saveButton, &QPushButton::clicked, this, &PictureViewerDialog::save);
	connect(ui->fitCheck, &QCheckBox::toggled, this, &PictureViewerDialog::updateImage);
	// Fit to the viewport only once it has its real size (the layout sets it
	// after the dialog is shown): follow the viewport's own resize events.
	ui->scrollArea->viewport()->installEventFilter(this);
}

PictureViewerDialog::~PictureViewerDialog()
{
	delete ui;
}

bool PictureViewerDialog::eventFilter(QObject *obj, QEvent *e)
{
	if (obj == ui->scrollArea->viewport() && e->type() == QEvent::Resize && ui->fitCheck->isChecked())
		QTimer::singleShot(0, this, &PictureViewerDialog::updateImage);
	return QDialog::eventFilter(obj, e);
}

void PictureViewerDialog::showEvent(QShowEvent *e)
{
	QDialog::showEvent(e);
	QTimer::singleShot(0, this, &PictureViewerDialog::updateImage);
}

void PictureViewerDialog::updateImage()
{
	if (mImage.isNull()) return;
	if (mMime == "image/gif")
	{
		// Animated GIFs play at their real size.
		if (!ui->imageLabel->movie())
		{
			QBuffer *buffer = new QBuffer(&mData, this);
			buffer->open(QIODevice::ReadOnly);
			QMovie *movie = new QMovie(buffer, QByteArray("gif"), this);
			if (movie->isValid() && movie->frameCount() != 1)
			{
				ui->imageLabel->setMovie(movie);
				ui->fitCheck->hide();
				movie->start();
				return;
			}
			delete movie;
		}
		else return;
	}
	const bool fit = ui->fitCheck->isChecked();
	// No scroll bars while fitting, they would shrink the viewport again.
	const Qt::ScrollBarPolicy policy = fit ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded;
	ui->scrollArea->setHorizontalScrollBarPolicy(policy);
	ui->scrollArea->setVerticalScrollBarPolicy(policy);
	const QSize avail = (ui->scrollArea->viewport()->size() - QSize(8, 8)).expandedTo(QSize(16, 16));
	if (fit && (mImage.width() > avail.width() || mImage.height() > avail.height()))
		ui->imageLabel->setPixmap(QPixmap::fromImage(mImage.scaled(avail, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
	else
		ui->imageLabel->setPixmap(QPixmap::fromImage(mImage));
}

void PictureViewerDialog::save()
{
	QString ext = "jpg";
	if (mMime == "image/png") ext = "png";
	else if (mMime == "image/gif") ext = "gif";
	else if (mMime == "image/webp") ext = "webp";
	const QString path = QFileDialog::getSaveFileName(this, tr("Save picture"), "picture." + ext);
	if (path.isEmpty()) return;
	QFile f(path);
	if (!f.open(QIODevice::WriteOnly) || f.write(mData) != mData.size())
		QMessageBox::warning(this, windowTitle(), tr("Could not save the picture."));
}
