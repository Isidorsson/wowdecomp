#include <cstdarg>
#include <cstdint>
#include <cstdlib>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/ConsoleBase/ConsoleCommand.h"
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Os/OsFile.h"
#include "Engine/Source/Os/System.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Tools/Tests/Check.h"

// A command's key is the CVar's own name, not a copy, so a command left behind by a deleted CVar holds freed memory.
// These look nodes up by hash alone: comparing names would read that freed memory.
namespace {

constexpr uint32_t SCOPE_ACCOUNT = CVAR_ARCHIVE_SCOPE::CVAR_SCOPE_ACCOUNT;
constexpr uint32_t SCOPE_CHARACTER = CVAR_ARCHIVE_SCOPE::CVAR_SCOPE_CHARACTER;

int32_t PlainCommand(const char*, const char*) {
    return 1;
}

CONSOLECOMMAND* FirstNode(const char* name) {
    uint32_t hash = SStrHashHT(name);

    for (CONSOLECOMMAND* cmd = g_consoleCommandHash.m_fulllist.Head(); cmd; cmd = g_consoleCommandHash.m_fulllist.Next(cmd)) {
        if (cmd->m_hashval == hash) {
            return cmd;
        }
    }

    return nullptr;
}

int NodeCount(const char* name) {
    uint32_t hash = SStrHashHT(name);
    int count = 0;

    for (CONSOLECOMMAND* cmd = g_consoleCommandHash.m_fulllist.Head(); cmd; cmd = g_consoleCommandHash.m_fulllist.Next(cmd)) {
        count += cmd->m_hashval == hash;
    }

    return count;
}

CVar* RegisterCVar(const char* name, uint32_t scope) {
    return CVar::Register(name, nullptr, scope, "1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
}

}

TEST(DeletingAccountCVarsRemovesTheirCommands) {
    RegisterCVar("lifetimeAccount", SCOPE_ACCOUNT);
    CHECK(NodeCount("lifetimeAccount") == 1);

    CVar::DeleteAccountCVars();

    CHECK(NodeCount("lifetimeAccount") == 0);
}

TEST(DeletingCharacterCVarsRemovesTheirCommands) {
    RegisterCVar("lifetimeCharacter", SCOPE_CHARACTER);
    CHECK(NodeCount("lifetimeCharacter") == 1);

    CVar::DeleteCharacterCVars();

    CHECK(NodeCount("lifetimeCharacter") == 0);
}

TEST(ReregisteredCVarOwnsItsOnlyCommand) {
    RegisterCVar("lifetimeRelogin", SCOPE_ACCOUNT);
    CVar::DeleteAccountCVars();

    CVar* again = RegisterCVar("lifetimeRelogin", SCOPE_ACCOUNT);

    CHECK(NodeCount("lifetimeRelogin") == 1);
    CONSOLECOMMAND* cmd = FirstNode("lifetimeRelogin");
    CHECK(cmd && cmd->m_key.m_str == again->m_key.m_str);

    CVar::DeleteAccountCVars();
}

TEST(DeletingOneScopeKeepsTheOthers) {
    RegisterCVar("lifetimeKeptConfig", CVAR_ARCHIVE_SCOPE::CVAR_SCOPE_CONFIG);
    RegisterCVar("lifetimeKeptCharacter", SCOPE_CHARACTER);

    CVar::DeleteAccountCVars();

    CHECK(CVar::Lookup("lifetimeKeptConfig") != nullptr);
    CHECK(NodeCount("lifetimeKeptConfig") == 1);
    CHECK(CVar::Lookup("lifetimeKeptCharacter") != nullptr);
    CHECK(NodeCount("lifetimeKeptCharacter") == 1);

    CVar::DeleteCharacterCVars();
}

TEST(CommandRegisteredFirstOutlivesCVarOfTheSameName) {
    static const char* const name = "lifetimeShared";
    CHECK(ConsoleCommandRegister(name, PlainCommand, CATEGORY_DEFAULT, nullptr) == 1);

    RegisterCVar(name, SCOPE_ACCOUNT);
    CVar::DeleteAccountCVars();

    CHECK(NodeCount(name) == 1);
    CONSOLECOMMAND* cmd = FirstNode(name);
    CHECK(cmd && cmd->m_handler == PlainCommand && cmd->m_key.m_str == name);

    ConsoleCommandUnregister(name);
}

// What ConsoleVar.cpp and ConsoleCommand.cpp call but these tests never reach.
void* STORMAPI SMemAlloc(size_t bytes, const char*, int32_t, uint32_t flags) {
    return (flags & SMEM_FLAG_ZEROMEMORY) ? std::calloc(1, bytes) : std::malloc(bytes);
}

int32_t STORMAPI SMemFree(void* ptr, const char*, int32_t, uint32_t) {
    std::free(ptr);
    return 1;
}

void* STORMAPI SMemReAlloc(void* ptr, size_t bytes, const char*, int32_t, uint32_t) {
    return std::realloc(ptr, bytes);
}

int32_t SFile::GetBasePath(char* buffer, uint32_t) {
    buffer[0] = '\0';
    return 1;
}

void STORMAPI SErrSetLastError(uint32_t) {}
void ConsoleCommandExecute(const char*, int32_t) {}
void ConsolePostClose() {}
void ConsolePrintf(const char*, ...) {}
void ConsoleWrite(const char*, COLOR_T) {}
void ConsoleWriteA(const char*, COLOR_T, ...) {}
void OsValidateFunctionPointer(const void*) {}
bool OsCloseFile(HOSFILE) { return true; }
int32_t OsCreateDirectory(const char*, int32_t) { return 1; }
HOSFILE OsCreateFile(const char*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) { return OS_INVALID_FILE; }
int32_t OsDeleteFile(const char*) { return 1; }
int32_t OsFileExists(const char*) { return 0; }
uint32_t OsGetFileAttributes(const char*) { return 0; }
uint64_t OsGetFileSize(HOSFILE) { return 0; }
int32_t OsReadFile(HOSFILE, void*, uint32_t, uint32_t*) { return 0; }
int32_t OsWriteFile(HOSFILE, const void*, uint32_t, uint32_t*) { return 0; }
