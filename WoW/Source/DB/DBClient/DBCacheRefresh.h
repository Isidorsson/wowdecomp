#ifndef WOW_SOURCE_DB_DBCLIENT_DBCACHEREFRESH_H
#define WOW_SOURCE_DB_DBCLIENT_DBCACHEREFRESH_H

#include <cstdint>
#include <string>

// Not in the original; dev builds only (WOWDECOMP_DEV_REMOTE). Asks the server again for rows the client keeps in its
// WDB caches (item, creature, gameobject, quest, npctext, page), so a change in the world database shows without
// deleting the Cache folder and restarting.
//
// The answer is unpacked over the cached row in place, so everything holding it sees the new values. A row the client
// has not cached is left alone: it is asked for the next time it is needed. A server that answers that the row no
// longer exists makes the client drop it, as it would for any query.

// cache is one of the names above. id 0 asks again for every row of it the client holds, up to a cap per call.
// Call it only while in the world: the queries go out on the world connection. message says what was sent.
bool DBCacheRefresh(const std::string& cache, int32_t id, std::string& message);

#endif
