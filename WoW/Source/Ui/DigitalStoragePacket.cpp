#include "WoW/Source/Ui/DigitalStoragePacket.h"
#include <utility>
#include "WoW/Source/Ui/StoragePacketStream.h"

static const uint8_t VERSION = 3;

static void ReadRow(StoragePacketReader& reader, DigitalStorageRow& row) {
    reader.Number(row.guid);

    if (!row.guid) {
        return;
    }

    reader.Number(row.entry);
    reader.Number(row.count);
    reader.Number(row.quality);
    reader.Number(row.favorite);
    reader.Number(row.category);
    reader.Number(row.inventoryType);
    reader.Number(row.soulbound);
    reader.Number(row.durability);
    reader.Number(row.maxDurability);
    reader.String(row.link);
    reader.String(row.name);
    reader.String(row.icon);
    reader.Number(row.newSerial);
    reader.Number(row.slot);
}

static void ReadPage(StoragePacketReader& reader, DigitalStoragePage& page) {
    reader.Number(page.request);
    reader.Number(page.capacity);
    reader.Number(page.used);
    reader.Number(page.total);
    reader.Number(page.offset);
    reader.Number(page.upgradePrice);
    reader.Number(page.upgradeSlots);
    reader.Number(page.status);
    reader.String(page.message);
    uint8_t rows;
    reader.Number(rows);

    for (uint32_t i = 0; i < rows && reader.Ok(); i++) {
        page.rows.emplace_back();
        ReadRow(reader, page.rows.back());
    }

    reader.Number(page.items);
    uint8_t parts;
    reader.Number(parts);

    for (uint32_t i = 0; i < parts && reader.Ok(); i++) {
        page.parts.emplace_back();
        reader.Number(page.parts.back().group);
        reader.Number(page.parts.back().rows);
        reader.Number(page.parts.back().items);
    }
}

static void ReadArrangement(StoragePacketReader& reader, DigitalStorageArrangement& arrangement) {
    uint8_t hasOwnOrder;
    reader.Number(hasOwnOrder);
    arrangement.hasOwnOrder = hasOwnOrder != 0;
    uint8_t groups;
    reader.Number(groups);

    for (uint32_t i = 0; i < groups && reader.Ok(); i++) {
        arrangement.groups.emplace_back();
        reader.Number(arrangement.groups.back().id);
        reader.String(arrangement.groups.back().name);
    }
}

static void ReadCounts(StoragePacketReader& reader, std::vector<DigitalStorageCount>& counts) {
    uint16_t size;
    reader.Number(size);

    for (uint32_t i = 0; i < size && reader.Ok(); i++) {
        counts.emplace_back();
        reader.Number(counts.back().entry);
        reader.Number(counts.back().count);
        reader.Number(counts.back().totemCategory);
    }
}

bool ReadDigitalStorageMessage(const uint8_t* data, std::size_t size, DigitalStorageMessage& message) {
    StoragePacketReader reader(data, size);
    DigitalStorageMessage read;
    uint8_t version;
    reader.Number(version);
    reader.Number(read.type);

    if (!reader.Ok() || version != VERSION) {
        return false;
    }

    switch (read.type) {
        case DigitalStorageMessage::HELLO: {
            uint8_t enabled;
            reader.Number(enabled);
            read.enabled = enabled != 0;
            break;
        }

        case DigitalStorageMessage::PAGE: {
            ReadPage(reader, read.page);
            break;
        }

        case DigitalStorageMessage::COUNTS: {
            ReadCounts(reader, read.counts);
            break;
        }

        case DigitalStorageMessage::FAVORITES: {
            uint16_t size;
            reader.Number(size);

            for (uint32_t i = 0; i < size && reader.Ok(); i++) {
                read.favorites.emplace_back();
                reader.Number(read.favorites.back());
            }

            break;
        }

        case DigitalStorageMessage::CRAFTING: {
            reader.Number(read.craftSource);
            break;
        }

        case DigitalStorageMessage::ARRANGEMENT: {
            ReadArrangement(reader, read.arrangement);
            break;
        }

        case DigitalStorageMessage::CHANGED: {
            break;
        }

        default: {
            return false;
        }
    }

    if (!reader.Finished()) {
        return false;
    }

    message = std::move(read);
    return true;
}

std::vector<uint8_t> WriteDigitalStorageRequest(const DigitalStorageRequest& request) {
    StoragePacketWriter writer;
    writer.Number(VERSION);
    writer.Number(request.action);
    writer.Number(request.request);
    writer.Number(request.item);
    writer.Number(request.count);
    writer.Number(request.offset);
    writer.Number(request.pageSize);
    writer.Number(request.category);
    writer.Number(request.sort);
    writer.Number(request.destBag);
    writer.Number(request.destSlot);
    writer.Number(request.target);
    writer.String(request.text);
    writer.String(request.search);
    writer.Number(request.flags);
    return writer.Data();
}
