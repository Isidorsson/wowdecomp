-- The Build SQL page's 2 Options pane: a scroll of sections stacked from the top that show only what the build uses
-- (RB.ShowBuildKinds): the item options (items and sets, BuildItemOptions.lua), a line when the build has none, and
-- the Advanced fold (BuildAdvanced.lua). This file lends the row helpers the sections are built with (RB.OptionField
-- and the rest) and stacks the sections. Every change rebuilds after a pause.

local RB = RetailBrowser

local PAD = 8
local SECTION_GAP = 8
local FIELD_HEIGHT = 20
local FIELD_SPACE = 24
local HINT_SPACE = 14
local LABEL_WIDTH = 104

local col = RB.buildOptionsCol
local boxes = {}

local function Section()
    local section = CreateFrame("Frame", nil, col)
    section.y = 0
    return section
end

local function Label(parent, text)
    local label = RB.CreateText(parent, "RetailBrowserLabelFont")
    label:SetPoint("TOPLEFT", 10, -parent.y - 4)
    label:SetText(text)
    return label
end

local function Field(parent, name, label, width, tipKey)
    Label(parent, label)
    local box = RB.CreateCellBox(parent, "RetailBrowserBuild" .. name)
    box:SetPoint("TOPLEFT", 10 + LABEL_WIDTH, -parent.y)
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
    parent.y = parent.y + FIELD_SPACE
    return box
end

local function Check(parent, name, label, checked, tipKey)
    local check = CreateFrame("CheckButton", "RetailBrowserBuild" .. name, parent, "UICheckButtonTemplate")
    check:SetSize(18, 18)
    check:SetPoint("TOPLEFT", 6, -parent.y)
    local text = _G[check:GetName() .. "Text"]
    text:SetFontObject(RetailBrowserButtonFont)
    text:SetText(label)
    check:SetChecked(checked)
    check:SetScript("OnClick", function() RB.ScheduleBuild() end)
    RB.AttachTip(check, tipKey)
    parent.y = parent.y + FIELD_SPACE - 2
    return check
end

-- A labelled selector (an input-well button that opens a choice menu) as wide as its parent allows.
local function Choice(parent, label, tipKey, onClick)
    Label(parent, label)
    local button = RB.CreateChoiceButton(parent, 10, onClick)
    button:SetPoint("TOPLEFT", 10 + LABEL_WIDTH, -parent.y)
    button:SetPoint("TOPRIGHT", -10, -parent.y)
    button:SetHeight(FIELD_HEIGHT)
    RB.AttachTip(button, tipKey)
    parent.y = parent.y + FIELD_SPACE
    return button
end

-- Rows that only some builds use, as a frame of their own (its rows stack on its y) that its section places.
local function Rows(parent)
    local rows = CreateFrame("Frame", nil, parent)
    rows:SetPoint("TOPLEFT", 0, -parent.y)
    rows:SetPoint("TOPRIGHT", 0, -parent.y)
    rows.y = 0
    return rows
end

-- Places a block of rows at y when shown; returns the y under it.
local function Place(rows, shown, y)
    RB.Shown(rows, shown)
    rows:SetPoint("TOPLEFT", 0, -y)
    rows:SetPoint("TOPRIGHT", 0, -y)
    rows:SetHeight(math.max(1, rows.y))
    return y + (shown and rows.y or 0)
end

RB.OptionSection, RB.OptionField, RB.OptionCheck = Section, Field, Check
RB.OptionChoice, RB.OptionRows, RB.PlaceOptionRows = Choice, Rows, Place
RB.OPTION_LAYOUT = { pad = PAD, fieldHeight = FIELD_HEIGHT, fieldSpace = FIELD_SPACE, hintSpace = HINT_SPACE, labelWidth = LABEL_WIDTH }

-- The kinds the current build holds (RB.BuildKinds); the pane shows only what they use.
RB.buildKinds = {}

-- Without items or sets the pane says where the rest of the options are.
local none = Section()
local noneText = RB.CreateText(none, "RetailBrowserLabelFont")
noneText:SetPoint("TOPLEFT", 10, -4)
noneText:SetPoint("RIGHT", -10, 0)
noneText:SetText("Item options are for items and sets. The name, the entries and the creature options are under Advanced.")
none:SetHeight(HINT_SPACE * 3)

-- The sections in pane order, each with whether it shows: { frame, shown() }.
local sections = { { none, function() return not RB.buildKinds.items end } }

-- at: where in the order (nil: last).
function RB.AddOptionSection(frame, shown, at)
    table.insert(sections, at or #sections + 1, { frame, shown })
end

-- Stacks the shown sections from the top and fits the scroll to them.
function RB.LayOutOptionWells()
    local above
    for _, section in ipairs(sections) do
        local frame, shown = section[1], section[2]()
        RB.Shown(frame, shown)
        if shown then
            frame:ClearAllPoints()
            frame:SetPoint("LEFT", PAD, 0)
            frame:SetPoint("RIGHT", -PAD, 0)
            if above then
                frame:SetPoint("TOP", above, "BOTTOM", 0, -SECTION_GAP)
            else
                frame:SetPoint("TOP", 0, -PAD)
            end
            above = frame
        end
    end
    RB.FitBuildOptions(above)
end

-- The scroll child's height needs laid-out frames: fit it again each time the page shows.
col:SetScript("OnShow", function() RB.LayOutOptionWells() end)

-- The Advanced rows depend on the kinds too, so it restacks the pane (BuildAdvanced.lua).
function RB.ShowBuildKinds(kinds)
    RB.buildKinds = kinds
    RB.RefreshAdvanced()
end
