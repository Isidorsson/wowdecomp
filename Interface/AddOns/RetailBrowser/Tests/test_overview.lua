local h = require("harness")
local RB = RetailBrowser
local T = RB.THEME

local F = require("fixtures")
local Creature, Item, Set, Model, Mount = F.Creature, F.Item, F.Set, F.Model, F.Mount

local function Titles(sections)
    local titles = {}
    for i, section in ipairs(sections) do titles[i] = section.title end
    return titles
end

local function Section(sections, title)
    for _, section in ipairs(sections) do
        if section.title == title then return section end
    end
end

local function Row(section, label)
    for _, row in ipairs(section.rows) do
        if row[1] == label then return row end
    end
end

local function LineWith(section, pattern)
    for _, line in ipairs(section.lines) do
        if (line.left or ""):match(pattern) or (line.right or ""):match(pattern) then return line end
    end
end

h.describe("Overview sections", function()
    h.it("is empty without details", function()
        h.assertEq(RB.OverviewSections(nil), {})
    end)

    h.it("creature: one fact grid", function()
        local sections = RB.OverviewSections(Creature(2))
        h.assertEq(Titles(sections), { "Creature" })
        h.assertEq(sections[1].kind, "kv")
        h.assertEq(sections[1].layout, "grid2")
    end)

    h.it("creature facts: ids, the picked display and the creature, no pick row", function()
        local facts = RB.OverviewSections(Creature(2))[1]
        h.assertTrue(Row(facts, "Creature id") ~= nil, "creature id")
        h.assertEq(Row(facts, "Display")[3], "111839")
        h.assertTrue(Row(facts, "Probability") ~= nil, "probability")
        h.assertTrue(Row(facts, "Rank") ~= nil, "rank")
        h.assertEq(Row(facts, "Picked"), nil)
    end)

    h.it("no section is a list: the lists live in the list tabs", function()
        for _, d in ipairs({ Creature(6), Item(), Set(), Model(), Mount() }) do
            for _, section in ipairs(RB.OverviewSections(d)) do
                h.assertTrue(section.kind ~= "list", d.kind .. ": " .. tostring(section.title))
            end
        end
    end)

    h.it("every fact section is a 2-column grid", function()
        for _, d in ipairs({ Creature(1), Item(), Set(), Model(), Mount() }) do
            for _, section in ipairs(RB.OverviewSections(d)) do
                if section.kind == "kv" then
                    h.assertEq(section.layout, "grid2", d.kind)
                end
            end
        end
    end)

    h.it("item: tooltip, then the item facts", function()
        local sections = RB.OverviewSections(Item())
        h.assertEq(sections[1].kind, "tooltip")
        h.assertEq(Titles(sections)[2], "Item")
        h.assertEq(#sections, 2)
    end)

    h.it("item facts fold in the stats: each stat, damage, weapon delay, sockets", function()
        local facts = RB.OverviewSections(Item())[2]
        h.assertEq(Row(facts, "Stat1")[2], "+10")
        h.assertEq(Row(facts, "Stat8")[2], "+80")
        h.assertEq(Row(facts, "Damage")[3], "200")
        h.assertEq(Row(facts, "Weapon delay")[3], "1900")
        h.assertTrue(Row(facts, "Sockets") ~= nil, "sockets")
        h.assertTrue(Row(facts, "IDI") ~= nil, "display")
    end)

    h.it("item tooltip: name in quality colour, item level in gold last", function()
        local lines = RB.OverviewSections(Item())[1].lines
        h.assertEq(lines[1].left, "Thunderfury")
        h.assertEq(lines[1].color, T.quality[5])
        h.assertEq(lines[#lines].left, "Item Level 80")
        h.assertEq(lines[#lines].color, T.itemLevel)
    end)

    h.it("item tooltip: slot and type, damage and speed, dps", function()
        local tooltip = RB.OverviewSections(Item())[1]
        local slot = LineWith(tooltip, "^One%-Hand$")
        h.assertEq(slot and slot.right, "Sword")
        local damage = LineWith(tooltip, "^100 %- 200 Damage$")
        h.assertEq(damage and damage.right, "Speed 1.90")
        h.assertTrue(LineWith(tooltip, "78%.9 damage per second") ~= nil, "dps line")
    end)

    h.it("item tooltip: every stat, sockets, required level", function()
        local tooltip = RB.OverviewSections(Item())[1]
        for i = 1, 8 do
            h.assertTrue(LineWith(tooltip, "^%+" .. (10 * i) .. " Stat" .. i .. "$") ~= nil, "stat " .. i)
        end
        h.assertTrue(LineWith(tooltip, "^Meta Socket$") ~= nil, "meta socket")
        h.assertTrue(LineWith(tooltip, "^Red Socket$") ~= nil, "red socket")
        h.assertTrue(LineWith(tooltip, "^Requires Level 60$") ~= nil, "required level")
    end)

    h.it("item without ItemSparse says so instead of stats", function()
        local d = Item()
        d.stats, d.fields, d.requiredLevel = nil, {}, nil
        h.assertTrue(LineWith(RB.OverviewSections(d)[1], "no ItemSparse") ~= nil)
    end)

    h.it("set: the set facts, then its classes", function()
        h.assertEq(Titles(RB.OverviewSections(Set())), { "Set", "Classes" })
    end)

    h.it("set classes light the mask's classes", function()
        local chips = Section(RB.OverviewSections(Set()), "Classes").chips
        h.assertEq(#chips, #RB.CLASSES)
        for i, chip in ipairs(chips) do
            h.assertEq(chip.on, i == 1 or i == 11, chip.text)
        end
    end)

    h.it("set with no class mask lights every class", function()
        local d = Set()
        d.classMask = 0
        for _, chip in ipairs(Section(RB.OverviewSections(d), "Classes").chips) do
            h.assertTrue(chip.on, chip.text)
        end
    end)

    h.it("model: one fact grid with its users and displays counted", function()
        local sections = RB.OverviewSections(Model())
        h.assertEq(Titles(sections), { "Model" })
        h.assertEq(Row(sections[1], "Users")[2], "2")
    end)

    h.it("mount: one fact grid", function()
        local sections = RB.OverviewSections(Mount())
        h.assertEq(Titles(sections), { "Mount" })
        h.assertEq(Row(sections[1], "Spell id")[2], "458")
    end)

    h.it("key-value rows copy the plain value", function()
        local facts = RB.OverviewSections(Creature(1))[1]
        h.assertEq(facts.rows[1], { "Creature id", "203205", "203205" })
    end)
end)
