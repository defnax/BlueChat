/*******************************************************************************
 * gui/ColorPaletteDialog.h                                                    *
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
/* mIRC style color palette (99 colors), shown as a popup. */
#pragma once

#include <QColor>
#include <QDialog>

namespace Ui { class ColorPaletteDialog; }

class ColorPaletteDialog : public QDialog
{
	Q_OBJECT

public:
	ColorPaletteDialog(QWidget *parent, bool background);
	~ColorPaletteDialog() override;

	// Shows the palette as a popup above the given global position.
	void popup(const QPoint &globalPos);

signals:
	void colorSelected(const QColor &color);   // invalid colour = default

private:
	void choose(const QColor &c);

	Ui::ColorPaletteDialog *ui;
};
