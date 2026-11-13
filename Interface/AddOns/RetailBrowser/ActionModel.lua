-- The inspector's actions without their buttons (Tests/ runs it): RB.ACTIONS by key (its label, grid key, run and
-- enabled), the one primary action a kind's bar shows (RB.PrimaryAction), and the More menu's entries (RB.MoreItems),
-- the checked rows' bulk actions included. Actions.lua draws the bar and the menu; the keys, the star and the menu run
-- them through RB.RunAction and RB.RunMoreItem.

local RB = RetailBrowser

RB.ACTIONS = {}

-- global: runs without a shown entry (enabled then gets nil).
local function AddAction(key, label, hotkey, run, enabled, global)
    RB.ACTIONS[key] = { label = label, hotkey = hotkey, run = run, enabled = enabled, global = global }
end

function RB.ActionEnabled(key, d)
    local action = RB.ACTIONS[key]
    if not action or (not d and not action.global) then
        return false
    end
    return not action.enabled or action.enabled(d) and true or false
end

function RB.RunAction(key)
    local d = RB.details
    if RB.ActionEnabled(key, d) then
        RB.ACTIONS[key].run(d)
        return true
    end
end

local function IsItemKind(d)
    return d.kind == "item" or d.kind == "set"
end

AddAction("morph", "Morph me", "M", function(d) RB.SendCommand(RB.CommandsFor(d).morph) end,
    function(d) return RB.CommandsFor(d).morph ~= nil end)
AddAction("npcModel", "Set target", "T", function(d) RB.SendCommand(RB.CommandsFor(d).npcModel) end,
    function(d) return RB.CommandsFor(d).npcModel ~= nil and UnitExists("target") end)
AddAction("addItem", "Add item", "I", function(d)
    for _, command in ipairs(RB.CommandsFor(d).addItem) do RB.SendCommand(command) end
end, function(d) return #RB.CommandsFor(d).addItem > 0 end)
AddAction("tryOn", "Try on", "Y", function() RB.SchedulePreview(true) end, IsItemKind)
AddAction("copyId", "Copy id", "Ctrl+C", function(d) RB.Copy(RB.PrimaryId(d), "id " .. RB.PrimaryId(d)) end)
AddAction("copyDisplay", "Copy display id", "Alt+C", function(d)
    local picked = RB.Picked(d)
    local display = picked and picked.displayId
    if display then RB.Copy(display, "display " .. display) end
end, function(d) return RB.Picked(d) ~= nil end)
AddAction("copyAll", "Copy all", "Ctrl+Shift+C", function(d) RB.Copy(RB.PlainText(d), "all fields") end)
AddAction("copyGm", "GM command", "G", function(d) RB.Copy(RB.GmCommandText(d), "GM command") end,
    function(d) return RB.GmCommandText(d) ~= "" end)
AddAction("favourite", "Favourite", "F", function(d)
    local on = RB.ToggleFavourite(d.kind, d.id, d.name)
    RB.Print((on and "added " or "removed ") .. d.name .. (on and " to" or " from") .. " favourites")
    RB.AfterFavouriteChange()
end)
AddAction("build", "Build SQL", "B", function() RB.ShowBuild() end,
    function(d) return RB.BUILD_TABLES[d.kind] ~= nil end)
AddAction("exportCsv", "Export CSV", "E", function() RB.ExportCsv() end, function()
    return RB.state ~= nil and RB.state.source == "search" and RB.result ~= nil and (RB.result.total or 0) > 0
end, true)

-- Each kind's main action; an entry with no display to morph falls back to Copy id.
local PRIMARY = { creature = "morph", mount = "morph", model = "morph", item = "addItem", set = "tryOn" }
local FALLBACK = "copyId"

function RB.PrimaryAction(d)
    local key = d and PRIMARY[d.kind] or FALLBACK
    if key == "morph" and not RB.ActionEnabled("morph", d) then
        key = FALLBACK
    end
    local label = key == "tryOn" and "Try on set" or RB.ACTIONS[key].label
    return { key = key, label = label }
end

-- The More menu: the entry's other actions (an item's Try on, a set's Add item: the one the primary button does not
-- show), Export CSV, then the checked rows' actions under a title. Bulk Add keeps its confirm guard (RB.BulkAdd).
local MORE = { "copyId", "copyDisplay", "copyAll", "copyGm", "npcModel" }
local MORE_BY_KIND = { item = "tryOn", set = "addItem" }

RB.BULK_ACTIONS = {
    { key = "bulkCopyIds", label = "Copy ids", hotkey = "Ctrl+C", tip = "bulk_ids", run = function() RB.BulkCopyIds() end },
    { key = "bulkCopyRows", label = "Copy rows", hotkey = "Ctrl+Shift+C", tip = "bulk_rows", run = function() RB.BulkCopyRows() end },
    { key = "bulkCsv", label = "Copy CSV", hotkey = "Shift+E", tip = "bulk_csv", run = function() RB.BulkCsv() end },
    { key = "bulkGm", label = "GM commands", hotkey = "G", tip = "bulk_gm", run = function() RB.BulkGm() end },
    { key = "bulkAdd", label = "Add items", hotkey = "I", tip = "bulk_add", run = function() RB.BulkAdd() end },
    { key = "bulkTryOn", label = "Try on", hotkey = "Y", tip = "bulk_try", run = function() RB.BulkTryOn() end },
    { key = "bulkFavourite", label = "Favourite", hotkey = "F", tip = "bulk_fav", run = function() RB.BulkFavourite() end },
}
local BULK = {}
for _, action in ipairs(RB.BULK_ACTIONS) do
    BULK[action.key] = action
end

local function ActionItem(key, d)
    local action = RB.ACTIONS[key]
    return { key = key, label = action.label, hotkey = action.hotkey, tip = "action_" .. key, enabled = RB.ActionEnabled(key, d) }
end

function RB.MoreItems(d, checkedCount)
    local items = {}
    for _, key in ipairs(MORE) do
        items[#items + 1] = ActionItem(key, d)
    end
    local extra = d and MORE_BY_KIND[d.kind]
    if extra then
        items[#items + 1] = ActionItem(extra, d)
    end
    items[#items + 1] = ActionItem("exportCsv", d)
    if (checkedCount or 0) > 0 then
        items[#items + 1] = { title = checkedCount .. " checked rows" }
        for _, action in ipairs(RB.BULK_ACTIONS) do
            items[#items + 1] = { key = action.key, label = action.label, hotkey = action.hotkey, tip = action.tip, enabled = true }
        end
    end
    return items
end

function RB.RunMoreItem(item)
    if item.enabled == false then
        return
    end
    local bulk = BULK[item.key]
    if bulk then
        bulk.run()
    else
        RB.RunAction(item.key)
    end
end

-- The copy menu's choices for an id-bearing row, as { label, text, what } for RB.Copy: context.ids ({ name, value }
-- pairs, the first being the row's main id), its name, its texts ({ label, text }) and "Copy row" (rowParts joined by
-- tabs). Empty and zero values are left out, and a text another choice already copies.
local function Usable(value)
    local text = value ~= nil and tostring(value) or ""
    return text ~= "" and text ~= "0" and text or nil
end

local function RowText(parts)
    local kept = {}
    for i = 1, #(parts or {}) do
        kept[#kept + 1] = Usable(parts[i])
    end
    return #kept > 1 and table.concat(kept, "\t") or nil
end

function RB.CopyChoices(context)
    local choices, seen = {}, {}
    local function Add(label, text, what)
        if text and not seen[text] then
            seen[text] = true
            choices[#choices + 1] = { label = label, text = text, what = what }
        end
    end
    if not context then
        return choices
    end
    for _, id in ipairs(context.ids or {}) do
        local text = Usable(id[2])
        Add(text and "Copy " .. id[1] .. " " .. text, text, text and id[1] .. " " .. text)
    end
    local name = Usable(context.name)
    Add("Copy name", name, name and "name " .. name)
    for _, pair in ipairs(context.texts or {}) do
        local text = Usable(pair[2])
        Add("Copy " .. pair[1], text, text and pair[1] .. " (" .. text .. ")")
    end
    Add("Copy row", RowText(context.rowParts), "row")
    return choices
end

-- What Ctrl+C and Shift+click copy from a row: its first choice.
function RB.MainCopy(context)
    return RB.CopyChoices(context)[1]
end

local GRID_ID_LABELS = { item = "item id", creature = "creature id", set = "set id", model = "model fdid", mount = "mount id" }

-- A browse row's copy menu: its id (a set's own id), a mount's spell, its display, its name.
function RB.GridRowCopy(entry, d)
    local id = d and RB.PrimaryId(d) or entry.id
    local name = entry.name or d and d.name
    return { title = name, name = name, rowParts = { id, name }, ids = {
        { GRID_ID_LABELS[entry.kind] or "id", id }, { "spell id", d and d.spellId }, { "display", d and d.displayId } } }
end

-- A Build queue row's copy menu: the new entry, the source's id, the display it writes.
function RB.QueueRowCopy(item)
    if not item then
        return nil
    end
    local source = item.d and RB.PrimaryId(item.d)
    return { title = item.name, name = item.name, rowParts = { item.entry, item.name }, ids = {
        { "entry", item.entry }, { "source id", source }, { "display", item.row and item.row.display } } }
end
