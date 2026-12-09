#include "DevStreamSpinner.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <cstring>
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"

// The frame, in the interface's own Lua. Its art (Interface\DevStream\StreamSpinner.blp, retail's loading circle) is
// content, not code: without it the text still shows.
static const char* const SPINNER_LUA = R"lua(
local parent = UIParent or GlueParent
if not parent or DevStreamSpinnerFrame then return end

local SIZE = 72
local TURN_SECONDS = 1.1
local LINGER_SECONDS = 1.2
local FADE_SECONDS = 0.4

local f = CreateFrame("Frame", "DevStreamSpinnerFrame", parent)
f:SetWidth(SIZE)
f:SetHeight(SIZE)
f:SetPoint("CENTER", parent, "CENTER", 0, 160)
f:SetFrameStrata("TOOLTIP")
f:EnableMouse(false)
f:Hide()

local arc = f:CreateTexture(nil, "ARTWORK")
arc:SetAllPoints()
arc:SetTexture("Interface\\DevStream\\StreamSpinner")

local text = f:CreateFontString(nil, "OVERLAY", "GameFontNormal")
text:SetPoint("TOP", f, "BOTTOM", 0, 4)

local angle, linger = 0, nil

f:SetScript("OnUpdate", function(self, elapsed)
    angle = (angle - elapsed * 2 * math.pi / TURN_SECONDS) % (2 * math.pi)
    arc:SetRotation(angle)

    if not linger then
        return
    end

    linger = linger - elapsed

    if linger <= 0 then
        linger = nil
        self:Hide()
    elseif linger < FADE_SECONDS then
        self:SetAlpha(linger / FADE_SECONDS)
    end
end)

local function Files(count)
    return count == 1 and "1 file" or (count .. " files")
end

function DevStreamSpinner_Waiting(count)
    if count > 0 then
        linger = nil
        f:SetAlpha(1)
        text:SetText("Streaming " .. Files(count))
        f:Show()
    elseif not linger then
        f:Hide()
    end
end

function DevStreamSpinner_Done(count)
    text:SetText(Files(count) .. " streamed")
    f:SetAlpha(1)
    f:Show()
    linger = LINGER_SECONDS
end
)lua";

// The waiting count the interface was last told; another value is sent on. A ReloadUI makes the frame anew, hidden.
static uint32_t s_shownWaiting = 0;

// Calls the interface's fn(count), making the frame first when the interface has none (at start, after a ReloadUI).
static void CallSpinner(const char* fn, uint32_t count) {
    lua_State* L = FrameScript_GetContext();

    if (!L) {
        return;
    }

    int32_t top = lua_gettop(L);
    lua_getglobal(L, fn);

    if (!lua_isfunction(L, -1)) {
        lua_settop(L, top);

        if (luaL_loadbuffer(L, SPINNER_LUA, strlen(SPINNER_LUA), "DevStreamSpinner") || lua_pcall(L, 0, 0, 0)) {
            lua_settop(L, top);
            return;
        }

        lua_getglobal(L, fn);
    }

    if (lua_isfunction(L, -1)) {
        lua_pushnumber(L, count);
        lua_pcall(L, 1, 0, 0);
    }

    lua_settop(L, top);
}

void DevStreamSpinnerWaiting(uint32_t count) {
    if (count == s_shownWaiting) {
        return;
    }

    s_shownWaiting = count;
    CallSpinner("DevStreamSpinner_Waiting", count);
}

void DevStreamSpinnerDone(uint32_t count) {
    if (count) {
        CallSpinner("DevStreamSpinner_Done", count);
    }
}

#else

void DevStreamSpinnerWaiting(uint32_t count) {
}

void DevStreamSpinnerDone(uint32_t count) {
}

#endif
