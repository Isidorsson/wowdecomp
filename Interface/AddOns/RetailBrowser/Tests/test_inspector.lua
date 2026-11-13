local h = require("harness")
local F = require("fixtures")
local RB = RetailBrowser
local T = RB.THEME

local function Plain(text)
    return (tostring(text):gsub("|c%x%x%x%x%x%x%x%x", ""):gsub("|r", ""))
end

h.describe("Inspector tabs per dataset", function()
    h.it("items: Overview, Appearances, Used by, Raw", function()
        h.assertEq(RB.InspectorTabsFor("item"), { "overview", "displays", "usedby", "raw" })
        h.assertEq(RB.InspectorTabLabel("displays", "item"), "Appearances")
    end)

    h.it("sets: Overview, Pieces, Raw", function()
        h.assertEq(RB.InspectorTabsFor("set"), { "overview", "displays", "raw" })
        h.assertEq(RB.InspectorTabLabel("displays", "set"), "Pieces")
    end)

    h.it("creatures and mounts: Overview, Displays, Raw", function()
        for _, kind in ipairs({ "creature", "mount" }) do
            h.assertEq(RB.InspectorTabsFor(kind), { "overview", "displays", "raw" }, kind)
            h.assertEq(RB.InspectorTabLabel("displays", kind), "Displays", kind)
        end
    end)

    h.it("models: Overview, Used by, Raw", function()
        h.assertEq(RB.InspectorTabsFor("model"), { "overview", "usedby", "raw" })
    end)

    h.it("no entry: Overview only", function()
        h.assertEq(RB.InspectorTabsFor(nil), { "overview" })
    end)

    h.it("every tab of every kind has a label", function()
        for _, kind in ipairs({ "creature", "item", "set", "model", "mount" }) do
            for _, key in ipairs(RB.InspectorTabsFor(kind)) do
                h.assertTrue(RB.InspectorTabLabel(key, kind) ~= nil, kind .. "/" .. key)
            end
        end
    end)
end)

h.describe("Source tags", function()
    h.it("a served row is Retail, in the served colour", function()
        local text, color = RB.SourceTag(false, 30606, true)
        h.assertEq(text, "Retail")
        h.assertEq(color, T.badge.served)
    end)

    h.it("an installed stock row is Stock 3.3.5", function()
        local text, color = RB.SourceTag(true, 100, false)
        h.assertEq(text, "Stock 3.3.5")
        h.assertEq(color, T.badge["3.3.5"])
    end)

    h.it("a row the server added is Custom", function()
        h.assertEq((RB.SourceTag(true, RB.STOCK_MAX_ITEM_DISPLAY + 1, true)), "Custom")
    end)
end)

h.describe("Pick list rows", function()
    h.it("creature: display, look, source; the picked row is focused", function()
        local rows = RB.PickRows(F.Creature(2))
        h.assertEq(#rows.columns, 3)
        h.assertEq(#rows.entries, 2)
        h.assertEq(Plain(rows.entries[1].cells[1]), "111839")
        h.assertEq(Plain(rows.entries[1].cells[2]), "Human M, 50%")
        h.assertEq(Plain(rows.entries[2].cells[2]), "plain model, 50%")
        h.assertEq(Plain(rows.entries[1].cells[3]), "Retail")
        h.assertEq(rows.focused, 1)
    end)

    h.it("item: display, appearance, source", function()
        local rows = RB.PickRows(F.Item())
        h.assertEq(#rows.columns, 3)
        h.assertEq(Plain(rows.entries[1].cells[1]), "30606")
        h.assertEq(Plain(rows.entries[1].cells[2]), "Appearance 1")
    end)

    h.it("set: item id, name and slot, source", function()
        local rows = RB.PickRows(F.Set())
        h.assertEq(Plain(rows.entries[2].cells[1]), "16964")
        h.assertEq(Plain(rows.entries[2].cells[2]), "Gauntlets, Hands")
        h.assertEq(Plain(rows.entries[2].cells[3]), "Stock 3.3.5")
    end)

    h.it("no entry: no rows", function()
        h.assertEq(#RB.PickRows(nil).entries, 0)
    end)
end)

h.describe("Used by rows", function()
    h.it("a model's users: id, name, kind; a click opens the user", function()
        local rows = RB.UsedByRows(F.Model())
        h.assertEq(#rows.columns, 3)
        h.assertEq(rows.entries[2].cells, { 2, "B", "Item" })
        h.assertEq(rows.entries[2].open, { kind = "item", id = 2 })
    end)

    h.it("no model: no rows", function()
        h.assertEq(#RB.UsedByRows(nil).entries, 0)
    end)
end)

h.describe("Raw fields", function()
    h.it("every labelled field, copying its copy value", function()
        local entries = RB.FieldEntries(F.Item())
        h.assertEq(#entries, 3)
        h.assertEq(entries[2].copy, "1900")
        h.assertEq(entries[2].cells[1], "Weapon")
        h.assertEq(Plain(entries[2].cells[2]), "delay 1900 ms, damage variance 0.4, damage type 0")
    end)

    h.it("no entry: no fields", function()
        h.assertEq(RB.FieldEntries(nil), {})
    end)
end)

h.describe("Display picker", function()
    h.it("names the picked display and its place among several", function()
        h.assertEq(RB.PickerText(F.Creature(3)), "Display 111839, 1 of 3")
    end)

    h.it("a single display has no place", function()
        h.assertEq(RB.PickerText(F.Creature(1)), "Display 111839")
    end)

    h.it("follows the pick", function()
        local d = F.Creature(3)
        RB.Pick(d, 3)
        h.assertEq(RB.PickerText(d), "Display 111841, 3 of 3")
        RB.pick = nil
    end)

    h.it("a model's user is named by its kind and id", function()
        h.assertEq(RB.PickerText(F.Model()), "Creature 1, 1 of 2")
    end)

    h.it("nil when there is nothing to pick", function()
        h.assertEq(RB.PickerText(F.Creature(0)), nil)
        h.assertEq(RB.PickerText(nil), nil)
    end)
end)
