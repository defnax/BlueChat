/*******************************************************************************
 * services/rsBlueChatItems.cc                                                 *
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

#include <stdexcept>
#include <iostream>

#include "serialiser/rsbaseserial.h"
#include "services/rsBlueChatItems.h"

static const uint32_t MAX_ANNOUNCE_SIZE = 128 * 1024;

uint32_t RsBlueChatDataItem::serial_size() const
{
	return 8 + getRawStringSize(payload);
}

bool RsBlueChatDataItem::serialise(void *data, uint32_t &pktsize)
{
	const uint32_t tlvsize = serial_size();
	if (pktsize < tlvsize) return false;
	pktsize = tlvsize;

	uint32_t offset = 8;
	bool ok = setRsItemHeader(data, tlvsize, PacketId(), tlvsize);
	ok &= setRawString(data, tlvsize, &offset, payload);
	return ok && offset == tlvsize;
}

RsBlueChatDataItem::RsBlueChatDataItem(void *data, uint32_t pktsize)
    : RsItem(RS_PKT_VERSION_SERVICE, RS_SERVICE_TYPE_BLUECHAT_PLUGIN, RS_PKT_SUBTYPE_BLUECHAT_DATA)
{
	const uint32_t rstype = getRsItemId(data);
	const uint32_t rssize = getRsItemSize(data);
	if (RS_PKT_VERSION_SERVICE != getRsItemVersion(rstype)
	        || RS_SERVICE_TYPE_BLUECHAT_PLUGIN != getRsItemService(rstype)
	        || RS_PKT_SUBTYPE_BLUECHAT_DATA != getRsItemSubType(rstype))
		throw std::runtime_error("Wrong packet type");
	if (pktsize < rssize || rssize > MAX_ANNOUNCE_SIZE)
		throw std::runtime_error("Bad packet size");

	uint32_t offset = 8;
	if (!getRawString(data, rssize, &offset, payload) || offset != rssize)
		throw std::runtime_error("Serialization error");
}

uint32_t RsBlueChatSerialiser::size(RsItem *item)
{
	RsBlueChatDataItem *a = dynamic_cast<RsBlueChatDataItem*>(item);
	return a ? a->serial_size() : 0;
}

bool RsBlueChatSerialiser::serialise(RsItem *item, void *data, uint32_t *size)
{
	RsBlueChatDataItem *a = dynamic_cast<RsBlueChatDataItem*>(item);
	return a && a->serialise(data, *size);
}

RsItem *RsBlueChatSerialiser::deserialise(void *data, uint32_t *pktsize)
{
	if (!data || *pktsize < 8) return nullptr;
	const uint32_t rstype = getRsItemId(data);
	if (RS_PKT_VERSION_SERVICE != getRsItemVersion(rstype) || RS_SERVICE_TYPE_BLUECHAT_PLUGIN != getRsItemService(rstype))
		return nullptr;
	try
	{
		if (getRsItemSubType(rstype) == RS_PKT_SUBTYPE_BLUECHAT_DATA)
			return new RsBlueChatDataItem(data, *pktsize);
	}
	catch (std::exception &e)
	{
		std::cerr << "BlueChat: deserialisation error: " << e.what() << std::endl;
	}
	return nullptr;
}
