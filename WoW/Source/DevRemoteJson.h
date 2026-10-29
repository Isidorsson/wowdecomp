#ifndef WOW_SOURCE_DEVREMOTEJSON_H
#define WOW_SOURCE_DEVREMOTEJSON_H

#include <cstdio>
#include <string>

// Appends text as a quoted JSON string. Control bytes are escaped; other bytes pass through as the client has them.
inline void DevRemoteJsonString(std::string& out, const char* text) {
    out += '"';

    for (const char* c = text ? text : ""; *c; c++) {
        unsigned char ch = static_cast<unsigned char>(*c);

        if (ch == '"' || ch == '\\') {
            out += '\\';
            out += *c;
        } else if (ch == '\n') {
            out += "\\n";
        } else if (ch == '\r') {
            out += "\\r";
        } else if (ch == '\t') {
            out += "\\t";
        } else if (ch < 0x20) {
            char escaped[8];
            snprintf(escaped, sizeof(escaped), "\\u%04x", ch);
            out += escaped;
        } else {
            out += *c;
        }
    }

    out += '"';
}

#endif
