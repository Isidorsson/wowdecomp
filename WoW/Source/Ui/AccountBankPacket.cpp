#include "WoW/Source/Ui/AccountBankPacket.h"
#include <utility>
#include "WoW/Source/Ui/StoragePacketStream.h"

static const uint8_t VERSION = 2;

static void ReadRow(StoragePacketReader& reader, AccountBankRow& row) {
    reader.Number(row.slot);
    reader.Number(row.guid);
    reader.Number(row.entry);
    reader.Number(row.count);
    reader.Number(row.quality);
    reader.Number(row.category);
    reader.Number(row.soulbound);
    reader.Number(row.canTake);
    reader.Number(row.durability);
    reader.Number(row.maxDurability);
    reader.String(row.link);
    reader.String(row.name);
    reader.String(row.icon);
    reader.String(row.boundTo);
}

static void ReadTab(StoragePacketReader& reader, AccountBankTab& tab) {
    reader.Number(tab.request);
    reader.Number(tab.tab);
    reader.Number(tab.tabs);
    reader.Number(tab.stacks);
    reader.Number(tab.status);
    reader.String(tab.message);
    uint16_t changed;
    reader.Number(changed);

    for (uint32_t i = 0; i < changed && reader.Ok(); i++) {
        tab.changed.emplace_back();
        reader.Number(tab.changed.back());
    }

    uint8_t rows;
    reader.Number(rows);

    for (uint32_t i = 0; i < rows && reader.Ok(); i++) {
        tab.rows.emplace_back();
        ReadRow(reader, tab.rows.back());
    }
}

bool ReadAccountBankMessage(const uint8_t* data, std::size_t size, AccountBankMessage& message) {
    StoragePacketReader reader(data, size);
    AccountBankMessage read;
    uint8_t version;
    reader.Number(version);
    reader.Number(read.type);

    if (!reader.Ok() || version != VERSION) {
        return false;
    }

    switch (read.type) {
        case AccountBankMessage::HELLO: {
            uint8_t enabled;
            reader.Number(enabled);
            reader.Number(read.tabs);
            reader.Number(read.slotsPerTab);
            read.enabled = enabled != 0;
            break;
        }

        case AccountBankMessage::TAB: {
            ReadTab(reader, read.tab);
            break;
        }

        case AccountBankMessage::COUNTS: {
            uint16_t size;
            reader.Number(size);

            for (uint32_t i = 0; i < size && reader.Ok(); i++) {
                read.counts.emplace_back();
                reader.Number(read.counts.back().entry);
                reader.Number(read.counts.back().count);
            }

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

std::vector<uint8_t> WriteAccountBankRequest(const AccountBankRequest& request) {
    StoragePacketWriter writer;
    writer.Number(VERSION);
    writer.Number(request.action);
    writer.Number(request.request);
    writer.Number(request.view);
    writer.Number(request.tab);
    writer.Number(request.slot);
    writer.Number(request.item);
    writer.Number(request.count);
    writer.Number(request.bag);
    writer.Number(request.bagSlot);
    writer.Number(request.destTab);
    writer.Number(request.destSlot);
    return writer.Data();
}
