/*******************************************************************************
 * gui/ColorPaletteDialog.cpp                                                  *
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

#include "gui/ColorPaletteDialog.h"
#include "ui_ColorPaletteDialog.h"

#include <QColorDialog>
#include <QGuiApplication>
#include <QScreen>
#include <QToolButton>

#include "services/BlueChatMarkup.h"

ColorPaletteDialog::ColorPaletteDialog(QWidget *parent, bool background)
    : QDialog(parent), ui(new Ui::ColorPaletteDialog)
{
	ui->setupUi(this);
	setAttribute(Qt::WA_DeleteOnClose);
	ui->titleLabel->setText(background ? tr("Background color") : tr("Text color"));

	auto addSwatch = [this](QGridLayout *grid, int index, int row, int col) {
		const QColor c(QString::fromLatin1(BlueChat::paletteColor(index)));
		QToolButton *b = new QToolButton(this);
		b->setFixedSize(20, 20);
		b->setAutoRaise(false);
		b->setToolTip(QString("%1  %2").arg(index, 2, 10, QLatin1Char('0')).arg(c.name()));
		b->setStyleSheet(QString("QToolButton { background: %1; border: 1px solid #888; border-radius: 3px; }"
		                         "QToolButton:hover { border: 2px solid #1b6fc0; }").arg(c.name()));
		connect(b, &QToolButton::clicked, this, [this, c]() { choose(c); });
		grid->addWidget(b, row, col);
	};
	// 0..15: classic mIRC colors on two rows
	for (int i = 0; i < 16; ++i) addSwatch(ui->classicGrid, i, i / 8, i % 8);
	// 16..98: extended palette, 12 per row (last row: greys)
	for (int i = 16; i < BlueChat::PALETTE_SIZE; ++i) addSwatch(ui->extendedGrid, i, (i - 16) / 12, (i - 16) % 12);

	connect(ui->defaultButton, &QPushButton::clicked, this, [this]() { choose(QColor()); });
	connect(ui->customButton, &QPushButton::clicked, this, [this]() {
		hide();
		const QColor c = QColorDialog::getColor(Qt::black, parentWidget(), tr("Custom color"));
		if (c.isValid()) emit colorSelected(c);
		close();
	});
}

ColorPaletteDialog::~ColorPaletteDialog()
{
	delete ui;
}

void ColorPaletteDialog::popup(const QPoint &globalPos)
{
	setWindowFlags(Qt::Popup);
	adjustSize();
	QPoint p(globalPos.x(), globalPos.y() - height() - 4);
	if (QScreen *s = QGuiApplication::screenAt(globalPos))
	{
		const QRect r = s->availableGeometry();
		if (p.y() < r.top()) p.setY(globalPos.y() + 24);
		if (p.x() + width() > r.right()) p.setX(r.right() - width());
	}
	move(p);
	show();
}

void ColorPaletteDialog::choose(const QColor &c)
{
	emit colorSelected(c);
	close();
}
