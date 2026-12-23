#ifndef WOW_SOURCE_UI_STORAGEPACKETSTREAM_H
#define WOW_SOURCE_UI_STORAGEPACKETSTREAM_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Not in the original. Reads and writes the message bodies of the digital storage and the account bank: numbers
// little-endian, strings UTF-8 with a NUL at the end. Pure: no engine, no Lua.

// Every read past the end fails, and so does every read after it, so a caller may check once at the end of a run
class StoragePacketReader {
    public:
    StoragePacketReader(const uint8_t* data, std::size_t size) : m_data(data), m_left(size) {
    }

    template <class T>
    void Number(T& value) {
        value = 0;

        if (!this->Has(sizeof(T))) {
            return;
        }

        for (std::size_t i = 0; i < sizeof(T); i++) {
            value |= static_cast<T>(static_cast<T>(this->m_data[i]) << (8 * i));
        }

        this->Skip(sizeof(T));
    }

    void String(std::string& value) {
        const void* end = this->m_ok && this->m_left ? memchr(this->m_data, 0, this->m_left) : nullptr;

        if (!end) {
            this->m_ok = false;
            return;
        }

        std::size_t length = static_cast<const uint8_t*>(end) - this->m_data;
        value.assign(reinterpret_cast<const char*>(this->m_data), length);
        this->Skip(length + 1);
    }

    bool Ok() const {
        return this->m_ok;
    }

    bool Finished() const {
        return this->m_ok && !this->m_left;
    }

    private:
    const uint8_t* m_data;
    std::size_t m_left;
    bool m_ok = true;

    bool Has(std::size_t bytes) {
        this->m_ok = this->m_ok && this->m_left >= bytes;
        return this->m_ok;
    }

    void Skip(std::size_t bytes) {
        this->m_data += bytes;
        this->m_left -= bytes;
    }
};

class StoragePacketWriter {
    public:
    template <class T>
    void Number(T value) {
        for (std::size_t i = 0; i < sizeof(T); i++) {
            this->m_data.push_back(static_cast<uint8_t>(value >> (8 * i)));
        }
    }

    void String(const char* text) {
        this->m_data.insert(this->m_data.end(), text, text + strlen(text) + 1);
    }

    const std::vector<uint8_t>& Data() const {
        return this->m_data;
    }

    private:
    std::vector<uint8_t> m_data;
};

#endif
