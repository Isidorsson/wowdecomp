#include "WoW/Source/DB/DBClient/DBCacheRefresh.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include "WoW/Source/DB/DBClient/DBCache.h"
#include "WoW/Source/DB/DBClient/DBCacheInstances.h"

// Every row asked for is one packet, sent at once: the server's flood protection kicks a client that sends too many
// queries in a burst, so a call stops here and says how many it left.
static const uint32_t REFRESH_ALL_CAP = 100;

template <class T>
static bool Ask(DBCache<T, int32_t, HASHKEY_INT>& cache, int32_t id, std::string& message) {
    if (id) {
        auto* hash = cache.m_entries.Ptr(DBCacheHashKey(id), id);

        if (!hash) {
            message = "not cached; the client asks for it the next time it needs it";
        } else if (!hash->m_loaded || hash->m_dispatching) {
            message = "already being asked for";
        } else {
            cache.SendSingleQuery(hash);
            message = "asked again";
        }

        return true;
    }

    // Where the last call stopped, one per cache (each cache has its own row type), so calls walk the whole cache.
    static uint32_t s_resume = 0;
    uint32_t seen = 0;
    uint32_t sent = 0;
    uint32_t left = 0;

    for (auto* hash = cache.m_entries.m_fulllist.Head(); hash; hash = cache.m_entries.Next(hash)) {
        if (!hash->m_loaded || hash->m_dispatching || seen++ < s_resume) {
            continue;
        }

        if (sent < REFRESH_ALL_CAP) {
            cache.SendSingleQuery(hash);
            sent++;
        } else {
            left++;
        }
    }

    s_resume = left ? s_resume + sent : 0;
    message = "asked again for " + std::to_string(sent) + " rows" +
        (left ? ", " + std::to_string(left) + " left: run it again for the next" : ", the whole cache");
    return true;
}

bool DBCacheRefresh(const std::string& cache, int32_t id, std::string& message) {
    bool known = true;

    if (cache == "item") {
        Ask(g_itemDBCache, id, message);

        // The name cache holds the same items again (links, the loot window); one id costs one more packet.
        if (id) {
            std::string names;
            Ask(g_itemNameDBCache, id, names);
        }
    } else if (cache == "creature") {
        Ask(g_creatureDBCache, id, message);
    } else if (cache == "gameobject") {
        Ask(g_gameObjectDBCache, id, message);
    } else if (cache == "quest") {
        Ask(g_questDBCache, id, message);
    } else if (cache == "npctext") {
        Ask(g_npcTextDBCache, id, message);
    } else if (cache == "page") {
        Ask(g_pageTextCache, id, message);
    } else {
        known = false;
        message = "unknown cache '" + cache + "' (expected item, creature, gameobject, quest, npctext or page)";
    }

    if (known) {
        message = cache + (id ? " " + std::to_string(id) : std::string(" (all)")) + ": " + message;
    }

    return known;
}

#else

bool DBCacheRefresh(const std::string& cache, int32_t id, std::string& message) {
    return false;
}

#endif
