-- The 2 Options pane's Advanced fold, folded at first: the name, start entry and base entry; for sets every set
-- variant; for items and sets the shape (class, type and slot, a lone item only) and, while Stats is Retail, the hybrid
-- primary and retail stamina; for creatures the subname, scale and displays. RB.BuildOptionsFor(d, start) turns the
-- whole pane into RetailBuildSql's options.

local RB = RetailBrowser
local T = RB.THEME
local L = RB.OPTION_LAYOUT

local FOLD_HEIGHT = 22
local FOLD_ICON = 14
local COMBOS = { { 1, "Strength" }, { 2, "Agility" }, { 3, "Intellect" } }
local FOLD_ART = { open = "Interface\\Buttons\\UI-MinusButton-Up", closed = "Interface\\Buttons\\UI-PlusButton-Up" }

local choices = RB.itemChoices
local open = false

-- The fold's head: a plus or minus and "Advanced".
local fold = CreateFrame("Button", nil, RB.buildOptionsCol)
fold:SetHeight(FOLD_HEIGHT)
fold.icon = fold:CreateTexture(nil, "ARTWORK")
fold.icon:SetSize(FOLD_ICON, FOLD_ICON)
fold.icon:SetPoint("LEFT", 8, 0)
local foldGlow = fold:CreateTexture(nil, "HIGHLIGHT")
foldGlow:SetTexture("Interface\\Buttons\\UI-PlusButton-Hilight")
foldGlow:SetBlendMode("ADD")
foldGlow:SetAllPoints(fold.icon)
fold.text = RB.CreateText(fold, "GameFontNormal")
fold.text:SetPoint("LEFT", fold.icon, "RIGHT", 6, 0)
fold.text:SetText("Advanced")
RB.AttachTip(fold, "build_advanced")

local advanced = RB.OptionSection()
RB.AddOptionSection(fold, function() return true end)
RB.AddOptionSection(advanced, function() return open end)

-- Every build.
local common = RB.OptionRows(advanced)
local nameBox = RB.OptionField(common, "Name", "Name", 180, "opt_name")
local startEntry = RB.OptionField(common, "StartEntry", "Start entry", 100, "opt_startEntry")
local baseEntry = RB.OptionField(common, "BaseEntry", "Base entry", 100, "opt_baseEntry")
RB.SetHint(startEntry, "free from server")

-- Sets only.
local setRows = RB.OptionRows(advanced)
local allVariants = RB.OptionCheck(setRows, "AllVariants", "Every set variant", false, "opt_allVariants")

-- Items and sets: the shape, with a line when it cannot be sent.
local shapeRows = RB.OptionRows(advanced)
local classButton = RB.OptionChoice(shapeRows, "Class", "shape_class", function(self)
    RB.ShowChoiceMenu(self, RB.ITEM_CLASSES, choices.classId, nil, function(value)
        RB.PickItemClass(choices, value)
        RB.ItemChoicesChanged()
    end, "Retail's")
end)
local typeButton = RB.OptionChoice(shapeRows, "Type", "shape_type", function(self)
    RB.ShowChoiceMenu(self, RB.TypesOf(choices.classId), choices.subclass, nil, function(value)
        RB.PickItemType(choices, value)
        RB.ItemChoicesChanged()
    end, "Retail's")
end)
local slotButton = RB.OptionChoice(shapeRows, "Slot", "shape_slot", function(self)
    RB.ShowChoiceMenu(self, RB.SlotsOf(choices.classId, choices.subclass), choices.inventoryType, nil, function(value)
        choices.inventoryType = value
        RB.ItemChoicesChanged()
    end, "Retail's")
end)
local shapeHint = RB.CreateText(shapeRows, "RetailBrowserLabelFont")
shapeHint:SetPoint("TOPLEFT", 10, -shapeRows.y)
shapeHint:SetPoint("RIGHT", -10, 0)
shapeRows.base = shapeRows.y

-- What only retail stats use: shown while Stats is Retail.
local retailRows = RB.OptionRows(advanced)
local combo = RB.OptionChoice(retailRows, "Hybrid primary", "opt_combo", function(self)
    RB.ShowChoiceMenu(self, COMBOS, self.value, nil, function(value, text)
        self.value = value
        self:SetLabel(value and text or "Any: first named")
        RB.ScheduleBuild()
    end)
end)
combo:SetLabel("Any: first named")
local retailStamina = RB.OptionCheck(retailRows, "RetailStamina", "Retail stamina multiplier", false, "opt_retailStamina")

-- Creatures: subname, scale and how their displays are built, with a line on what the chosen way builds.
local creatureRows = RB.OptionRows(advanced)
local subnameBox = RB.OptionField(creatureRows, "Subname", "Subname", 160, "opt_subname")
local scale = RB.OptionField(creatureRows, "Scale", "Scale", 70, "opt_scale")
RB.SetHint(scale, "base's")
local displayMode = RB.DISPLAY_MODES[1][1]
local displaysButton = RB.OptionChoice(creatureRows, "Displays", "opt_displays", function(self)
    RB.ShowChoiceMenu(self, RB.DISPLAY_MODES, displayMode, nil, function(value)
        displayMode = value
        RB.RefreshAdvanced()
        RB.ScheduleBuild()
    end, false)
end)
local modeHint = RB.CreateText(creatureRows, "RetailBrowserLabelFont")
modeHint:SetPoint("TOPLEFT", 10, -creatureRows.y)
modeHint:SetPoint("RIGHT", -10, 0)
creatureRows.y = creatureRows.y + L.hintSpace * 2

local function ShapeHint()
    if not RB.buildLone then
        return "More than one item: class, type and slot stay each item's own."
    end
    if RB.ItemShapePartial(choices) then
        return RB.Colored("Pick class, type and slot: a part of a shape is not sent.", T.pending)
    end
    return ""
end

local function PaintShape()
    classButton:SetLabel(RB.ChoiceText(RB.ITEM_CLASSES, choices.classId) or "Retail's")
    typeButton:SetLabel(RB.ChoiceText(RB.TypesOf(choices.classId), choices.subclass) or "Retail's")
    slotButton:SetLabel(RB.ITEM_SLOTS[choices.inventoryType or -1] or "Retail's")
    for _, button in ipairs({ classButton, typeButton, slotButton }) do
        button:SetEnabled(RB.buildLone)
    end
    shapeHint:SetText(ShapeHint())
    shapeRows.y = shapeRows.base + (shapeHint:GetText() ~= "" and L.hintSpace + 4 or 0)
end

-- Repaints the fold and its rows for the build's kinds and the item choices, then restacks the pane.
function RB.RefreshAdvanced()
    local kinds = RB.buildKinds
    fold.icon:SetTexture(open and FOLD_ART.open or FOLD_ART.closed)
    PaintShape()
    displaysButton:SetLabel(RB.ChoiceText(RB.DISPLAY_MODES, displayMode))
    modeHint:SetText(RB.DisplayModeHint(displayMode))
    local y = RB.PlaceOptionRows(common, true, 0)
    y = RB.PlaceOptionRows(setRows, kinds.sets, y)
    y = RB.PlaceOptionRows(shapeRows, kinds.items, y)
    y = RB.PlaceOptionRows(retailRows, kinds.items and choices.stats ~= "none", y)
    y = RB.PlaceOptionRows(creatureRows, kinds.creatures, y)
    advanced:SetHeight(y + 4)
    RB.LayOutOptionWells()
end

fold:SetScript("OnClick", function()
    open = not open
    RB.RefreshAdvanced()
end)

function RB.BuildTypedStart()
    return tonumber(startEntry:GetText())
end

function RB.BuildBaseTyped()
    return baseEntry:GetText() ~= ""
end

function RB.SetStartEntryHint(hint)
    RB.SetHint(startEntry, hint)
end

-- Empty override fields show the retail value they stand for (the SQL uses it); typed text replaces it.
function RB.BuildRetailHints(list, result)
    local d = list[1]
    local many = #list > 1
    RB.SetHint(nameBox, many and ("retail names (" .. #list .. " rows)") or (d and d.name or "retail name"))
    RB.SetHint(subnameBox, d and RB.BUILD_TABLES[d.kind] == "creature" and (many and "retail titles" or (d.title ~= "" and d.title or "none")) or "creatures only")
    RB.SetHint(baseEntry, result and result.base and ("suggested " .. result.base) or "suggested")
end

-- The RetailBuildSql options for one entry, its rows starting at start.
function RB.BuildOptionsFor(d, start)
    local options = {
        startEntry = start,
        baseEntry = tonumber(baseEntry:GetText()),
        scale = tonumber(scale:GetText()),
        displays = displayMode,
        display = RB.ActionDisplay(d),
        combo = combo.value,
        retailStamina = retailStamina:GetChecked() and 1 or 0,
        allVariants = allVariants:GetChecked() and 1 or 0,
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

RB.RefreshItemShape()
