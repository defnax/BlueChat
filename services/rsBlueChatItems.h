/*******************************************************************************
 * services/rsBlueChatItems.h                                                  *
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
/* The only item exchanged with friends: a BlueChat wire frame (BlueChatMesh.h).
 * Room content inside it is encrypted with the room key. */
#pragma once

#include <string>

#include "rsitems/rsserviceids.h"
#include "serialiser/rsserial.h"
#include "rsitems/rsitem.h"

const uint16_t RS_SERVICE_TYPE_BLUECHAT_PLUGIN = 0xb1c7;
const uint8_t  RS_PKT_SUBTYPE_BLUECHAT_DATA = 0x01;
const uint8_t  QOS_PRIORITY_RS_BLUECHAT = 3;

class RsBlueChatDataItem: public RsItem
{
public:
	RsBlueChatDataItem()
	    : RsItem(RS_PKT_VERSION_SERVICE, RS_SERVICE_TYPE_BLUECHAT_PLUGIN, RS_PKT_SUBTYPE_BLUECHAT_DATA)
	{ setPriorityLevel(QOS_PRIORITY_RS_BLUECHAT); }
	RsBlueChatDataItem(void *data, uint32_t size);   // deserialisation, throws on error
	virtual ~RsBlueChatDataItem() {}

	virtual void clear() override { payload.clear(); }
	virtual void serial_process(RsGenericSerializer::SerializeJob, RsGenericSerializer::SerializeContext&) override {}

	bool serialise(void *data, uint32_t &size);
	uint32_t serial_size() const;

	std::string payload;   // BlueChat wire frame
};

class RsBlueChatSerialiser: public RsSerialType
{
public:
	RsBlueChatSerialiser() : RsSerialType(RS_PKT_VERSION_SERVICE, RS_SERVICE_TYPE_BLUECHAT_PLUGIN) {}
	virtual ~RsBlueChatSerialiser() {}

	virtual uint32_t size(RsItem *item) override;
	virtual bool serialise(RsItem *item, void *data, uint32_t *size) override;
	virtual RsItem *deserialise(void *data, uint32_t *size) override;
};
