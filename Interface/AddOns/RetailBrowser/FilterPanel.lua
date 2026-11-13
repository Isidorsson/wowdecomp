-- The top of the browse column: the Filters toggle beside the search box (Filters.lua), the fold-out Filters panel
-- under them (the sort menu, then a labelled cell per filter in wrapped rows; hidden at first), and the chips row (a
-- removable chip per active filter, Clear filters). The list (Grid.lua) starts under all of it and moves down while
-- the panel is open.

local RB = RetailBrowser
local L = RB.LAYOUT
local T = RB.THEME
local Layout = RB.Layout
local FM = RB.FilterModel

local GAP = 4
local TOGGLE_WIDTH = 92
local PAD = 8
local CELL_GAP = 10
local CELL_ROW_GAP = 6
local SORT_WIDTH = 170
local MAX_CHIPS = 8
local CHIP_GAP = 4
local CHIP_HEIGHT = 18

-- A cell: its label over its input (Filters.lua builds the cells to this size).
RB.FILTER_CELL = { labelHeight = 12, inputHeight = 18, height = 32 }

local open = false

local toggle = RB.CreateButton(RB.mainCol, "Filters", TOGGLE_WIDTH, L.searchHeight, function() RB.ToggleFilters() end)
toggle:SetPoint("TOPRIGHT", 0, 0)
RB.AttachTip(toggle, "filtersToggle")
RB.filterToggle = toggle

local panel = RB.CreatePanel(RB.mainCol, "band")
panel:SetPoint("TOPLEFT", 0, -(L.searchHeight + GAP))
panel:SetPoint("TOPRIGHT", 0, -(L.searchHeight + GAP))
panel:SetHeight(RB.FILTER_CELL.height + 2 * PAD)
panel:Hide()
RB.filterPanel = panel

-- The sort menu: each sortable column up or down, or the index's own order.
local sortBlock = CreateFrame("Frame", nil, panel)
sortBlock:SetSize(SORT_WIDTH, RB.FILTER_CELL.height)
local sortLabel = RB.CreateText(sortBlock, "RetailBrowserLabelFont")
sortLabel:SetPoint("TOPLEFT", 0, 0)
sortLabel:SetText("Sort")

function RB.RefreshSort()
    local sort = RB.state.sort
    local text = FM.SortText(RB.ColumnsNow(), sort)
    sortBlock.button:SetLabel(RB.Colored(text, sort and T.value or T.disabled))
    RB.SetWellEdge(sortBlock.button, sort and T.inputActive or T.inputBorder)
end

local function OpenSortMenu(button)
    local columns = RB.ColumnsNow()
    RB.ShowChoiceMenu(button, FM.SortChoices(columns), FM.SortValue(RB.state.sort), nil, function(value)
        RB.state.sort = FM.SortFor(columns, value)
        RB.state.page = 1
        RB.RefreshSort()
        RB.Search(true)
        RB.FocusGrid()
    end, FM.DEFAULT_ORDER)
end

sortBlock.button = RB.CreateChoiceButton(sortBlock, SORT_WIDTH, OpenSortMenu)
sortBlock.button:SetHeight(RB.FILTER_CELL.inputHeight)
sortBlock.button:SetPoint("BOTTOMLEFT", 0, 0)
RB.AttachTip(sortBlock.button, "sort")

-- The chips row, under the panel when it is open.
local queryRow = CreateFrame("Frame", nil, RB.mainCol)
queryRow:SetHeight(L.queryHeight)

local function PanelSpace()
    return open and panel:GetHeight() + GAP or 0
end

-- How far below the main column's top the list starts.
function RB.QuerySpace()
    return L.searchHeight + GAP + PanelSpace() + L.queryHeight + GAP
end

local function PlaceQueryRow()
    local top = L.searchHeight + GAP + PanelSpace()
    queryRow:ClearAllPoints()
    queryRow:SetPoint("TOPLEFT", 0, -top)
    queryRow:SetPoint("TOPRIGHT", 0, -top)
end

-- The sort menu and the shown kind's cells (RB.FilterBlocks) in rows across the panel; the panel takes their height.
function RB.ReflowFilters()
    local blocks = { { frame = sortBlock, width = SORT_WIDTH } }
    for _, block in ipairs(RB.FilterBlocks and RB.FilterBlocks() or {}) do
        blocks[#blocks + 1] = block
    end
    local widths = {}
    for i, block in ipairs(blocks) do
        widths[i] = block.width
    end
    local cell = RB.FILTER_CELL.height
    local flow = Layout.FlowCells(widths, RB.MainWidth() - 2 * PAD, CELL_GAP)
    for i, block in ipairs(blocks) do
        local place = flow.places[i]
        block.frame:ClearAllPoints()
        block.frame:SetPoint("TOPLEFT", panel, "TOPLEFT", PAD + place.x, -(PAD + (place.row - 1) * (cell + CELL_ROW_GAP)))
    end
    panel:SetHeight(2 * PAD + flow.rows * cell + math.max(0, flow.rows - 1) * CELL_ROW_GAP)
    PlaceQueryRow()
end

-- Opens or folds the panel; the list moves with it, and the keys go back to the list.
function RB.ToggleFilters()
    open = not open
    RB.Shown(panel, open)
    toggle:SetOn(open)
    RB.ReflowFilters()
    RB.PlaceGrid()
    RB.FocusGrid()
end

local chips = {}
for i = 1, MAX_CHIPS do
    local chip = RB.CreateButton(queryRow, "", 60, CHIP_HEIGHT, function(self) RB.ClearColumnFilter(self.column) end)
    chip:SetPoint("LEFT", i == 1 and queryRow or chips[i - 1], i == 1 and "LEFT" or "RIGHT", i == 1 and 0 or CHIP_GAP, 0)
    chip:Hide()
    RB.AttachTip(chip, "chip")
    chips[i] = chip
end
local clearFilters = RB.CreateButton(queryRow, "Clear filters", 84, CHIP_HEIGHT, function() RB.ClearAllFilters() end)
RB.AttachTip(clearFilters, "clearFilters")
local noFilters = RB.CreateText(queryRow, "RetailBrowserLabelFont")
noFilters:SetPoint("LEFT", 2, 0)
noFilters:SetPoint("RIGHT", -2, 0)
noFilters:SetText("No filters. Filters opens them; they search the whole index.")

local function FitChips(chipList)
    local widths = {}
    for i, chip in ipairs(chips) do
        local entry = chipList[i]
        if entry then
            chip.column = entry.column
            chip:SetLabel(entry.text .. "  " .. RB.Colored("x", T.label))
            chip:SetWidth(chip.label:GetStringWidth() + 20)
            chip:SetOn(true)
            widths[i] = chip:GetWidth()
        end
    end
    local room = RB.MainWidth() - GAP
    local shown = Layout.FitChips(widths, room, CHIP_GAP)
    local clear = #chipList > 1 or shown < #chipList
    if clear then
        shown = Layout.FitChips(widths, room - clearFilters:GetWidth() - 8, CHIP_GAP)
    end
    return shown, clear
end

-- chipList: { { column = column, text = "Slot = Chest" }, ... }; cellCount: how many of them are panel cells (the
-- toggle counts those). Each chip clears its filter; Clear filters shows when there are several, and counts them all
-- when some chips do not fit (their filters stay).
local chipsNow, cellsNow = {}, 0
function RB.ShowChips(chipList, cellCount)
    chipsNow, cellsNow = chipList, cellCount or 0
    local shown, clear = FitChips(chipList)
    for i, chip in ipairs(chips) do
        RB.Shown(chip, i <= shown)
    end
    clearFilters:SetLabel(Layout.ClearFiltersLabel(#chipList, shown))
    RB.Shown(noFilters, #chipList == 0)
    clearFilters:ClearAllPoints()
    local last = chips[shown]
    clearFilters:SetPoint("LEFT", last or queryRow, last and "RIGHT" or "LEFT", last and 8 or 0, 0)
    RB.Shown(clearFilters, clear)
    toggle:SetLabel(cellsNow > 0 and ("Filters (" .. cellsNow .. ")") or "Filters")
end

RB.OnColumnsResized(function()
    RB.ReflowFilters()
    RB.ShowChips(chipsNow, cellsNow)
end)
