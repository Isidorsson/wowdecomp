-- The list's one-line footer: "N checked" with Build SQL (the primary action), Try on (items and sets) and Clear while
-- rows are checked, Clear history on the History list, and on the right the pager ("1-50 of 340, page 1 / 7" with
-- previous and next; a saved list says how many rows it has instead). The other checked-row actions are functions in
-- BulkActions.lua for the keys and the More menu.

local RB = RetailBrowser
local L = RB.LAYOUT

local GAP = 4
local BUTTON_HEIGHT = 20
local PAGE_BUTTON = 24
local LABEL_WIDTH = 70

local bar = CreateFrame("Frame", nil, RB.mainCol)
bar:SetPoint("BOTTOMLEFT", 0, 0)
bar:SetPoint("BOTTOMRIGHT", 0, 0)
bar:SetHeight(L.bulkHeight)

local label = RB.CreateText(bar, "GameFontNormalSmall")
label:SetPoint("LEFT", 2, 0)
label:SetWidth(LABEL_WIDTH)

local ITEMS = { item = true, set = true }
local buttons = {}
local function AddButton(tipKey, text, width, onClick, kinds)
    local button = RB.CreateButton(bar, text, width, BUTTON_HEIGHT, onClick)
    button.kinds = kinds
    button:SetPoint("LEFT", buttons[#buttons] or label, "RIGHT", GAP, 0)
    RB.AttachTip(button, tipKey)
    buttons[#buttons + 1] = button
    return button
end

AddButton("bulk_build", "Build SQL", 84, function() RB.ShowBuild() end, RB.BUILD_TABLES):SetPrimary(true)
AddButton("bulk_try", "Try on", 60, function() RB.BulkTryOn() end, ITEMS)
AddButton("bulk_clear", "Clear", 52, function() RB.ClearChecks() end)

function RB.ClearHistoryNow()
    RB.ClearHistory()
    if RB.state.source == "history" then
        RB.ShowSaved("history")
    end
    RB.RefreshTabs()
end

local clearHistory = RB.CreateButton(bar, "Clear history " .. RB.Key("Ctrl+Del"), 130, BUTTON_HEIGHT,
    function() RB.ClearHistoryNow() end)
RB.AttachTip(clearHistory, "clearHistory")

local nextPage = RB.CreateButton(bar, ">", PAGE_BUTTON, BUTTON_HEIGHT, function() RB.TurnPage(1) end)
nextPage:SetPoint("RIGHT", 0, 0)
RB.AttachTip(nextPage, "nextPage")
local prevPage = RB.CreateButton(bar, "<", PAGE_BUTTON, BUTTON_HEIGHT, function() RB.TurnPage(-1) end)
prevPage:SetPoint("RIGHT", nextPage, "LEFT", -2, 0)
RB.AttachTip(prevPage, "prevPage")
local pageText = RB.CreateText(bar, "RetailBrowserValueFont", "RIGHT")
pageText:SetHeight(12)

local function Paged()
    local result = RB.result
    return result ~= nil and RB.state.source == "search" and result.pages > 1
end

-- The page text sits between the shown left-hand controls and the pager's buttons (it truncates rather than
-- overlap them).
local function PlaceFooter(checked)
    local last = checked and buttons[#buttons] or nil
    clearHistory:ClearAllPoints()
    clearHistory:SetPoint("LEFT", last or bar, last and "RIGHT" or "LEFT", last and GAP or 0, 0)
    local leftmost = clearHistory:IsShown() and clearHistory or last
    local paged = Paged()
    RB.Shown(prevPage, paged)
    RB.Shown(nextPage, paged)
    pageText:ClearAllPoints()
    pageText:SetPoint("LEFT", leftmost or bar, leftmost and "RIGHT" or "LEFT", 8, 0)
    pageText:SetPoint("RIGHT", paged and prevPage or bar, paged and "LEFT" or "RIGHT", paged and -6 or 0, 0)
    if paged then
        prevPage:SetEnabled(RB.state.page > 1)
        nextPage:SetEnabled(RB.state.page < RB.result.pages)
    end
end

function RB.SetPageText(text)
    pageText:SetText(text or "")
    PlaceFooter(#RB.CheckedRows() > 0)
end

function RB.RefreshBulk()
    local rows = RB.CheckedRows()
    local count = #rows
    local kind = rows[1] and rows[1].kind
    label:SetText(RB.CheckedText(count))
    RB.Shown(label, count > 0)
    for _, button in ipairs(buttons) do
        RB.Shown(button, count > 0)
        button:SetEnabled(not button.kinds or (kind and button.kinds[kind]))
    end
    RB.Shown(clearHistory, RB.state.source == "history")
    PlaceFooter(count > 0)
    if RB.OnChecksChanged then
        RB.OnChecksChanged(count)
    end
end
