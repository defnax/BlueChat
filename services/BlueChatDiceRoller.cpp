/*******************************************************************************
 * services/BlueChatDiceRoller.cpp                                             *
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

#include "BlueChatDiceRoller.h"
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QObject>
namespace BlueChatDiceRoller {
bool roll(const QString& expression, QString& result, QString& error)
{
 const QString input=expression.trimmed(); if(input.isEmpty()){error=QObject::tr("Usage: /roll [count]d[sides] [+ ...]");return false;}
 const auto parts=input.split(QRegularExpression("\\s*\\+\\s*"),Qt::SkipEmptyParts); if(parts.isEmpty()||parts.size()>12){error=QObject::tr("Invalid dice expression.");return false;}
 QRegularExpression re("^(?:(\\d+)\\s*)?[dD](\\d+)$"); QStringList values; int total=0,countTotal=0;
 for(const QString& part:parts){auto m=re.match(part.trimmed());if(!m.hasMatch()){error=QObject::tr("Invalid dice: %1").arg(part);return false;} bool ok1=true,ok2=false; int n=m.captured(1).isEmpty()?1:m.captured(1).toInt(&ok1),s=m.captured(2).toInt(&ok2); if(!ok1||!ok2||n<1||n>100||s<2||s>1000||countTotal+n>100){error=QObject::tr("Dice limits: 1-100 dice, 2-1000 sides.");return false;} for(int i=0;i<n;++i){int v=int(QRandomGenerator::global()->bounded(s))+1;values<<QString::number(v);total+=v;} countTotal+=n;}
 result=QStringLiteral("DICE:%1|%2|%3").arg(input,values.join(","),QString::number(total)); return true;
}
}
