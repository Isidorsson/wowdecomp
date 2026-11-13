-- The browse list: pooled two-line rows (GridRows.lua; as many as the main column's height leaves) over a
-- FauxScrollFrame of the page's 50 rows, between the chips row (FilterPanel.lua) and the footer (Bulk.lua). It holds
-- the checked rows (bulk actions act on them, across pages), the focused row (the inspector shows it) and the keys
-- (Keys.lua).

local RB = RetailBrowser
local L = RB.LAYOUT

local INSET = RB.EDGE_INSET
local GAP = 4
RB.GRID_MAX_ROWS = 28
RB.GRID_SCROLLBAR = 20
RB.GRID_ROWS_TOP = INSET
local GRID_CHROME = 2 * INSET
-- Below the list: the footer.
local BELOW_SPACE = L.bulkHeight + GAP

local grid = RB.CreatePanel(RB.mainCol, "well")
RB.grid = grid
RB.rows, RB.checked = {}, {}
RB.visibleRows = 10
-- The row buttons, filled by GridRows.lua.
RB.gridRows = {}

local scroll = CreateFrame("ScrollFrame", "RetailBrowserGridScroll", grid, "FauxScrollFrameTemplate")
scroll:SetPoint("TOPLEFT", INSET, -INSET)
scroll:SetPoint("BOTTOMRIGHT", -RB.GRID_SCROLLBAR - INSET, INSET)

function RB.RefreshGrid()
    local offset = FauxScrollFrame_GetOffset(scroll)
    for i, row in ipairs(RB.gridRows) do
        local index = offset + i
        local entry = i <= RB.visibleRows and RB.rows[index]
        row.index = index
        if entry then
            RB.PaintRow(row, entry)
            row:Show()
        else
            row:Hide()
        end
    end
    FauxScrollFrame_Update(scroll, #RB.rows, RB.visibleRows, L.rowHeight)
    RB.WatchPendingIcons()
end

scroll:SetScript("OnVerticalScroll", function(self, offset)
    RB.scrolledAt = GetTime()
    RB.HoverEnd()
    FauxScrollFrame_OnVerticalScroll(self, offset, L.rowHeight, RB.RefreshGrid)
end)

function RB.SetRows(rows)
    RB.rows, RB.focused = rows, nil
    FauxScrollFrame_SetOffset(scroll, 0)
    RetailBrowserGridScrollScrollBar:SetValue(0)
    RB.RefreshGrid()
    RB.RefreshBulk()
end

-- Whole rows of the list's height (from the window's: anchored sizes can lag a frame behind a resize).
function RB.FitGridRows()
    local height = RB.ColumnHeight() - RB.QuerySpace() - BELOW_SPACE
    RB.visibleRows = RB.Layout.GridRows(height, GRID_CHROME, L.rowHeight, RB.GRID_MAX_ROWS)
    RB.RefreshGrid()
end

-- Under the chips row (lower while the Filters panel is open), down to the footer.
function RB.PlaceGrid()
    grid:ClearAllPoints()
    grid:SetPoint("TOPLEFT", 0, -RB.QuerySpace())
    grid:SetPoint("BOTTOMRIGHT", 0, BELOW_SPACE)
    RB.FitGridRows()
end

-- A new kind or saved list: its filter cells, no checked rows.
function RB.OnColumnsChanged()
    RB.LayOutFilterCells(RB.ColumnsNow())
    RB.checked = {}
    RB.PlaceGrid()
    RB.RefreshBulk()
end

RB.OnColumnsResized(function() RB.PlaceGrid() end)

-- Keeps a row in view, scrolling by whole rows.
local function ScrollTo(index)
    local offset = FauxScrollFrame_GetOffset(scroll)
    if index <= offset then
        offset = index - 1
    elseif index > offset + RB.visibleRows then
        offset = index - RB.visibleRows
    end
    RetailBrowserGridScrollScrollBar:SetValue(offset * L.rowHeight)
end

-- Focuses a row: the inspector shows it (its preview after a pause, at once when now is set).
function RB.FocusRow(index, now)
    local entry = RB.rows[index]
    if not entry then
        return
    end
    RB.focused = index
    ScrollTo(index)
    RB.RefreshGrid()
    RB.ShowDetails(entry.kind, entry.id, now)
end

function RB.MoveFocus(step)
    if #RB.rows == 0 then
        return
    end
    local index = math.max(1, math.min(#RB.rows, (RB.focused or 0) + step))
    RB.FocusRow(index, false)
    return index
end

-- Checked rows, by "kind:id", across pages.
function RB.ToggleCheck(index)
    local entry = RB.rows[index]
    if not entry then
        return
    end
    local key = RB.EntryKey(entry.kind, entry.id)
    RB.checked[key] = not RB.checked[key] and entry or nil
    RB.RefreshGrid()
    RB.RefreshBulk()
end

-- Checks (on) or unchecks the rows from..to.
function RB.SetChecks(from, to, on)
    for index = math.min(from, to), math.max(from, to) do
        local entry = RB.rows[index]
        if entry then
            RB.checked[RB.EntryKey(entry.kind, entry.id)] = on and entry or nil
        end
    end
    RB.RefreshGrid()
    RB.RefreshBulk()
end

function RB.CheckRange(from, to)
    RB.SetChecks(from, to, true)
end

function RB.CheckPage()
    RB.CheckRange(1, #RB.rows)
end

function RB.ClearChecks()
    RB.checked = {}
    RB.RefreshGrid()
    RB.RefreshBulk()
end

-- The checked rows in page order first, then those of other pages.
function RB.CheckedRows()
    local list, seen = {}, {}
    for _, entry in ipairs(RB.rows) do
        local key = RB.EntryKey(entry.kind, entry.id)
        if RB.checked[key] then
            list[#list + 1], seen[key] = entry, true
        end
    end
    for key, entry in pairs(RB.checked) do
        if not seen[key] then
            list[#list + 1] = entry
        end
    end
    return list
end
