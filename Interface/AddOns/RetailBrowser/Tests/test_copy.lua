local h = require("harness")
local F = require("fixtures")
local RB = RetailBrowser

local function Labels(choices)
    local labels = {}
    for i, choice in ipairs(choices) do labels[i] = choice.label end
    return labels
end

local function Texts(choices)
    local texts = {}
    for i, choice in ipairs(choices) do texts[i] = choice.text end
    return texts
end

h.describe("Copy choices", function()
    h.it("ids in order, then the name and the row", function()
        local choices = RB.CopyChoices({ ids = { { "display", 184786 }, { "appearance", 11201 } }, name = "Helm",
            rowParts = { 184786, 11201 } })
        h.assertEq(Labels(choices), { "Copy display 184786", "Copy appearance 11201", "Copy name", "Copy row" })
        h.assertEq(choices[1], { label = "Copy display 184786", text = "184786", what = "display 184786" })
        h.assertEq(choices[4].text, "184786\t11201")
    end)

    h.it("never offers an empty, zero or missing value", function()
        local choices = RB.CopyChoices({ ids = { { "display", 0 }, { "appearance", nil }, { "model fdid", "" }, { "item id", 5 } },
            name = "", rowParts = { 5, 0 } })
        h.assertEq(Labels(choices), { "Copy item id 5" })
    end)

    h.it("no duplicate texts", function()
        local choices = RB.CopyChoices({ ids = { { "display", 7 }, { "model fdid", 7 } }, name = "7", texts = { { "value", "7" } } })
        h.assertEq(Texts(choices), { "7" })
    end)

    h.it("texts copy as labelled", function()
        local choices = RB.CopyChoices({ texts = { { "value", "1900" }, { "field = value", "Weapon = 1900" } } })
        h.assertEq(choices[2], { label = "Copy field = value", text = "Weapon = 1900", what = "field = value (Weapon = 1900)" })
    end)

    h.it("no context: no choices, no main copy", function()
        h.assertEq(RB.CopyChoices(nil), {})
        h.assertEq(RB.MainCopy(nil), nil)
    end)

    h.it("the main copy is the first choice", function()
        h.assertEq(RB.MainCopy({ ids = { { "display", 0 }, { "appearance", 3 } } }).text, "3")
    end)
end)

h.describe("Copy from list rows", function()
    h.it("an item appearance: display, appearance, model", function()
        local entry = RB.PickRows(F.Item()).entries[1]
        h.assertEq(Labels(RB.CopyChoices(entry)), { "Copy display 30606", "Copy appearance 1", "Copy modified appearance 2",
            "Copy model fdid 3", "Copy row" })
        h.assertEq(RB.MainCopy(entry).text, "30606")
    end)

    h.it("a set piece: item id, display, name, row", function()
        local entry = RB.PickRows(F.Set()).entries[2]
        h.assertEq(Labels(RB.CopyChoices(entry)), { "Copy item id 16964", "Copy display 29001", "Copy modified appearance 6",
            "Copy name", "Copy row" })
        h.assertEq(RB.CopyChoices(entry)[5].text, "16964\tGauntlets")
        h.assertEq(entry.title, "Gauntlets")
    end)

    h.it("a creature display: display, model fdid, extra", function()
        local entry = RB.PickRows(F.Creature(2)).entries[1]
        h.assertEq(Labels(RB.CopyChoices(entry)), { "Copy display 111839", "Copy model fdid 1011653", "Copy NPC extra 130617", "Copy row" })
        h.assertEq(entry.title, "Display 111839")
    end)

    h.it("a model's user in the pick list: its kind id and display", function()
        local d = F.Model()
        local entry = RB.PickRows(d).entries[2]
        h.assertEq(Labels(RB.CopyChoices(entry)), { "Copy item id 2", "Copy display 4", "Copy name", "Copy row" })
    end)

    h.it("a Used by row: the user's kind id, display and name", function()
        local entry = RB.UsedByRows(F.Model()).entries[1]
        h.assertEq(Labels(RB.CopyChoices(entry)), { "Copy creature id 1", "Copy display 3", "Copy name", "Copy row" })
        h.assertEq(RB.MainCopy(entry).what, "creature id 1")
    end)

    h.it("a Raw row: the value, field = value", function()
        local entry = RB.FieldEntries(F.Item())[2]
        h.assertEq(Texts(RB.CopyChoices(entry)), { "1900", "Weapon = 1900" })
        h.assertEq(entry.title, "Weapon")
    end)

    h.it("an Overview fact: the value, label = value", function()
        h.assertEq(Texts(RB.CopyChoices(RB.FieldCopy("Display", "30606"))), { "30606", "Display = 30606" })
        h.assertEq(RB.CopyChoices(RB.FieldCopy("Display", nil)), {})
    end)

    h.it("a field's menu names a short value, not a long one", function()
        h.assertEq(Labels(RB.CopyChoices(RB.FieldCopy("Display", "30606"))), { "Copy value 30606", "Copy field = value" })
        local long = string.rep("x", 40)
        h.assertEq(Labels(RB.CopyChoices(RB.FieldCopy("Stat 1", long))), { "Copy value", "Copy field = value" })
    end)
end)

h.describe("Copy from grid and queue rows", function()
    h.it("an item row: item id, display, name, row", function()
        local choices = RB.CopyChoices(RB.GridRowCopy({ kind = "item", id = 19019 }, F.Item()))
        h.assertEq(Labels(choices), { "Copy item id 19019", "Copy display 30606", "Copy name", "Copy row" })
        h.assertEq(choices[4].text, "19019\tThunderfury")
    end)

    h.it("a set row copies the set's own id, not its search key", function()
        local context = RB.GridRowCopy({ kind = "set", id = 9001 }, F.Set())
        h.assertEq(RB.MainCopy(context).label, "Copy set id 1")
        h.assertEq(context.title, "Battlegear")
    end)

    h.it("a mount row: mount id, spell, display", function()
        local choices = RB.CopyChoices(RB.GridRowCopy({ kind = "mount", id = 6 }, F.Mount()))
        h.assertEq(Labels(choices), { "Copy mount id 6", "Copy spell id 458", "Copy display 2404", "Copy name", "Copy row" })
    end)

    h.it("a model row and a creature row", function()
        h.assertEq(RB.MainCopy(RB.GridRowCopy({ kind = "model", id = 1011653 }, F.Model())).label, "Copy model fdid 1011653")
        h.assertEq(RB.MainCopy(RB.GridRowCopy({ kind = "creature", id = 203205 }, F.Creature(1))).label, "Copy creature id 203205")
    end)

    h.it("a row without details still copies its id and name", function()
        h.assertEq(Labels(RB.CopyChoices(RB.GridRowCopy({ kind = "item", id = 5, name = "X" }, nil))),
            { "Copy item id 5", "Copy name", "Copy row" })
    end)

    h.it("a queue row: new entry, source id, display", function()
        local item = { name = "Helm", entry = 9000000, d = F.Item(), row = { display = 30606 } }
        h.assertEq(Labels(RB.CopyChoices(RB.QueueRowCopy(item))), { "Copy entry 9000000", "Copy source id 19019", "Copy display 30606",
            "Copy name", "Copy row" })
    end)

    h.it("a skipped queue row has no entry", function()
        local item = { name = "Helm", d = F.Item(), row = { text = "" }, skipped = true }
        h.assertEq(RB.MainCopy(RB.QueueRowCopy(item)).label, "Copy source id 19019")
    end)

    h.it("a queue row with no item has nothing to copy", function()
        h.assertEq(RB.CopyChoices(RB.QueueRowCopy(nil)), {})
    end)
end)
