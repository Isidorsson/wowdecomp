-- The 2 Options pane's item section, shown for a build with an item or a set: the four presets (Retail copy, Blank
-- white, Transmog only, Starter gear) with a line on what the picked one makes (RB.PresetHint), then the selectors
-- Classes, Quality, Binding, Item level, Required level, Stats and Armour/damage (the two levels are boxes in the same
-- well look). The shape, the hybrid primary and retail stamina are under Advanced (BuildAdvanced.lua). The data and
-- the option mapping are ItemShapes.lua; RB.itemChoices holds the picks. Every change rebuilds after a pause.

local RB = RetailBrowser
local L = RB.OPTION_LAYOUT

local PRESET_HEIGHT = 22
local PRESET_SPACE = PRESET_HEIGHT + 4
local PRESET_HINT_LINES = 2

RB.itemChoices = { classes = {} }
RB.ApplyItemPreset(RB.itemChoices, RB.DEFAULT_ITEM_PRESET)
local choices = RB.itemChoices

local items = RB.OptionSection()
RB.AddOptionSection(items, function() return RB.buildKinds.items end, 1)

-- Every pick repaints the item and Advanced labels and rebuilds after a pause.
function RB.ItemChoicesChanged()
    RB.RefreshItemShape()
    RB.ScheduleBuild()
end
local Changed = RB.ItemChoicesChanged

-- Presets, two to a row, each half the section wide.
local presetButtons = {}
for i, preset in ipairs(RB.ITEM_PRESETS) do
    local button = RB.CreateButton(items, preset.name, 10, PRESET_HEIGHT, function()
        RB.ApplyItemPreset(choices, preset)
        RB.SetBuildLevels(preset.requiredLevel)
        Changed()
    end)
    local y = -(items.y + math.floor((i - 1) / 2) * PRESET_SPACE)
    local left = i % 2 == 1
    button:SetPoint("TOPLEFT", items, left and "TOPLEFT" or "TOP", left and 10 or 2, y)
    button:SetPoint("TOPRIGHT", items, left and "TOP" or "TOPRIGHT", left and -2 or -10, y)
    button.preset = preset
    RB.AttachTip(button, "shape_preset_" .. preset.key)
    presetButtons[i] = button
end
items.y = items.y + math.ceil(#RB.ITEM_PRESETS / 2) * PRESET_SPACE
local presetHint = RB.CreateText(items, "RetailBrowserLabelFont")
presetHint:SetPoint("TOPLEFT", 10, -items.y)
presetHint:SetPoint("RIGHT", -10, 0)
presetHint:SetHeight(L.hintSpace * PRESET_HINT_LINES)
presetHint:SetJustifyV("TOP")
items.y = items.y + L.hintSpace * PRESET_HINT_LINES + 6

-- A single-pick menu over list, writing field; anyText names the nil choice (false: none).
local function Pick(list, field, anyText)
    return function(self)
        RB.ShowChoiceMenu(self, list, choices[field], nil, function(value)
            choices[field] = value
            Changed()
        end, anyText)
    end
end

local classesButton = RB.OptionChoice(items, "Classes", "shape_classes", function(self) RB.ShowClassMenu(self) end)
local qualityButton = RB.OptionChoice(items, "Quality", "shape_quality", Pick(RB.ITEM_QUALITIES, "quality", "Retail's"))
local bindingButton = RB.OptionChoice(items, "Binding", "shape_binding", Pick(RB.ITEM_BINDINGS, "bonding", false))
local itemLevel = RB.OptionField(items, "ItemLevel", "Item level", 70, "opt_itemLevel")
local requiredLevel = RB.OptionField(items, "RequiredLevel", "Required level", 70, "opt_requiredLevel")
RB.SetHint(requiredLevel, "0 (any level)")
local statsButton = RB.OptionChoice(items, "Stats", "shape_stats", Pick(RB.ITEM_STATS, "stats", false))
local combatButton = RB.OptionChoice(items, "Armour/damage", "shape_combat", Pick(RB.ITEM_COMBATS, "combat", false))
items:SetHeight(items.y + 2)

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

-- Repaints the labels, the preset highlight and hint, then Advanced's shape rows, from RB.itemChoices and the scope.
function RB.RefreshItemShape()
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
    presetHint:SetText(RB.PresetHint(current))
    RB.SetHint(itemLevel, RB.ItemLevelHint(choices, RB.buildLoneItem))
    RB.RefreshAdvanced()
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
    RB.ItemShapeOptions(choices, RB.buildLone, options)
end
