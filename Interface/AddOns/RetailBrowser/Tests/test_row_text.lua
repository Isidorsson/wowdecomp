local h = require("harness")
local RB = RetailBrowser
local T = RB.THEME
local RowText = RB.RowText

local F = require("fixtures")

-- A search row as RetailSearch hands it back, with its details attached.
local function Row(d, extra)
    local row = { kind = d.kind, id = d.id, name = d.name, displayId = d.displayId or 0, icon = d.icon or 0, quality = d.quality or 1, d = d }
    for k, v in pairs(extra or {}) do row[k] = v end
    return row
end

local function Of(d, extra)
    local row = Row(d, extra)
    return RowText.Of(row, row.d)
end

h.describe("Row text", function()
    h.it("an item: quality colour, slot, type and item level, the item id", function()
        local text = Of(F.Item())
        h.assertEq(text.name, "Thunderfury")
        h.assertEq(text.color, T.quality[5])
        h.assertEq(text.secondary, "One-Hand, Sword, iLvl 80")
        h.assertEq(text.id, "19019")
    end)

    h.it("a creature: rank colour, type, rank and display count", function()
        local d = F.Creature(3)
        d.classification = 1
        local text = Of(d)
        h.assertEq(text.color, T.rank[1])
        h.assertEq(text.secondary, "Humanoid, Elite, 3 displays")
        h.assertEq(text.id, "203205")
    end)

    h.it("a normal creature with one display says only its type", function()
        local text = Of(F.Creature(1))
        h.assertEq(text.color, T.rank[0])
        h.assertEq(text.secondary, "Humanoid")
    end)

    h.it("a set: source, pieces and armour, the set's own id", function()
        local text = Of(F.Set())
        h.assertEq(text.secondary, "Item set, 2 pieces, Plate")
        h.assertEq(text.id, "1")
        h.assertEq(text.color, T.text)
    end)

    h.it("a model: its kind and users, the fdid", function()
        local text = Of(F.Model())
        h.assertEq(text.secondary, "Creature model, 2 users")
        h.assertEq(text.id, "1011653")
    end)

    h.it("a mount: type and spell", function()
        local text = Of(F.Mount())
        h.assertEq(text.secondary, "Ground, spell 458")
        h.assertEq(text.id, "6")
    end)

    h.it("missing fields are left out, never written as nil", function()
        local d = F.Item()
        d.inventoryType, d.subclassName, d.itemLevel = nil, nil, 0
        local text = Of(d)
        h.assertEq(text.secondary, "")
        local bare = RowText.Of({ kind = "mount", id = 7, name = "X" }, nil)
        h.assertEq(bare.secondary, "")
        h.assertEq(bare.id, "7")
        h.assertTrue(not bare.secondary:find("nil"), bare.secondary)
    end)

    h.it("an unknown kind still has a name and an id", function()
        local text = RowText.Of({ kind = "nope", id = 3, name = "Odd" }, {})
        h.assertEq({ text.name, text.secondary, text.id }, { "Odd", "", "3" })
    end)
end)

h.describe("Saved row text", function()
    h.it("dispatches on the row's own kind and names the kind first", function()
        local item = F.Item()
        local text = RowText.SavedOf({ kind = "item", id = 19019, name = "Thunderfury", quality = 1 }, item)
        h.assertEq(text.secondary, "Item, One-Hand, Sword, iLvl 80")
        h.assertEq(text.color, T.quality[5])
        local mount = RowText.SavedOf({ kind = "mount", id = 6, name = "Brown Horse" }, F.Mount())
        h.assertEq(mount.secondary, "Mount, Ground, spell 458")
    end)

    h.it("without details it says only the kind", function()
        h.assertEq(RowText.SavedOf({ kind = "set", id = 4, name = "S" }, nil).secondary, "Set")
    end)
end)

h.describe("Row icons", function()
    local NO_LOOKUP = {}

    h.it("an item uses its retail icon, with the fdid for the prefetch", function()
        local row = Row(F.Item())
        local path, fdid = RowText.Icon(row, row.d, NO_LOOKUP)
        h.assertEq(path, "retail\\135349.blp")
        h.assertEq(fdid, 135349)
    end)

    h.it("an item without an icon falls back to the question mark", function()
        local d = F.Item()
        d.icon = 0
        local row = Row(d)
        h.assertEq((RowText.Icon(row, d, NO_LOOKUP)), "Interface\\Icons\\INV_Misc_QuestionMark")
    end)

    h.it("a creature gets a stock icon for its type, and a default for unknown types", function()
        local d = F.Creature(1)
        h.assertEq((RowText.Icon(Row(d), d, NO_LOOKUP)), "Interface\\Icons\\INV_Misc_Head_Human_01")
        d.type = 99
        h.assertEq((RowText.Icon(Row(d), d, NO_LOOKUP)), "Interface\\Icons\\Ability_Hunter_BeastCall")
    end)

    h.it("a mount uses its spell's icon when the client knows the spell, else a mount icon", function()
        local d = F.Mount()
        local known = { spellIcon = function(id) return id == 458 and "Interface\\Icons\\Ability_Mount_RidingHorse_Brown" or nil end }
        h.assertEq((RowText.Icon(Row(d), d, known)), "Interface\\Icons\\Ability_Mount_RidingHorse_Brown")
        d.spellId = 1
        h.assertEq((RowText.Icon(Row(d), d, known)), "Interface\\Icons\\Ability_Mount_RidingHorse")
    end)

    h.it("a set uses its first piece's icon when it can be looked up", function()
        local d = F.Set()
        local lookup = { itemIcon = function(id) return id == 16963 and 133073 or nil end }
        local path, fdid = RowText.Icon(Row(d), d, lookup)
        h.assertEq({ path, fdid }, { "retail\\133073.blp", 133073 })
        h.assertEq((RowText.Icon(Row(d), d, NO_LOOKUP)), "Interface\\Icons\\INV_Chest_Chain")
    end)

    h.it("models have a creature and an item icon; no details gives the kind's icon", function()
        local d = F.Model()
        h.assertEq((RowText.Icon(Row(d), d, NO_LOOKUP)), "Interface\\Icons\\INV_Misc_Statue_02")
        d.creature = false
        h.assertEq((RowText.Icon(Row(d), d, NO_LOOKUP)), "Interface\\Icons\\INV_Chest_Plate04")
        h.assertEq((RowText.Icon({ kind = "creature", id = 1 }, nil, NO_LOOKUP)), "Interface\\Icons\\Ability_Hunter_BeastCall")
    end)
end)

h.describe("Page icons", function()
    h.it("works out each row's icon once and lists the retail ones for the prefetch", function()
        local set, item, creature = Row(F.Set()), Row(F.Item()), Row(F.Creature(1))
        local lookup = { itemIcon = function(id) return id == 16963 and 133073 or nil end }
        h.assertEq(RowText.PageIcons({ set, item, creature }, lookup), { 133073, 135349 })
        h.assertEq({ set.iconPath, set.iconFdid }, { "retail\\133073.blp", 133073 })
        h.assertEq(creature.iconPath, "Interface\\Icons\\INV_Misc_Head_Human_01")
        h.assertEq(creature.iconFdid, nil)
    end)

    h.it("lists an icon several rows share once", function()
        local a, b = Row(F.Item()), Row(F.Item())
        h.assertEq(RowText.PageIcons({ a, b }, NO_LOOKUP), { 135349 })
    end)
end)

h.describe("Export cells", function()
    local columns = {
        { key = "name", label = "Name", cell = function(row) return row.name end },
        { key = "id", label = "Id", cell = function(row) return row.id, 1, 1, 1 end },
        { key = "nothing", label = "Not exported" },
    }

    h.it("computes a row's cells once per column set", function()
        local row = { name = "A", id = 1 }
        local cells = RB.CellsOf(row, columns)
        h.assertEq(cells[1][1], "A")
        h.assertTrue(RB.CellsOf(row, columns) == cells, "cached")
    end)

    h.it("rows as text: a header of the columns with cells, one line a row", function()
        local lines = RB.RowsText(columns, { { name = "A", id = 1 }, { name = "B", id = 2 } }, "\t")
        h.assertEq(lines, { "Name\tId", "A\t1", "B\t2" })
    end)

    h.it("CSV quotes cells with commas or quotes", function()
        local lines = RB.RowsText(columns, { { name = 'Say "hi", then', id = 3 } }, ",")
        h.assertEq(lines[2], '"Say ""hi"", then",3')
    end)

    h.it("the real columns of every kind export a header and a line per row", function()
        for _, kind in ipairs({ "creature", "item", "set", "model", "mount", "saved" }) do
            local lines = RB.RowsText(RB.COLUMNS[kind], { { kind = "item", id = 1, name = "X", quality = 1, d = F.Item() } }, ",")
            h.assertEq(#lines, 2, kind)
            h.assertTrue(lines[1]:find("Name", 1, true) ~= nil, kind .. " header")
        end
    end)
end)
