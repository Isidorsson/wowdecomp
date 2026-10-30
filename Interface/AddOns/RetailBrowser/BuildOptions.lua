-- The Build SQL page's settings, in wells that show only what the build uses (RB.ShowBuildKinds): Entries (one line,
-- start and base behind Edit), Identity (name; subname and scale for creatures), Displays (creatures: one creature
-- each, picked only or modelid1-4 variants) and Item options (items and sets, BuildItemOptions.lua, built with the
-- well helpers this file lends as RB.OptionWell and the rest). Every change rebuilds after a pause.
-- RB.BuildOptionsFor(d, start) turns them into RetailBuildSql's options.

local RB = RetailBrowser
local T = RB.THEME

local PAD = 12
local WELL_GAP = 10
local TITLE_SPACE = 22
local FIELD_HEIGHT = 20
local FIELD_SPACE = 24
local HINT_SPACE = 14
local LABEL_WIDTH = 104

local col = RB.buildOptionsCol
local boxes = {}

local function Well(title)
    local well = RB.CreatePanel(col, "well")
    well:SetPoint("LEFT", PAD, 0)
    well:SetPoint("RIGHT", -PAD, 0)
    well.title = RB.CreateText(well, "RetailBrowserHeadFont")
    well.title:SetPoint("TOPLEFT", 10, -8)
    well.title:SetText(title)
    RB.SetColor(well.title, T.section)
    well.y = TITLE_SPACE + 6
    return well
end

local function Label(well, text)
    local label = RB.CreateText(well, "RetailBrowserLabelFont")
    label:SetPoint("TOPLEFT", 10, -well.y - 4)
    label:SetText(text)
    return label
end

local function Field(well, name, label, width, tipKey)
    Label(well, label)
    local box = RB.CreateCellBox(well, "RetailBrowserBuild" .. name)
    box:SetPoint("TOPLEFT", 10 + LABEL_WIDTH, -well.y)
    box:SetSize(width, FIELD_HEIGHT)
    RB.AttachTip(box, tipKey)
    box:SetScript("OnTextChanged", function(self)
        RB.RefreshHint(self)
        RB.ScheduleBuild()
    end)
    box:SetScript("OnEnterPressed", function() RB.FocusPage() end)
    box:SetScript("OnEscapePressed", function() RB.FocusPage() end)
    box:HookScript("OnEditFocusGained", function() RB.SetKeyOwner("build") end)
    box:HookScript("OnEditFocusLost", function() RB.KeyOwnerLost() end)
    boxes[#boxes + 1] = box
    local index = #boxes
    -- Tab goes to the next field shown (folded and other kinds' rows are hidden).
    box:SetScript("OnTabPressed", function()
        for step = 1, #boxes do
            local next = boxes[(index + step - 1) % #boxes + 1]
            if next:IsVisible() then
                return next:SetFocus()
            end
        end
    end)
    well.y = well.y + FIELD_SPACE
    return box
end

local function Check(well, name, label, checked, tipKey)
    local check = CreateFrame("CheckButton", "RetailBrowserBuild" .. name, well, "UICheckButtonTemplate")
    check:SetSize(18, 18)
    check:SetPoint("TOPLEFT", 6, -well.y)
    local text = _G[check:GetName() .. "Text"]
    text:SetFontObject(RetailBrowserButtonFont)
    text:SetText(label)
    check:SetChecked(checked)
    check:SetScript("OnClick", function() RB.ScheduleBuild() end)
    RB.AttachTip(check, tipKey)
    well.y = well.y + FIELD_SPACE - 2
    return check
end

local function Finish(well)
    well:SetHeight(well.y + 6)
end

-- Rows that only some builds use, as a frame of their own (its fields stack on its y) that a well shows or hides.
local function Rows(well)
    local rows = CreateFrame("Frame", nil, well)
    rows:SetPoint("TOPLEFT", 0, -well.y)
    rows:SetPoint("TOPRIGHT", 0, -well.y)
    rows.y = 0
    return rows
end

-- Entries: one line ("100200 free · base 20591 suggested") until Edit opens the start and base fields.
local entries = Well("Entries")
local editing = false
local entryRows = Rows(entries)
local startEntry = Field(entryRows, "StartEntry", "Start entry", 120, "opt_startEntry")
local baseEntry = Field(entryRows, "BaseEntry", "Base entry", 120, "opt_baseEntry")
entryRows:SetHeight(entryRows.y)
RB.SetHint(startEntry, "free from server")
local entriesSummary = RB.CreateText(entries, "RetailBrowserLabelFont")
entriesSummary:SetPoint("LEFT", entries.title, "RIGHT", 10, 0)
local editEntries = RB.CreateButton(entries, "Edit", 50, FIELD_HEIGHT, function(self)
    editing = not editing
    self:SetLabel(editing and "Done" or "Edit")
    RB.LayOutOptionWells()
end)
editEntries:SetPoint("TOPRIGHT", -8, -5)
entriesSummary:SetPoint("RIGHT", editEntries, "LEFT", -8, 0)
RB.AttachTip(editEntries, "opt_editEntries")

local function RefreshEntries()
    entriesSummary:SetText(RB.EntriesSummary(startEntry:GetText(), startEntry.hint:GetText() or "", baseEntry:GetText(),
        baseEntry.hint:GetText() or ""))
end
startEntry:HookScript("OnTextChanged", RefreshEntries)
baseEntry:HookScript("OnTextChanged", RefreshEntries)

-- Identity: the name; creatures also take a subname and a scale.
local identity = Well("Identity")
local nameBox = Field(identity, "Name", "Name", 220, "opt_name")
local creatureRows = Rows(identity)
local subnameBox = Field(creatureRows, "Subname", "Subname", 180, "opt_subname")
local scale = Field(creatureRows, "Scale", "Scale", 70, "opt_scale")
creatureRows:SetHeight(creatureRows.y)
RB.SetHint(scale, "base's")

-- Displays (creatures only): a three-way switch with a line on what the chosen way builds.
local displays = Well("Displays")
local modeButtons = {}
local modeHint
local displayMode = RB.DISPLAY_MODES[1][1]

local function PaintModes()
    for _, button in ipairs(modeButtons) do
        button:SetOn(button.mode == displayMode)
    end
    modeHint:SetText(RB.DisplayModeHint(displayMode))
end

local function SetDisplayMode(mode)
    displayMode = mode
    PaintModes()
    RB.ScheduleBuild()
end

for i, mode in ipairs(RB.DISPLAY_MODES) do
    local button = RB.CreateButton(displays, mode[2], 112, FIELD_HEIGHT + 2, function() SetDisplayMode(mode[1]) end)
    button:SetPoint("TOPLEFT", 10 + (i - 1) * 114, -displays.y)
    button.mode = mode[1]
    RB.AttachTip(button, "opt_displays")
    modeButtons[i] = button
end
displays.y = displays.y + FIELD_SPACE + 2
modeHint = RB.CreateText(displays, "RetailBrowserLabelFont")
modeHint:SetPoint("TOPLEFT", 10, -displays.y)
modeHint:SetPoint("RIGHT", -10, 0)
displays.y = displays.y + HINT_SPACE * 2
Finish(displays)

PaintModes()

RB.OptionWell, RB.OptionLabel, RB.OptionField, RB.OptionCheck, RB.OptionRows = Well, Label, Field, Check, Rows
RB.OPTION_LAYOUT = { pad = PAD, gap = WELL_GAP, titleSpace = TITLE_SPACE, fieldHeight = FIELD_HEIGHT, fieldSpace = FIELD_SPACE,
    hintSpace = HINT_SPACE, labelWidth = LABEL_WIDTH }

-- The kinds the current build holds (RB.BuildKinds); the page shows only what they use.
RB.buildKinds = {}

-- Stacks the shown wells from the top (Item options, BuildItemOptions.lua, last) and fits the scroll to them.
function RB.LayOutOptionWells()
    local kinds = RB.buildKinds
    RB.Shown(entryRows, editing)
    entries:SetHeight(TITLE_SPACE + 6 + (editing and entryRows.y or 0))
    RB.Shown(creatureRows, kinds.creatures)
    identity:SetHeight(identity.y + (kinds.creatures and creatureRows.y or 0) + 6)
    RB.Shown(displays, kinds.creatures)
    RB.Shown(RB.buildItemsWell, kinds.items)
    local above
    for _, well in ipairs({ entries, identity, displays, RB.buildItemsWell }) do
        if well:IsShown() then
            well:ClearAllPoints()
            well:SetPoint("LEFT", PAD, 0)
            well:SetPoint("RIGHT", -PAD, 0)
            if above then
                well:SetPoint("TOP", above, "BOTTOM", 0, -WELL_GAP)
            else
                well:SetPoint("TOP", 0, -PAD)
            end
            above = well
        end
    end
    RB.FitBuildOptions(above)
end

function RB.ShowBuildKinds(kinds)
    RB.buildKinds = kinds
    RB.ShowItemKinds(kinds)
    RB.LayOutOptionWells()
end

function RB.BuildTypedStart()
    return tonumber(startEntry:GetText())
end

function RB.BuildBaseTyped()
    return baseEntry:GetText() ~= ""
end

function RB.SetStartEntryHint(hint)
    RB.SetHint(startEntry, hint)
    RefreshEntries()
end

-- Empty override fields show the retail value they stand for (the SQL uses it); typed text replaces it.
function RB.BuildRetailHints(list, result)
    local d = list[1]
    local many = #list > 1
    RB.SetHint(nameBox, many and ("retail names (" .. #list .. " rows)") or (d and d.name or "retail name"))
    RB.SetHint(subnameBox, d and RB.BUILD_TABLES[d.kind] == "creature" and (many and "retail titles" or (d.title ~= "" and d.title or "none")) or "creatures only")
    RB.SetHint(baseEntry, result and result.base and ("suggested " .. result.base) or "suggested")
    RefreshEntries()
end

-- The RetailBuildSql options for one entry, its rows starting at start.
function RB.BuildOptionsFor(d, start)
    local options = {
        startEntry = start,
        baseEntry = tonumber(baseEntry:GetText()),
        scale = tonumber(scale:GetText()),
        displays = displayMode,
        display = RB.ActionDisplay(d),
    }
    RB.ItemBuildOptions(d, options)
    if d.kind == "item" then
        local _, index = RB.Picked(d)
        options.appearance = index
    end
    if nameBox:GetText() ~= "" then options.name = nameBox:GetText() end
    if subnameBox:GetText() ~= "" then options.subname = subnameBox:GetText() end
    return options
end
