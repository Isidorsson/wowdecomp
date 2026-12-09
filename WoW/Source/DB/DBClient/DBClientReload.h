#ifndef WOW_SOURCE_DB_DBCLIENT_DBCLIENTRELOAD_H
#define WOW_SOURCE_DB_DBCLIENT_DBCLIENTRELOAD_H

#include <string>

// Not in the original; dev builds only (WOWDECOMP_DEV_REMOTE). Reads a client database again while the client runs.
//
// The new rows are read into memory of their own and the table is pointed at them; the old rows are never freed,
// because code all over the client keeps pointers to rows it looked up (a unit's display, an aura's spell). Those keep
// showing the old values until they look the row up again. Rows with new ids are found as soon as the call returns.
// A file whose column count or row size is not the record's, or whose length does not match its header, is refused
// before the table is touched: the loader would stop the client on it.

// Whether name ("DBFilesClient\\Spell.dbc", any case, / or \) is a table the client loads.
bool ClientDbIsTable(const char* name);

// Reloads the table and runs again what the client builds from it at start. message says what happened either way.
bool ClientDbReload(const char* name, std::string& message);

#endif
