-- The search box at the top of the browse column (/ focuses it; it is the name column's filter) and the Filters
-- panel's cells (FilterPanel.lua): a labelled cell per other filtered column. A range cell takes 200-, -300, 100-200,
-- >=5, >5, <=5, <5 or =5; an exact cell a number; a choice cell opens a menu. Every filter goes to RetailSearch, so the
-- index filters all its entries, not the page shown. Active filters show as chips.

local RB = RetailBrowser
local L = RB.LAYOUT
local T = RB.THEME
local FM = RB.FilterModel
local Trim = FM.Trim
local CELL = RB.FILTER_CELL

local MAX_CELLS = 12
local SEARCH_ICON = 14
local GAP = 4
local TEXT_WIDTH, CHOICE_WIDTH = 92, 132

local blocks, boxes, choiceButtons = {}, {}, {}
local columnsNow = {}
local suppressText = false

local function FiltersChanged()
    RB.state.page = 1
    RB.Search(false)
    RB.RefreshChips()
end

local function SetTextFilter(filter, text)
    local ok
    if filter.type == "exact" then
        local value
        value, ok = FM.ParseExact(text)
        RB.state.filters[filter.key] = value
    else
        local min, max
        min, max, ok = FM.ParseRange(text)
        RB.state.filters[filter.min], RB.state.filters[filter.max] = min, max
    end
    return ok
end

local function BoxChanged(self)
    local column = columnsNow[self.index]
    local filter = column and column.filter
    if suppressText or not filter then
        return
    end
    local text = self:GetText()
    RB.RefreshHint(self)
    local ok = SetTextFilter(filter, text)
    RB.SetWellEdge(self, not ok and T.bad or (Trim(text) ~= "" and T.inputActive or T.inputBorder))
    FiltersChanged()
end

-- A cell's tip: its filter type's, titled with the column, and what the column holds.
local function CellTip(self)
    local column = columnsNow[self.index]
    local tip = column and column.filter and RB.TIPS["filter_" .. column.filter.type]
    return tip and { (column.label or "") .. ": " .. tip[1], tip[2], RB.COLUMN_TIPS[column.key], key = tip.key }
end

-- The next (or previous) text cell after index that shows, for Tab (none while the panel is folded).
local function NextBox(index, step)
    for i = index + step, step > 0 and #columnsNow or 1, step do
        if boxes[i] and boxes[i]:IsVisible() then
            return boxes[i]
        end
    end
end

local function BackToGrid(self)
    self:ClearFocus()
    RB.FocusGrid()
end

local function CreateBox(block, i)
    local box = RB.CreateCellBox(block, "RetailBrowserFilterCell" .. i)
    box:SetHeight(CELL.inputHeight)
    box:SetPoint("BOTTOMLEFT", 0, 0)
    box:SetPoint("BOTTOMRIGHT", 0, 0)
    box.index = i
    box:SetScript("OnTextChanged", BoxChanged)
    box:SetScript("OnEnterPressed", BackToGrid)
    box:SetScript("OnEscapePressed", BackToGrid)
    box:SetScript("OnTabPressed", function(self)
        local nextBox = NextBox(self.index, IsShiftKeyDown() and -1 or 1)
        if nextBox then nextBox:SetFocus() end
    end)
    box:HookScript("OnEditFocusGained", function() RB.SetKeyOwner("filter") end)
    box:HookScript("OnEditFocusLost", function() RB.KeyOwnerLost() end)
    RB.AttachTip(box, CellTip)
    return box
end

-- The search box: a magnifier, the shown list's placeholder; its text is RB.state.text.
local searchBox = RB.CreateCellBox(RB.mainCol, "RetailBrowserSearchBox")
searchBox:SetPoint("TOPLEFT", 0, 0)
searchBox:SetPoint("RIGHT", RB.filterToggle, "LEFT", -GAP, 0)
searchBox:SetHeight(L.searchHeight)
searchBox:SetFontObject(RetailBrowserButtonFont)
searchBox:SetTextInsets(SEARCH_ICON + 12, 6, 0, 0)
searchBox.hint:ClearAllPoints()
searchBox.hint:SetPoint("LEFT", SEARCH_ICON + 13, 0)
searchBox.hint:SetFontObject(RetailBrowserButtonFont)
RB.SetColor(searchBox.hint, T.disabled)
local searchIcon = searchBox:CreateTexture(nil, "OVERLAY")
searchIcon:SetSize(SEARCH_ICON, SEARCH_ICON)
searchIcon:SetPoint("LEFT", 6, 0)
searchIcon:SetTexture("Interface\\Common\\UI-Searchbox-Icon")
RB.SetVertex(searchIcon, T.label)
searchBox:SetScript("OnTextChanged", function(self)
    if suppressText then
        return
    end
    RB.state.text = self:GetText()
    RB.RefreshHint(self)
    RB.SetWellEdge(self, RB.state.text ~= "" and T.inputActive or T.inputBorder)
    FiltersChanged()
end)
searchBox:SetScript("OnEnterPressed", BackToGrid)
searchBox:SetScript("OnEscapePressed", BackToGrid)
searchBox:SetScript("OnTabPressed", function()
    local nextBox = NextBox(0, 1)
    if nextBox then nextBox:SetFocus() end
end)
searchBox:HookScript("OnEditFocusGained", function() RB.SetKeyOwner("search") end)
searchBox:HookScript("OnEditFocusLost", function() RB.KeyOwnerLost() end)
RB.AttachTip(searchBox, "filter_search")

-- Empty, with the shown list's placeholder ("Search creatures by name or id").
local function ResetSearchBox()
    suppressText = true
    searchBox:SetText("")
    suppressText = false
    local list = RB.state.source == "search" and RB.KindLabel(RB.state.kind) or RB.state.source
    RB.SetHint(searchBox, "Search " .. (list or ""):lower() .. " by name or id")
    RB.SetWellEdge(searchBox, T.inputBorder)
end

local function ChoiceLabel(button)
    return (button.text and RB.Colored(button.text, T.value) or RB.Colored("Any", T.disabled))
end

local function SetChoice(button, value, key, text)
    button.value, button.valueKey, button.text = value, value ~= nil and key or nil, value ~= nil and text or nil
    button:SetLabel(ChoiceLabel(button))
    RB.SetWellEdge(button, button.text and T.inputActive or T.inputBorder)
end

local function ChoiceClicked(self)
    local column = columnsNow[self.index]
    local filter = column and column.filter
    if not filter then
        return
    end
    local choices = filter.choices
    if type(choices) == "function" then
        choices = choices(RB.info or {})
    end
    RB.ShowChoiceMenu(self, choices, self.value, self.valueKey, function(value, text, key)
        key = key or filter.key
        RB.state.filters[filter.key] = nil
        if self.valueKey then RB.state.filters[self.valueKey] = nil end
        if value ~= nil then
            RB.state.filters[key] = value
        end
        SetChoice(self, value, key, text)
        FiltersChanged()
        RB.FocusGrid()
    end)
end

local function CreateChoice(block, i)
    local button = RB.CreateChoiceButton(block, CHOICE_WIDTH, ChoiceClicked)
    button:SetHeight(CELL.inputHeight)
    button:SetPoint("BOTTOMLEFT", 0, 0)
    button:SetPoint("BOTTOMRIGHT", 0, 0)
    button.index = i
    RB.AttachTip(button, CellTip)
    return button
end

for i = 1, MAX_CELLS do
    local block = CreateFrame("Frame", nil, RB.filterPanel)
    block:SetHeight(CELL.height)
    block.label = RB.CreateText(block, "RetailBrowserLabelFont")
    block.label:SetPoint("TOPLEFT", 0, 0)
    block.label:SetPoint("TOPRIGHT", 0, 0)
    block.label:SetHeight(CELL.labelHeight)
    block:Hide()
    blocks[i], boxes[i], choiceButtons[i] = block, CreateBox(block, i), CreateChoice(block, i)
end

local HINTS = { range = "min-max", exact = "=" }

local function ResetBox(box, filterType)
    box:ClearFocus()
    suppressText = true
    box:SetText("")
    suppressText = false
    RB.SetHint(box, HINTS[filterType])
    RB.SetWellEdge(box, T.inputBorder)
end

-- One column's cell: a text box for a range or exact filter, a menu button for a choice, none for the search text.
local function LayOutCell(i, filter, label)
    local block, box, choice = blocks[i], boxes[i], choiceButtons[i]
    local text = filter ~= nil and (filter.type == "range" or filter.type == "exact")
    local isChoice = filter ~= nil and filter.type == "choice"
    RB.Shown(box, text)
    RB.Shown(choice, isChoice)
    RB.Shown(block, text or isChoice)
    if text then
        ResetBox(box, filter.type)
    elseif isChoice then
        SetChoice(choice, nil)
    end
    block.label:SetText(label or "")
    block:SetWidth(isChoice and CHOICE_WIDTH or TEXT_WIDTH)
end

-- Which cell each column shows, all cleared (a kind change starts without filters).
function RB.LayOutFilterCells(columns)
    columnsNow = columns
    for i = 1, MAX_CELLS do
        local column = columns[i]
        LayOutCell(i, column and column.filter, column and column.label)
    end
    ResetSearchBox()
    RB.RefreshSort()
    RB.ReflowFilters()
    RB.RefreshChips()
end

-- The shown cells in column order, for the panel's flow: { { frame, width } }.
function RB.FilterBlocks()
    local list = {}
    for _, block in ipairs(blocks) do
        if block:IsShown() then
            list[#list + 1] = { frame = block, width = block:GetWidth() }
        end
    end
    return list
end

function RB.SetSearchText(text)
    searchBox:SetText(text or "")
end

function RB.FocusSearch(insert)
    searchBox:SetFocus()
    if insert then
        searchBox:Insert(insert)
    end
end

-- The text a column's filter holds now, or nil.
local function ActiveText(i, filter)
    if filter.type == "search" then
        local text = Trim(searchBox:GetText())
        return text ~= "" and text or nil
    elseif filter.type == "choice" then
        return choiceButtons[i] and choiceButtons[i]:IsShown() and choiceButtons[i].text or nil
    end
    local text = boxes[i] and boxes[i]:IsShown() and Trim(boxes[i]:GetText()) or ""
    return text ~= "" and text or nil
end

-- Chips: one per active filter.
function RB.RefreshChips()
    local chips, cells = {}, 0
    for i, column in ipairs(columnsNow) do
        local filter = column.filter
        local text = filter and ActiveText(i, filter)
        if text then
            chips[#chips + 1] = { column = i, text = FM.ChipText(column.label, filter.type, text) }
            cells = cells + (filter.type == "search" and 0 or 1)
        end
    end
    RB.ShowChips(chips, cells)
end

function RB.ClearColumnFilter(index)
    local column = columnsNow[index]
    local filter = column and column.filter
    if not filter then
        return
    end
    if filter.type == "search" then
        searchBox:SetText("")
    elseif filter.type == "choice" then
        local choice = choiceButtons[index]
        RB.state.filters[filter.key] = nil
        if choice.valueKey then RB.state.filters[choice.valueKey] = nil end
        SetChoice(choice, nil)
        FiltersChanged()
    else
        local box = boxes[index]
        suppressText = true
        box:SetText("")
        suppressText = false
        SetTextFilter(filter, "")
        RB.RefreshHint(box)
        RB.SetWellEdge(box, T.inputBorder)
        FiltersChanged()
    end
end

function RB.ClearAllFilters()
    for i = 1, #columnsNow do
        RB.ClearColumnFilter(i)
    end
    RB.FocusGrid()
end
