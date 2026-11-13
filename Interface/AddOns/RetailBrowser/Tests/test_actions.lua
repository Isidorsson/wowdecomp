local h = require("harness")
local F = require("fixtures")
local RB = RetailBrowser

local function Keys(items)
    local keys = {}
    for i, item in ipairs(items) do keys[i] = item.key or "-" end
    return keys
end

local function Find(items, key)
    for _, item in ipairs(items) do
        if item.key == key then return item end
    end
end

-- Runs fn with a target (or none) and a search result of total rows.
local function WithWorld(target, total, fn)
    local saved = { _G.UnitExists, RB.state, RB.result }
    _G.UnitExists = function() return target end
    RB.state = { source = "search", kind = "item", text = "", filters = {} }
    RB.result = total and { total = total, page = 1, pages = 1, rows = {} } or nil
    local ok, err = pcall(fn)
    _G.UnitExists, RB.state, RB.result = saved[1], saved[2], saved[3]
    if not ok then error(err, 0) end
end

h.describe("Primary action", function()
    h.it("a set tries the set on", function()
        h.assertEq(RB.PrimaryAction(F.Set()), { key = "tryOn", label = "Try on set" })
    end)

    h.it("an item is added", function()
        h.assertEq(RB.PrimaryAction(F.Item()), { key = "addItem", label = "Add item" })
    end)

    h.it("a creature, mount or creature model with a display morphs you", function()
        for _, d in ipairs({ F.Creature(1), F.Mount(), F.Model() }) do
            h.assertEq(RB.PrimaryAction(d), { key = "morph", label = "Morph me" }, d.kind)
        end
    end)

    h.it("an entry with no display falls back to Copy id", function()
        local d = F.Model()
        d.creature = false
        h.assertEq(RB.PrimaryAction(d), { key = "copyId", label = "Copy id" })
    end)
end)

h.describe("More menu", function()
    h.it("an item: copies, GM command, Set target, Try on, Export CSV", function()
        WithWorld(true, 5, function()
            h.assertEq(Keys(RB.MoreItems(F.Item(), 0)), { "copyId", "copyDisplay", "copyAll", "copyGm", "npcModel", "tryOn", "exportCsv" })
        end)
    end)

    h.it("a set offers Add item in place of Try on", function()
        WithWorld(true, 5, function()
            local keys = Keys(RB.MoreItems(F.Set(), 0))
            h.assertEq(keys[6], "addItem")
            h.assertTrue(not Find(RB.MoreItems(F.Set(), 0), "tryOn"), "no Try on")
        end)
    end)

    h.it("a creature offers neither Add item nor Try on", function()
        WithWorld(true, 5, function()
            h.assertEq(Keys(RB.MoreItems(F.Creature(1), 0)), { "copyId", "copyDisplay", "copyAll", "copyGm", "npcModel", "exportCsv" })
        end)
    end)

    h.it("Set target is off without a target, on with one", function()
        WithWorld(false, 5, function()
            h.assertEq(Find(RB.MoreItems(F.Creature(1), 0), "npcModel").enabled, false)
        end)
        WithWorld(true, 5, function()
            h.assertEq(Find(RB.MoreItems(F.Creature(1), 0), "npcModel").enabled, true)
        end)
    end)

    h.it("Export CSV is off for an empty result or no search", function()
        WithWorld(true, 0, function()
            h.assertEq(Find(RB.MoreItems(F.Item(), 0), "exportCsv").enabled, false)
        end)
        WithWorld(true, nil, function()
            h.assertEq(Find(RB.MoreItems(F.Item(), 0), "exportCsv").enabled, false)
        end)
        WithWorld(true, 3, function()
            h.assertEq(Find(RB.MoreItems(F.Item(), 0), "exportCsv").enabled, true)
        end)
    end)

    h.it("Copy display id is off for an entry with no displays", function()
        WithWorld(true, 1, function()
            local d = F.Creature(0)
            h.assertEq(Find(RB.MoreItems(d, 0), "copyDisplay").enabled, false)
        end)
    end)

    h.it("with no entry, the entry actions are off and Export CSV still works", function()
        WithWorld(true, 2, function()
            local items = RB.MoreItems(nil, 0)
            h.assertEq(Find(items, "copyId").enabled, false)
            h.assertEq(Find(items, "exportCsv").enabled, true)
        end)
    end)

    h.it("checked rows add a titled group of bulk actions", function()
        WithWorld(true, 5, function()
            local items = RB.MoreItems(F.Item(), 3)
            local at = #RB.MoreItems(F.Item(), 0) + 1
            h.assertEq(items[at].title, "3 checked rows")
            local keys = Keys(items)
            h.assertEq({ unpack(keys, at + 1) }, { "bulkCopyIds", "bulkCopyRows", "bulkCsv", "bulkGm", "bulkAdd", "bulkTryOn", "bulkFavourite" })
            h.assertTrue(Find(items, "bulkAdd").enabled, "bulk add on")
        end)
    end)

    h.it("bulk Add item goes through RB.BulkAdd, which keeps the confirm guard", function()
        local saved, calls = RB.BulkAdd, 0
        RB.BulkAdd = function() calls = calls + 1 end
        RB.RunMoreItem({ key = "bulkAdd" })
        RB.BulkAdd = saved
        h.assertEq(calls, 1)
    end)

    h.it("a disabled entry does not run", function()
        local saved, ran = RB.ACTIONS.copyId.run, false
        RB.ACTIONS.copyId.run = function() ran = true end
        RB.RunMoreItem({ key = "copyId", enabled = false })
        RB.ACTIONS.copyId.run = saved
        h.assertTrue(not ran, "not run")
    end)
end)
