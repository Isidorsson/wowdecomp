-- The list's row buttons, drawn on the Mount Journal row art (Kit.lua): a checkbox at the left, a 32 px icon in a
-- frame tinted by quality (or rank), the name in that colour over one dim line of the type and key detail
-- (RowText.lua), the id at the right; the gold select frame on the focused row, the blue highlight under the mouse.
-- Clicks focus, check or check a range, and a right-click opens the row's menu (Check, Open and its ids to copy;
-- Layout.RowClickAction); a press on a box and a drag down the boxes checks every row it passes. Hovering a row shows
-- its preview (Preview.lua).

local RB = RetailBrowser
local L = RB.LAYOUT
local Layout = RB.Layout
local RowText = RB.RowText
local grid = RB.grid

local INSET = RB.EDGE_INSET
local BOX_X, BOX_SIZE = 4, 20
local ICON_X, ICON_SIZE = 28, 32
local TEXT_X = ICON_X + ICON_SIZE + 8
local ID_WIDTH, ID_RIGHT = 90, -10
local TEXT_RIGHT = ID_RIGHT - ID_WIDTH - 8
local NAME_Y, SECONDARY_Y = -6, 6
local BOX = "Interface\\Buttons\\UI-CheckBox-Up"
local TICK = "Interface\\Buttons\\UI-CheckBox-Check"

-- Icons the kind's rows borrow: a set's first piece, a mount's spell (when the client knows it).
RB.ICON_LOOKUP = {
    itemIcon = function(itemId)
        local d = RB.DetailsOf("item", itemId)
        return d and d.icon
    end,
    spellIcon = function(spellId)
        return (select(3, GetSpellInfo(spellId)))
    end,
}

local function OnBox(row)
    return Layout.OnRowCheck(GetCursorPosition() / row:GetEffectiveScale(), row:GetLeft())
end

-- The menu's Check and Open act on the row it was opened on, wherever that row is now (the list can refresh while the
-- menu is open); nothing when it has left the list.
local function OnEntry(entry, act)
    return function()
        for index, row in ipairs(RB.rows) do
            if row == entry then
                return act(index)
            end
        end
    end
end

local function ShowRowMenu(index)
    local entry = RB.rows[index]
    local checked = RB.checked[RB.EntryKey(entry.kind, entry.id)] ~= nil
    RB.ShowCopyMenu(RB.GridRowCopy(entry, entry.d or RB.DetailsOf(entry.kind, entry.id)), {
        { label = checked and "Uncheck" or "Check", hotkey = "Ctrl+click", func = OnEntry(entry, RB.ToggleCheck) },
        { label = "Open", func = OnEntry(entry, function(i) RB.FocusRow(i, true) end) },
    }, index == RB.focused and not next(RB.checked) and "Ctrl+C" or nil)
end

local function RowClicked(self, mouse)
    local index = self.index
    if not RB.rows[index] then
        return
    end
    -- A press on the box already checked this row (and maybe dragged over others): the click adds nothing.
    if self.dragStarted then
        self.dragStarted = nil
    else
        local action = Layout.RowClickAction(mouse, OnBox(self), IsShiftKeyDown(), IsControlKeyDown())
        if action == "menu" then
            ShowRowMenu(index)
        elseif action == "range" then
            RB.CheckRange(RB.anchor or index, index)
        elseif action == "toggle" then
            RB.ToggleCheck(index)
        else
            RB.FocusRow(index, true)
        end
    end
    RB.anchor = index
    RB.FocusGrid()
end

-- Drag over the boxes: a plain left press on a box sets that row and every row the cursor passes to the opposite of
-- the pressed row's state, until the button is let go. The cursor's row is worked out from its height, since the
-- pressed row keeps the mouse while the button is down.
local drag
local dragger = CreateFrame("Frame", nil, grid)
dragger:Hide()
dragger:SetScript("OnUpdate", function(self)
    if not drag or not IsMouseButtonDown("LeftButton") then
        drag = nil
        self:Hide()
        return
    end
    local y = select(2, GetCursorPosition()) / grid:GetEffectiveScale()
    local index = Layout.RowUnderCursor(grid:GetTop(), y, RB.GRID_ROWS_TOP, L.rowHeight,
        FauxScrollFrame_GetOffset(RetailBrowserGridScroll), RB.visibleRows)
    if index ~= drag.last then
        RB.SetChecks(drag.last, index, drag.on)
        drag.last = index
    end
end)

local function RowPressed(self, mouse)
    -- A drag let go over another row never clicks the pressed one: forget any flag it left.
    for _, row in ipairs(RB.gridRows) do
        row.dragStarted = nil
    end
    local entry = RB.rows[self.index]
    if mouse ~= "LeftButton" or not entry or not OnBox(self) or IsShiftKeyDown() or IsControlKeyDown() then
        return
    end
    drag = { on = not RB.checked[RB.EntryKey(entry.kind, entry.id)], last = self.index }
    self.dragStarted = true
    RB.SetChecks(self.index, self.index, drag.on)
    dragger:Show()
end

local function CreateTexts(row)
    row.id = RB.CreateText(row, "RetailBrowserValueFont", "RIGHT")
    row.id:SetPoint("RIGHT", ID_RIGHT, 0)
    row.id:SetWidth(ID_WIDTH)
    row.name = RB.CreateText(row, "GameFontHighlight")
    row.name:SetPoint("TOPLEFT", TEXT_X, NAME_Y)
    row.name:SetPoint("TOPRIGHT", TEXT_RIGHT, NAME_Y)
    row.name:SetHeight(14)
    row.secondary = RB.CreateText(row, "RetailBrowserLabelFont")
    row.secondary:SetPoint("BOTTOMLEFT", TEXT_X, SECONDARY_Y)
    row.secondary:SetPoint("BOTTOMRIGHT", TEXT_RIGHT, SECONDARY_Y)
    row.secondary:SetHeight(12)
end

local function CreateIcon(row)
    row.box = row:CreateTexture(nil, "ARTWORK")
    row.box:SetSize(BOX_SIZE, BOX_SIZE)
    row.box:SetPoint("LEFT", BOX_X, 0)
    row.box:SetTexture(BOX)
    row.tick = row:CreateTexture(nil, "OVERLAY")
    row.tick:SetAllPoints(row.box)
    row.tick:SetTexture(TICK)
    row.icon = row:CreateTexture(nil, "ARTWORK")
    row.icon:SetSize(ICON_SIZE, ICON_SIZE)
    row.icon:SetPoint("LEFT", ICON_X, 0)
    row.border = row:CreateTexture(nil, "OVERLAY")
    row.border:SetAllPoints(row.icon)
    row.border:SetTexture(RB.RetailFile(RB.ART_FILES.iconBorder))
end

local function CreateRow(i)
    local row = CreateFrame("Button", nil, grid)
    row:SetHeight(L.rowHeight)
    row:SetPoint("TOPLEFT", INSET, -RB.GRID_ROWS_TOP - (i - 1) * L.rowHeight)
    row:SetPoint("RIGHT", grid, "RIGHT", -RB.GRID_SCROLLBAR - INSET, 0)
    row:RegisterForClicks("LeftButtonUp", "RightButtonUp")
    row.select = RB.PaintListRow(row, L.rowHeight)
    CreateIcon(row)
    CreateTexts(row)
    row:SetScript("OnClick", RowClicked)
    row:SetScript("OnMouseDown", RowPressed)
    row:SetScript("OnEnter", function(self) RB.HoverRow(self) end)
    row:SetScript("OnLeave", function() RB.HoverEnd() end)
    return row
end

for i = 1, RB.GRID_MAX_ROWS do
    RB.gridRows[i] = CreateRow(i)
end

-- A row's details, texts and icon, worked out once per list entry. The saved lists fetch details only for the rows
-- they show, and their rows name their kind.
local function Prepare(entry)
    if entry.rowText then
        return
    end
    if not entry.d and RB.state.source ~= "search" then
        entry.d = RB.DetailsOf(entry.kind, entry.id)
    end
    local text = RB.state.source == "search" and RowText.Of or RowText.SavedOf
    entry.rowText = text(entry, entry.d)
    if entry.iconPath == nil then
        entry.iconPath, entry.iconFdid = RowText.Icon(entry, entry.d, RB.ICON_LOOKUP)
    end
end

-- An icon the prefetch (RetailIconPending, wd-casc-io) is still reading is left blank and set once it is read, so a
-- new page never reads its icons on the frame that shows it. Without the prefetch every icon is set at once.
local function SetIcon(row, entry)
    local fdid = entry.iconFdid
    local pending = fdid and type(RetailIconPending) == "function" and RetailIconPending(fdid)
    row.iconPending = pending
    row.icon:SetTexture(not pending and entry.iconPath or nil)
end

function RB.PaintRow(row, entry)
    Prepare(entry)
    local text = entry.rowText
    row.name:SetText(text.name)
    RB.SetColor(row.name, text.color)
    row.secondary:SetText(text.secondary)
    row.id:SetText(text.id)
    RB.SetVertex(row.border, text.color)
    RB.Shown(row.tick, RB.checked[RB.EntryKey(entry.kind, entry.id)] ~= nil)
    for _, slice in ipairs(row.select) do
        RB.Shown(slice, row.index == RB.focused)
    end
    SetIcon(row, entry)
end

local iconFiller = CreateFrame("Frame", nil, grid)
iconFiller:Hide()

local function PendingRows()
    local waiting = false
    for _, row in ipairs(RB.gridRows) do
        local entry = row.iconPending and row:IsShown() and RB.rows[row.index]
        if entry then
            SetIcon(row, entry)
            waiting = waiting or row.iconPending
        end
    end
    return waiting
end

iconFiller:SetScript("OnUpdate", function(self)
    if not PendingRows() then
        self:Hide()
    end
end)

-- Sets the icons the prefetch has read since, every frame until none is pending.
function RB.WatchPendingIcons()
    for _, row in ipairs(RB.gridRows) do
        if row.iconPending and row:IsShown() then
            iconFiller:Show()
            return
        end
    end
    iconFiller:Hide()
end
