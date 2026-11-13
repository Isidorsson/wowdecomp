-- The Build SQL page (RB.ShowPage("build")): the whole body between the title and the status bar while the Build SQL
-- bottom tab is selected. A header with "< <List>" back (Esc), the title, the scope switch (a segmented control:
-- Focused row / Checked N / Whole page N) and the entry range; the confirm bar Apply opens; then three numbered panes
-- in insets: 1 Queue (BuildQueue.lua), 2 Options (BuildOptions.lua and the files after it) and 3 Review
-- (BuildOutput.lua). Opening it or a click on it gives the page the keys, and the mouse leaving the window hands them
-- back to the game (Keys.lua): Esc closes the confirm bar, else goes back (never closing the window, Window.lua);
-- Ctrl+Enter copies the SQL, Ctrl+S exports it.

local RB = RetailBrowser
local T = RB.THEME

local PAD = 10
local HEADER_HEIGHT = 36
local CONFIRM_HEIGHT = 32
local PANE_HEAD = 26
local PANE_GAP = 10
local QUEUE_WIDTH = 270
local OPTIONS_WIDTH = 340
local OPTIONS_SCROLLBAR_SPACE = 22
local OPTIONS_BOTTOM_SPACE = 12
local SCOPE_WIDTH = 112
-- The segments overlap by their rims, so the three read as one control.
local SEGMENT_OVERLAP = 3
local SEGMENT_MARK_HEIGHT = 2
local SEGMENT_MARK_INSET = 8
local SCOPES = { "focused", "checked", "page" }

local page = CreateFrame("Frame", nil, RB.buildCol)
page:SetAllPoints()
page:EnableMouse(true)
RB.buildPage = page

-- Header.
local header = CreateFrame("Frame", nil, page)
header:SetPoint("TOPLEFT")
header:SetPoint("TOPRIGHT")
header:SetHeight(HEADER_HEIGHT)

local back = RB.CreateButton(header, "< Creatures", 104, 22, function() RB.BuildEscape() end)
back:SetPoint("LEFT", 0, 0)
RB.AttachTip(back, "build_back")
local title = RB.CreateText(header, "GameFontNormalLarge")
title:SetPoint("LEFT", back, "RIGHT", 14, 0)
title:SetText("Build SQL")

-- The scope switch: the on segment is drawn pressed with a gold mark under its label.
local scopeButtons = {}
for i, scope in ipairs(SCOPES) do
    local button = RB.CreateButton(header, "", SCOPE_WIDTH, 24, function() RB.ChooseBuildScope(scope) end)
    button:SetPoint("LEFT", i == 1 and title or scopeButtons[i - 1], "RIGHT", i == 1 and 18 or -SEGMENT_OVERLAP, 0)
    button.mark = RB.CreateFill(button, "OVERLAY", T.segmentOn)
    button.mark:ClearAllPoints()
    button.mark:SetPoint("BOTTOMLEFT", SEGMENT_MARK_INSET, 4)
    button.mark:SetPoint("BOTTOMRIGHT", -SEGMENT_MARK_INSET, 4)
    button.mark:SetHeight(SEGMENT_MARK_HEIGHT)
    button.scope = scope
    RB.AttachTip(button, "scope_" .. scope)
    scopeButtons[i] = button
end

local range = RB.CreateText(header, "RetailBrowserValueFont", "RIGHT")
range:SetPoint("RIGHT", -PAD, 0)

-- labels: { focused, checked, page } texts; scope: the one that is on; rangeText: "9000000–9000002" or nil.
function RB.RefreshBuildHeader(labels, scope, rangeText)
    for _, button in ipairs(scopeButtons) do
        local on = button.scope == scope
        button:SetLabel(labels[button.scope])
        button:SetOn(on)
        RB.Shown(button.mark, on)
    end
    range:SetText(rangeText and (RB.Colored("Entries ", T.label) .. rangeText) or "")
    local list = RB.state.source == "search" and RB.KindLabel(RB.state.kind) or RB.KindLabel(RB.state.source)
    back:SetLabel("< " .. list:gsub("^%l", string.upper))
end

-- The confirm bar: Apply asks here before anything is written.
local confirm = CreateFrame("Frame", nil, page)
confirm:SetPoint("TOPLEFT", header, "BOTTOMLEFT", 0, 0)
confirm:SetPoint("TOPRIGHT", header, "BOTTOMRIGHT", 0, 0)
confirm:SetHeight(CONFIRM_HEIGHT)
confirm:SetBackdrop(RB.FLAT_BACKDROP)
RB.SetBack(confirm, T.confirm)
RB.SetBorder(confirm, T.confirmBorder)
confirm:Hide()
local go = RB.CreateButton(confirm, "Apply", 120, 22, function() RB.ApplyBuildSql() end)
go:SetPoint("RIGHT", -PAD, 0)
go:SetVariant("confirm")
local cancel = RB.CreateButton(confirm, "Cancel", 70, 22, function() RB.HideApplyConfirm() end)
cancel:SetPoint("RIGHT", go, "LEFT", -6, 0)
-- The count first and large, so a build of 50 rows never reads like one.
local count = RB.CreateText(confirm, "GameFontNormalLarge")
count:SetPoint("LEFT", PAD, 0)
RB.SetColor(count, T.pending)
local question = RB.CreateText(confirm, "RetailBrowserButtonFont")
question:SetPoint("LEFT", count, "RIGHT", 10, 0)
question:SetPoint("RIGHT", cancel, "LEFT", -10, 0)
RB.SetColor(question, T.confirmText)

-- A numbered pane: an inset with its gold head ("1  Queue") and a body under it.
local function Pane(number, name, width)
    local pane = CreateFrame("Frame", nil, page)
    RB.PaintInset(pane)
    if width then pane:SetWidth(width) end
    pane.title = RB.CreateText(pane, "GameFontNormal")
    pane.title:SetPoint("TOPLEFT", 10, -7)
    pane.title:SetText(number .. "  " .. name)
    pane.body = CreateFrame("Frame", nil, pane)
    pane.body:SetPoint("TOPLEFT", 0, -PANE_HEAD)
    pane.body:SetPoint("BOTTOMRIGHT")
    return pane
end

RB.buildPanes = { queue = Pane(1, "Queue", QUEUE_WIDTH), options = Pane(2, "Options", OPTIONS_WIDTH), review = Pane(3, "Review") }
RB.buildQueueCol, RB.buildOutputCol = RB.buildPanes.queue.body, RB.buildPanes.review.body

-- The options scroll: the sections (BuildOptions.lua and the files after it) are taller than a short window leaves, so
-- they sit in RB.buildOptionsCol, its scroll child, as wide as the view; RB.FitBuildOptions sizes it to the last one.
local optionsScroll = CreateFrame("ScrollFrame", "RetailBrowserBuildOptionsScroll", RB.buildPanes.options.body, "UIPanelScrollFrameTemplate")
optionsScroll:SetPoint("TOPLEFT", 0, 0)
optionsScroll:SetPoint("BOTTOMRIGHT", -OPTIONS_SCROLLBAR_SPACE, 4)
local optionsBar = RetailBrowserBuildOptionsScrollScrollBar
RB.buildOptionsCol = CreateFrame("Frame", nil, optionsScroll)
RB.buildOptionsCol:SetSize(OPTIONS_WIDTH - OPTIONS_SCROLLBAR_SPACE, 1)
optionsScroll:SetScrollChild(RB.buildOptionsCol)
optionsScroll:SetScript("OnSizeChanged", function(_, width)
    RB.buildOptionsCol:SetWidth(width)
end)
optionsScroll:HookScript("OnScrollRangeChanged", function(_, _, yRange)
    RB.Shown(optionsBar, (yRange or 0) > 0.5)
end)

-- last: the lowest section shown (nil: none, the scroll is empty).
function RB.FitBuildOptions(last)
    local top, bottom = RB.buildOptionsCol:GetTop(), last and last:GetBottom()
    if top and bottom then
        RB.buildOptionsCol:SetHeight(top - bottom + OPTIONS_BOTTOM_SPACE)
    end
    -- A new child height does not reach the scroll range by itself on this client.
    optionsScroll:UpdateScrollChildRect()
    RB.Shown(optionsBar, optionsScroll:GetVerticalScrollRange() > 0.5)
end

local function LayOutPanes()
    local inner = RB.CHROME.inner
    local top = HEADER_HEIGHT + (confirm:IsShown() and CONFIRM_HEIGHT + 4 or 0) + inner + 2
    local panes = RB.buildPanes
    -- Corner anchors only: a centre anchor beside a set width over-constrains the fixed-width panes.
    panes.queue:SetPoint("TOPLEFT", inner, -top)
    panes.queue:SetPoint("BOTTOMLEFT", inner, inner)
    panes.options:SetPoint("TOPLEFT", panes.queue, "TOPRIGHT", PANE_GAP, 0)
    panes.options:SetPoint("BOTTOMLEFT", panes.queue, "BOTTOMRIGHT", PANE_GAP, 0)
    panes.review:SetPoint("TOPLEFT", panes.options, "TOPRIGHT", PANE_GAP, 0)
    panes.review:SetPoint("BOTTOMRIGHT", -inner, inner)
end
LayOutPanes()

function RB.ShowApplyConfirm(text, rows)
    count:SetText(rows .. (rows == 1 and " row" or " rows"))
    question:SetText(text)
    go:SetLabel("Apply " .. rows .. (rows == 1 and " row" or " rows"))
    confirm:Show()
    LayOutPanes()
end

function RB.HideApplyConfirm()
    confirm:Hide()
    LayOutPanes()
end

-- Esc on the page: an open menu first, then the confirm bar, then back to the list.
function RB.BuildEscape()
    if RB.CloseOpenMenu() then
        return
    elseif confirm:IsShown() then
        RB.HideApplyConfirm()
        return
    end
    RB.LeaveBuildPage()
end

-- Back to the list: the grid takes the keys if the page had them, else they stay with the game.
function RB.LeaveBuildPage()
    local hadKeys = RB.keyOwner ~= "game"
    RB.ShowPage("browse")
    if hadKeys then
        RB.FocusGrid()
    else
        RB.ReleaseKeys()
    end
end

-- Keys: the page has them while it is open and no box has focus.
function RB.FocusPage()
    if RB.page ~= "build" then
        RB.FocusGrid()
        return
    end
    local focus = GetCurrentKeyBoardFocus()
    if focus then
        focus:ClearFocus()
    end
    page:EnableKeyboard(true)
    RB.SetKeyOwner("build")
end

page:SetScript("OnKeyDown", function(_, key)
    if key == "ESCAPE" then
        RB.BuildEscape()
    elseif IsControlKeyDown() and key == "ENTER" then
        RB.CopyBuildSql()
    elseif IsControlKeyDown() and key == "S" then
        RB.ExportBuildSql()
    elseif IsControlKeyDown() and key == "C" then
        RB.CopyHovered()
    end
end)
page:SetScript("OnMouseDown", function() RB.FocusPage() end)
page:SetScript("OnShow", function()
    RB.FocusPage()
    if RB.OnBuildPageShown then RB.OnBuildPageShown() end
end)
page:SetScript("OnHide", function(self)
    self:EnableKeyboard(false)
    RB.HideApplyConfirm()
end)
