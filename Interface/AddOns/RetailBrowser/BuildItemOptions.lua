-- The Build SQL page's Item options well, the last of the page's wells and shown only for a build with an item or a
-- set (RB.LayOutOptionWells): presets (Retail copy, Blank white, Transmog only, Starter gear), the shape (class, type,
-- slot), classes, quality, binding, item and required level, stats and armour/damage; then every set variant for
-- sets, and the hybrid primary and retail stamina while stats are retail. The data and the option mapping are
-- ItemShapes.lua; RB.itemChoices holds the picks. Every change rebuilds after a pause.

local RB = RetailBrowser
local T = RB.THEME
local L = RB.OPTION_LAYOUT

local PRESET_HEIGHT = 22
local PRESET_SPACE = PRESET_HEIGHT + 4
local RETAIL_SPACE = L.fieldSpace * 2 - 2
local COMBOS = { { 1, "Strength" }, { 2, "Agility" }, { 3, "Intellect" } }

RB.itemChoices = { classes = {} }
RB.ApplyItemPreset(RB.itemChoices, RB.DEFAULT_ITEM_PRESET)
local choices = RB.itemChoices

local items = RB.OptionWell("Item options")
RB.buildItemsWell = items
local body = CreateFrame("Frame", nil, items)
body:SetPoint("TOPLEFT")
body:SetPoint("BOTTOMRIGHT")
body.y = items.y

local function Changed()
    RB.RefreshItemShape()
    RB.ScheduleBuild()
end

-- Presets, two to a row, each half the well wide.
local presetButtons = {}
for i, preset in ipairs(RB.ITEM_PRESETS) do
    local button = RB.CreateButton(body, preset.name, 10, PRESET_HEIGHT, function()
        RB.ApplyItemPreset(choices, preset)
        RB.SetBuildLevels(preset.requiredLevel)
        Changed()
    end)
    local y = -(body.y + math.floor((i - 1) / 2) * PRESET_SPACE)
    local left = i % 2 == 1
    button:SetPoint("TOPLEFT", body, left and "TOPLEFT" or "TOP", left and 10 or 2, y)
    button:SetPoint("TOPRIGHT", body, left and "TOP" or "TOPRIGHT", left and -2 or -10, y)
    button.preset = preset
    RB.AttachTip(button, "shape_preset_" .. preset.key)
    presetButtons[i] = button
end
body.y = body.y + math.ceil(#RB.ITEM_PRESETS / 2) * PRESET_SPACE + 4

-- A labelled choice button as wide as the well allows.
local function Choice(parent, label, tipKey, onClick)
    RB.OptionLabel(parent, label)
    local button = RB.CreateChoiceButton(parent, 10, onClick)
    button:SetPoint("TOPLEFT", 10 + L.labelWidth, -parent.y)
    button:SetPoint("TOPRIGHT", -10, -parent.y)
    button:SetHeight(L.fieldHeight)
    RB.AttachTip(button, tipKey)
    parent.y = parent.y + L.fieldSpace
    return button
end

-- A single-pick menu over list (or what list() returns), writing field; anyText names the nil choice (false: none).
local function Pick(list, field, anyText)
    return function(self)
        RB.ShowChoiceMenu(self, type(list) == "function" and list() or list, choices[field], nil, function(value)
            choices[field] = value
            Changed()
        end, anyText)
    end
end

local classButton = Choice(body, "Class", "shape_class", function(self)
    RB.ShowChoiceMenu(self, RB.ITEM_CLASSES, choices.classId, nil, function(value)
        RB.PickItemClass(choices, value)
        Changed()
    end, "Retail's")
end)
local typeButton = Choice(body, "Type", "shape_type", function(self)
    RB.ShowChoiceMenu(self, RB.TypesOf(choices.classId), choices.subclass, nil, function(value)
        RB.PickItemType(choices, value)
        Changed()
    end, "Retail's")
end)
local slotButton = Choice(body, "Slot", "shape_slot",
    Pick(function() return RB.SlotsOf(choices.classId, choices.subclass) end, "inventoryType", "Retail's"))
local classesButton = Choice(body, "Classes", "shape_classes", function(self) RB.ShowClassMenu(self) end)
local qualityButton = Choice(body, "Quality", "shape_quality", Pick(RB.ITEM_QUALITIES, "quality", "Retail's"))
local bindingButton = Choice(body, "Binding", "shape_binding", Pick(RB.ITEM_BINDINGS, "bonding", false))
local itemLevel = RB.OptionField(body, "ItemLevel", "Item level", 70, "opt_itemLevel")
local requiredLevel = RB.OptionField(body, "RequiredLevel", "Required level", 70, "opt_requiredLevel")
RB.SetHint(requiredLevel, "0 (any level)")
local statsButton = Choice(body, "Stats", "shape_stats", Pick(RB.ITEM_STATS, "stats", false))
local combatButton = Choice(body, "Armour/damage", "shape_combat", Pick(RB.ITEM_COMBATS, "combat", false))
local fixedHeight = body.y

-- Sets only.
local setRows = CreateFrame("Frame", nil, body)
setRows.y = 0
local allVariants = RB.OptionCheck(setRows, "AllVariants", "Every set variant", false, "opt_allVariants")
setRows:SetHeight(setRows.y)

-- What only retail stats use: shown while Stats is Retail.
local retail = CreateFrame("Frame", nil, body)
retail:SetHeight(RETAIL_SPACE)
retail.y = 0
local combo = Choice(retail, "Hybrid primary", "opt_combo", function(self)
    RB.ShowChoiceMenu(self, COMBOS, self.value, nil, function(value, text)
        self.value = value
        self:SetLabel(value and text or "Any: first named")
        RB.ScheduleBuild()
    end)
end)
combo:SetLabel("Any: first named")
local retailStamina = RB.OptionCheck(retail, "RetailStamina", "Retail stamina multiplier", false, "opt_retailStamina")

local hint = RB.CreateText(body, "RetailBrowserLabelFont")
hint:SetJustifyH("LEFT")

-- Classes: a check per class that stays open while ticking; none checked is every class.
local classMenu = CreateFrame("Frame", "RetailBrowserClassMenu", UIParent, "UIDropDownMenuTemplate")
classMenu.displayMode = "MENU"
UIDropDownMenu_Initialize(classMenu, function()
    local clear = UIDropDownMenu_CreateInfo()
    clear.text = "Every class (clear)"
    clear.notCheckable = true
    clear.func = function()
        wipe(choices.classes)
        CloseDropDownMenus()
        Changed()
    end
    UIDropDownMenu_AddButton(clear)
    for _, class in ipairs(RB.PLAYER_CLASSES) do
        local info = UIDropDownMenu_CreateInfo()
        info.text = class[2]
        info.checked = choices.classes[class[1]] == true
        info.isNotRadio = true
        info.keepShownOnClick = true
        info.func = function()
            choices.classes[class[1]] = not choices.classes[class[1]] or nil
            Changed()
        end
        UIDropDownMenu_AddButton(info)
    end
end, "MENU")

function RB.ShowClassMenu(anchor)
    ToggleDropDownMenu(1, nil, classMenu, anchor, 0, 0)
end

local function ShapeHint()
    if not RB.buildLone then
        return "More than one item: class, type and slot stay each item's own."
    end
    if RB.ItemShapePartial(choices) then
        return RB.Colored("Pick class, type and slot: a part of a shape is not sent.", T.pending)
    end
    return ""
end

-- Places a block of rows at y when shown; returns the y under it.
local function Place(rows, shown, y, height)
    RB.Shown(rows, shown)
    rows:SetPoint("TOPLEFT", 0, -y)
    rows:SetPoint("TOPRIGHT", 0, -y)
    return y + (shown and height or 0)
end

-- The rows only some builds use follow the fixed ones: every set variant (sets), the retail stat tuning (Stats is
-- Retail), then the hint when it has something to say.
local function Relayout()
    local y = Place(setRows, RB.buildKinds.sets, fixedHeight, setRows.y)
    y = Place(retail, choices.stats ~= "none", y, RETAIL_SPACE)
    hint:SetText(ShapeHint())
    hint:SetPoint("TOPLEFT", 10, -y)
    hint:SetPoint("TOPRIGHT", -10, -y)
    y = y + (hint:GetText() ~= "" and L.hintSpace + 4 or 0)
    items:SetHeight(y + 6)
    if items:IsShown() then
        RB.FitBuildOptions(items)
    end
end

-- The scroll child's height needs laid-out frames: fit it again each time the page shows.
items:SetScript("OnShow", function() RB.FitBuildOptions(items) end)

function RB.ShowItemKinds()
    Relayout()
end

-- Repaints the labels, the preset highlight, the retail-only rows and the hint from RB.itemChoices and the scope.
function RB.RefreshItemShape()
    classButton:SetLabel(RB.ChoiceText(RB.ITEM_CLASSES, choices.classId) or "Retail's")
    typeButton:SetLabel(RB.ChoiceText(RB.TypesOf(choices.classId), choices.subclass) or "Retail's")
    slotButton:SetLabel(RB.ITEM_SLOTS[choices.inventoryType or -1] or "Retail's")
    classesButton:SetLabel(RB.ClassesText(choices.classes))
    local quality = RB.ChoiceText(RB.ITEM_QUALITIES, choices.quality)
    qualityButton:SetLabel(quality and RB.Colored(quality, { RB.QualityColor(choices.quality) }) or "Retail's")
    bindingButton:SetLabel(RB.ChoiceText(RB.ITEM_BINDINGS, choices.bonding or 0))
    statsButton:SetLabel(RB.ChoiceText(RB.ITEM_STATS, choices.stats))
    combatButton:SetLabel(RB.ChoiceText(RB.ITEM_COMBATS, choices.combat))
    local current = RB.ItemPresetOf(choices)
    for _, button in ipairs(presetButtons) do
        button:SetOn(button.preset == current)
    end
    for _, button in ipairs({ classButton, typeButton, slotButton }) do
        button:SetAlpha(RB.buildLone and 1 or 0.4)
    end
    RB.SetHint(itemLevel, RB.ItemLevelHint(choices, RB.buildLoneItem))
    Relayout()
end

-- A preset clears a typed item level (its own shows in the box) and sets the required level it names.
function RB.SetBuildLevels(required)
    itemLevel:SetText("")
    if required then requiredLevel:SetText(required) end
end

-- Adds the item options to one entry's RetailBuildSql options.
function RB.ItemBuildOptions(d, options)
    options.itemLevel = RB.ItemLevelFor(choices, tonumber(itemLevel:GetText()), d)
    options.requiredLevel = tonumber(requiredLevel:GetText())
    options.combo = combo.value
    options.retailStamina = retailStamina:GetChecked() and 1 or 0
    options.allVariants = allVariants:GetChecked() and 1 or 0
    RB.ItemShapeOptions(choices, RB.buildLone, options)
end

RB.RefreshItemShape()
RB.LayOutOptionWells()
