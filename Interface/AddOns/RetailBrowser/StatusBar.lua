-- The status bar along the frame's bottom, under every page (so the Build page has it too): the index status, Index
-- at login, short key hints and the key owner button (who has the keys), stopping short of the resize grip.
-- RB.SetStatus writes the status text.

local RB = RetailBrowser
local L = RB.LAYOUT
local Layout = RB.Layout

local STATUS_WIDTH = 180
local GRIP_GAP = 12
local KEYS_WIDTH = 110

local bar = CreateFrame("Frame", nil, RB.frame)
bar:SetPoint("BOTTOMLEFT", Layout.PAD, L.statusBottom)
bar:SetPoint("BOTTOMRIGHT", -(RB.GRIP_REACH + GRIP_GAP), L.statusBottom)
bar:SetHeight(L.statusHeight)

local status = RB.CreateText(bar, "RetailBrowserLabelFont")
status:SetPoint("LEFT", 0, 0)
status:SetSize(STATUS_WIDTH, 12)

function RB.SetStatus(text)
    status:SetText(text or "")
end

local atLogin = CreateFrame("CheckButton", "RetailBrowserIndexAtLogin", bar, "UICheckButtonTemplate")
atLogin:SetSize(20, 20)
atLogin:SetPoint("LEFT", status, "RIGHT", 8, 0)
local atLoginText = _G[atLogin:GetName() .. "Text"]
atLoginText:SetFontObject(RetailBrowserLabelFont)
atLoginText:SetText("Index at login")
atLogin:SetScript("OnClick", function(self) RB.SetIndexAtLogin(self:GetChecked()) end)
atLogin:SetScript("OnShow", function(self) self:SetChecked(RB.IndexAtLogin()) end)
RB.AttachTip(atLogin, "indexAtLogin")

local keysButton = RB.CreateButton(bar, "", KEYS_WIDTH, 18, function() RB.ToggleGridKeys() end)
keysButton:SetPoint("RIGHT", 0, 0)
RB.AttachTip(keysButton, "keys")

local hints = RB.CreateText(bar, "RetailBrowserLabelFont", "RIGHT")
hints:SetPoint("LEFT", atLoginText, "RIGHT", 12, 0)
hints:SetPoint("RIGHT", keysButton, "LEFT", -8, 0)
hints:SetHeight(12)

-- The key owner badge: lit while the browser has the keys, plain when the game has them. The hints stay short; each
-- button's tooltip names its key.
local OWNER_TEXT = {
    grid = "Keys: grid", search = "Keys: search", filter = "Keys: filter", build = "Keys: Build", game = "Keys: game",
}
local OWNER_HINTS = {
    grid = "Up/Dn move   Space check   Right-click menu   Ctrl+C copy id   / search   O D U R tabs   B SQL",
    search = "Typing searches the whole index.   Enter or Esc: back to the grid.",
    filter = "Range: 200-  -300  100-200  >=5  =5.   Tab next filter, Enter or Esc: back to the grid.",
    build = "Ctrl+Enter copy   Ctrl+S export   Esc back to the list   Mouse off the window: keys to the game",
    game = "The game has the keys, so you can move. Click the list or the inspector to give them to the grid.",
    gameBuild = "The game has the keys, so you can move. Click the page to give them to the Build page.",
}

function RB.ShowKeyOwner(owner)
    keysButton:SetLabel(OWNER_TEXT[owner] or OWNER_TEXT.game)
    keysButton:SetOn(owner ~= "game" and OWNER_TEXT[owner] ~= nil)
    hints:SetText(OWNER_HINTS[Layout.KeyHint(owner, RB.page, OWNER_HINTS)])
end
