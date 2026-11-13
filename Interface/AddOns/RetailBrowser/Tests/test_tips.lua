local h = require("harness")
local RB = RetailBrowser

local function TocFiles()
    local files = {}
    for line in io.lines("RetailBrowser.toc") do
        if line:match("%.lua%s*$") then
            files[#files + 1] = line:match("^%s*(.-)%s*$")
        end
    end
    return files
end

local function ReadFile(file)
    local handle = assert(io.open(file, "r"))
    local text = handle:read("*a")
    handle:close()
    return text
end

local function Keys(map)
    local keys = {}
    for key in pairs(map) do keys[#keys + 1] = key end
    return keys
end

-- The suffixes a dynamic tip key ("tab_" .. key) can take, from the tables the frames build them from.
local function TabSuffixes()
    local suffixes = {}
    for _, tab in ipairs(RB.Layout.Tabs(RB.KINDS)) do suffixes[#suffixes + 1] = tab.key end
    for _, kind in ipairs(RB.KINDS) do
        for _, key in ipairs(RB.InspectorTabsFor(kind.key)) do suffixes[#suffixes + 1] = key end
    end
    return suffixes
end

local function FilterSuffixes()
    local suffixes = {}
    for _, columns in pairs(RB.COLUMNS) do
        for _, column in ipairs(columns) do
            if column.filter then suffixes[#suffixes + 1] = column.filter.type end
        end
    end
    return suffixes
end

local function PresetSuffixes()
    local suffixes = {}
    for _, preset in ipairs(RB.ITEM_PRESETS) do suffixes[#suffixes + 1] = preset.key end
    return suffixes
end

local FAMILIES = {
    tab_ = TabSuffixes,
    action_ = function() return Keys(RB.ACTIONS) end,
    filter_ = FilterSuffixes,
    shape_preset_ = PresetSuffixes,
    scope_ = function() return Keys(RB.BuildScopeLabels(0, 0)) end,
}

-- The tip families named by a prefix (TIPS keys "tool_fit", "opt_name" have the prefixes tool_ and opt_).
local function TipPrefixes(tips)
    local prefixes = {}
    for key in pairs(tips) do
        local prefix = key:match("^(%l+_)")
        if prefix then prefixes[prefix] = true end
    end
    return prefixes
end

-- Every tip key the addon files name, as { [key] = "file" }, and the dynamic prefixes they build keys from. A key is
-- named by RB.AttachTip(x, "key"), RB.TIPS["key"] or RB.TIPS.key, tip = "key", or as any string literal with a tip
-- family's prefix (the helpers that pass a tipKey on, OptionField(..., "opt_name")).
local function UsedTips(files, tips)
    local used, dynamic = {}, {}
    local prefixes = TipPrefixes(tips)
    for _, file in ipairs(files) do
        if file ~= "Tips.lua" then
            local text = ReadFile(file)
            -- A key ending in _ is a dynamic prefix ("action_" .. key), counted below.
            local function Use(key)
                if not key:match("_$") then used[key] = used[key] or file end
            end
            for key in text:gmatch("AttachTip%([^,()]+,%s*\"([%w_]+)\"%s*%)") do Use(key) end
            for key in text:gmatch("%f[%w_]TIPS%[\"([%w_]+)\"%]") do Use(key) end
            for key in text:gmatch("%f[%w_]TIPS%.([%a_][%w_]*)") do Use(key) end
            for key in text:gmatch("tip%s*=%s*\"([%w_]+)\"") do Use(key) end
            for literal in text:gmatch("\"([%a][%w_]*)\"") do
                local prefix = literal:match("^(%l+_)")
                if prefix and prefixes[prefix] then Use(literal) end
            end
            for prefix in text:gmatch("\"([%a][%w_]*_)\"%s*%.%.") do
                dynamic[prefix] = dynamic[prefix] or file
            end
        end
    end
    return used, dynamic
end

local function Expand(used, dynamic)
    local unknown = {}
    for prefix, file in pairs(dynamic) do
        local family = FAMILIES[prefix]
        if family then
            for _, suffix in ipairs(family()) do used[prefix .. suffix] = used[prefix .. suffix] or file end
        else
            unknown[#unknown + 1] = file .. ": " .. prefix
        end
    end
    table.sort(unknown)
    return unknown
end

local function Missing(used, tips)
    local missing = {}
    for key, file in pairs(used) do
        if not tips[key] then missing[#missing + 1] = file .. ": " .. key end
    end
    table.sort(missing)
    return missing
end

local function Unused(used, tips)
    local unused = {}
    for key in pairs(tips) do
        if not used[key] then unused[#unused + 1] = key end
    end
    table.sort(unused)
    return unused
end

-- Keys written twice in the RB.TIPS table literal (Lua keeps the last one silently).
local function DuplicateTipKeys()
    local text = ReadFile("Tips.lua")
    local body = text:match("RB%.TIPS = (%b{})")
    local seen, dupes = {}, {}
    for key in body:gmatch("\n%s+([%a_][%w_]*) = {") do
        if seen[key] then dupes[#dupes + 1] = key end
        seen[key] = true
    end
    return dupes
end

h.describe("Tips", function()
    local used, dynamic = UsedTips(TocFiles(), RB.TIPS)
    local unknown = Expand(used, dynamic)

    h.it("the scan finds the tips (sanity)", function()
        h.assertTrue(used.close and used.sql_apply and used.opt_name and used.tab_item and used.action_morph,
            "literal, helper and dynamic keys are found")
    end)

    h.it("every dynamic tip prefix has a known family", function()
        h.assertEq(unknown, {})
    end)

    h.it("every tip the addon names exists in RB.TIPS", function()
        h.assertEq(Missing(used, RB.TIPS), {})
    end)

    h.it("every RB.TIPS key is used", function()
        h.assertEq(Unused(used, RB.TIPS), {})
    end)

    h.it("a missing and an unused tip are reported", function()
        local tips = { close = RB.TIPS.close, orphan = { "Orphan" } }
        h.assertTrue(#Missing({ close = "x", gone = "y.lua" }, tips) == 1)
        h.assertEq(Unused({ close = "x" }, tips), { "orphan" })
    end)

    h.it("no RB.TIPS key is written twice", function()
        h.assertEq(DuplicateTipKeys(), {})
    end)

    h.it("each bottom tab's tip names its key", function()
        for _, tab in ipairs(RB.Layout.Tabs(RB.KINDS)) do
            h.assertEq(RB.TIPS["tab_" .. tab.key].key, tab.hotkey, tab.key)
        end
    end)

    h.it("each action's and checked-rows action's tip names its key", function()
        for key, action in pairs(RB.ACTIONS) do
            h.assertEq(RB.TIPS["action_" .. key].key, action.hotkey, key)
        end
        for _, action in ipairs(RB.BULK_ACTIONS) do
            h.assertEq(RB.TIPS[action.tip].key, action.hotkey, action.key)
        end
    end)

    h.it("each inspector tab's tip names its key", function()
        for key, letter in pairs(RB.INSPECTOR_TAB_KEYS) do
            h.assertEq(RB.TIPS["tab_" .. key].key, letter, key)
        end
    end)
end)

h.describe("Inspector tab keys", function()
    h.it("every inspector tab has its own letter", function()
        local letters = {}
        for _, kind in ipairs(RB.KINDS) do
            for _, key in ipairs(RB.InspectorTabsFor(kind.key)) do
                local letter = RB.INSPECTOR_TAB_KEYS[key]
                h.assertTrue(letter and #letter == 1, key)
                h.assertTrue(letters[letter] == nil or letters[letter] == key, letter .. " twice")
                letters[letter] = key
            end
        end
    end)
end)
