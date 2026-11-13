local h = require("harness")
local F = require("fixtures")
local RB = RetailBrowser

h.describe("Item shape", function()
    h.it("a new class clears the type and slot", function()
        local choices = { classId = 2, subclass = 1, inventoryType = 17 }
        RB.PickItemClass(choices, 2)
        h.assertEq(choices.inventoryType, 17, "same class keeps the slot")
        RB.PickItemClass(choices, 4)
        h.assertEq(choices.subclass, nil, "type")
        h.assertEq(choices.inventoryType, nil, "slot")
    end)

    h.it("a type with one slot takes it and a type sharing the slot keeps it", function()
        local choices = { classId = 2 }
        RB.PickItemType(choices, 1)
        h.assertEq(choices.inventoryType, 17, "two-hand axe")
        RB.PickItemType(choices, 0)
        h.assertEq(choices.inventoryType, nil, "one-hand axe has three slots, none of them Two-Hand")
        choices.inventoryType = 21
        RB.PickItemType(choices, 7)
        h.assertEq(choices.inventoryType, 21, "sword keeps Main Hand")
    end)

    h.it("only a complete shape on a lone item is sent", function()
        local choices = { classId = 2, subclass = 1 }
        h.assertTrue(RB.ItemShapePartial(choices), "partial")
        h.assertEq(RB.ItemShapeOptions(choices, true, {}).classId, nil, "partial shape")
        choices.inventoryType = 17
        local options = RB.ItemShapeOptions(choices, true, {})
        h.assertEq({ options.classId, options.subclass, options.inventoryType }, { 2, 1, 17 })
        h.assertEq(RB.ItemShapeOptions(choices, false, {}).classId, nil, "a set")
        h.assertTrue(not RB.ItemShapePartial({}), "nothing picked")
    end)

    h.it("every offered slot is named", function()
        for _, types in pairs(RB.ITEM_TYPES) do
            for _, kind in ipairs(types) do
                for _, slot in ipairs(kind[3]) do
                    h.assertEq(type(RB.ITEM_SLOTS[slot]), "string", "slot " .. slot .. " of " .. kind[2])
                end
            end
        end
    end)
end)

h.describe("Item choices", function()
    h.it("classes become a mask, none is every class", function()
        h.assertEq(RB.ClassMask({}), 0)
        h.assertEq(RB.ClassMask({ [1] = true, [3] = true }), 5)
        h.assertEq(RB.ClassMask({ [11] = true, [6] = true }), 1024 + 32)
        h.assertEq(RB.ClassesText({}), "Every class")
        h.assertEq(RB.ClassesText({ [8] = true, [1] = true }), "Warrior, Mage")
        h.assertEq(RB.ClassesText({ [1] = true, [2] = true, [3] = true }), "3 classes")
    end)

    h.it("options default to no stats and zero armour and damage", function()
        local options = RB.ItemShapeOptions({}, true, {})
        h.assertEq({ options.stats, options.combat, options.allowableClass }, { "none", "zero", 0 })
        h.assertEq(options.quality, nil)
        h.assertEq(RB.DEFAULT_ITEM_PRESET.key, "white")
    end)

    h.it("presets set quality, binding, stats and combat but keep the shape and classes", function()
        local choices = { classId = 2, subclass = 1, inventoryType = 17, bonding = 1, classes = { [1] = true } }
        RB.ApplyItemPreset(choices, RB.ITEM_PRESETS[2])
        h.assertEq({ choices.quality, choices.stats, choices.combat }, { 1, "none", "zero" })
        h.assertEq(choices.bonding, nil)
        h.assertEq({ choices.inventoryType, choices.classes[1] }, { 17, true })
        h.assertEq(RB.ItemPresetOf(choices).key, "white")
        choices.quality = 3
        h.assertEq(RB.ItemPresetOf(choices), nil, "edited past every preset")
    end)

    h.it("item level is 1 unless typed or the preset asks for retail's", function()
        local item = { kind = "item", itemLevel = 200, sparseItemLevel = 226 }
        local choices = {}
        RB.ApplyItemPreset(choices, RB.DEFAULT_ITEM_PRESET)
        h.assertEq(RB.ItemLevelFor(choices, nil, item), 1, "blank")
        h.assertEq(RB.ItemLevelFor(choices, 60, item), 60, "typed")
        h.assertEq(RB.ItemLevelFor(choices, 0, item), 0, "typed 0")
        RB.ApplyItemPreset(choices, RB.ITEM_PRESETS[1])
        h.assertEq(RB.ItemLevelFor(choices, nil, item), 226, "retail copy: the sparse level")
        h.assertEq(RB.ItemLevelFor(choices, nil, { kind = "item", itemLevel = 200 }), 200, "retail copy: the index level")
        h.assertEq(RB.ItemLevelFor(choices, nil, F.Set()), nil, "a set: each piece its own")
        h.assertEq(RB.ItemLevelHint(choices, nil), "retail's", "retail hint")
        RB.ApplyItemPreset(choices, RB.DEFAULT_ITEM_PRESET)
        h.assertEq(RB.ItemLevelHint(choices, item), "1", "blank hint")
    end)
end)

h.describe("Build page kinds", function()
    h.it("names the kinds a build holds", function()
        h.assertEq(RB.BuildKinds({ F.Creature(1), F.Mount() }), { creatures = true })
        h.assertEq(RB.BuildKinds({ F.Item() }), { items = true })
        h.assertEq(RB.BuildKinds({ F.Set(), F.Model() }), { items = true, sets = true, creatures = true })
        h.assertEq(RB.BuildKinds({}), {})
    end)

end)

h.describe("Preset hints", function()
    h.it("every preset has a hint line", function()
        for _, preset in ipairs(RB.ITEM_PRESETS) do
            h.assertTrue(type(preset.hint) == "string" and preset.hint ~= "", preset.key)
        end
    end)

    h.it("the hint line is the picked preset's", function()
        for _, preset in ipairs(RB.ITEM_PRESETS) do
            h.assertEq(RB.PresetHint(preset), preset.hint)
        end
    end)

    h.it("choices edited past every preset say so", function()
        h.assertTrue(RB.PresetHint(nil) ~= "")
    end)

    h.it("the presets keep their order", function()
        h.assertEq(RB.ITEM_PRESETS[1].key, "retail")
        h.assertEq(RB.ITEM_PRESETS[2].key, "white")
        h.assertEq(RB.DEFAULT_ITEM_PRESET, RB.ITEM_PRESETS[2])
    end)
end)
