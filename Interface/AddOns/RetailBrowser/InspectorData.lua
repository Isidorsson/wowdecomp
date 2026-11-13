-- What the inspector's tabs hold, as plain tables built from a RetailDetails table without touching a frame (Tests/
-- runs it): the tabs each dataset shows, their labels, the 3-column rows of the pick tab (Displays, Appearances or
-- Pieces) and of Used by with Retail / Stock 3.3.5 source tags, and the Raw tab's fields. DrawerTabs.lua draws them.

local RB = RetailBrowser
local T = RB.THEME

-- Favourites and History rows open their own kind, so the tabs follow the shown entry's kind, not the dataset.
local TABS = {
    item = { "overview", "displays", "usedby", "raw" },
    set = { "overview", "displays", "raw" },
    creature = { "overview", "displays", "raw" },
    mount = { "overview", "displays", "raw" },
    model = { "overview", "usedby", "raw" },
}

-- The grid key that opens each tab (Tab stays with the search box).
RB.INSPECTOR_TAB_KEYS = { overview = "O", displays = "D", usedby = "U", raw = "R" }

function RB.InspectorTabsFor(kind)
    return TABS[kind] or { "overview" }
end

local LABELS = { overview = "Overview", usedby = "Used by", raw = "Raw" }
local PICK_LABELS = { item = "Appearances", set = "Pieces" }
local SHORT_LABELS = { Appearances = "Looks", Displays = "Disp." }

function RB.InspectorTabLabel(key, kind)
    if key == "displays" then
        return PICK_LABELS[kind] or "Displays"
    end
    return LABELS[key]
end

function RB.InspectorTabShort(key, kind)
    return SHORT_LABELS[RB.InspectorTabLabel(key, kind) or ""]
end

-- Where a row's look comes from, as the list tabs tag it: the tag's text and colour.
local TAGS = { served = "Retail", ["3.3.5"] = "Stock 3.3.5", custom = "Custom" }

function RB.SourceTag(custom, displayId, itemDisplay)
    local badge = RB.BadgeOf(custom, displayId, itemDisplay)
    return TAGS[badge], T.badge[badge]
end

local function Tag(custom, displayId, itemDisplay)
    local text, color = RB.SourceTag(custom, displayId, itemDisplay)
    return RB.Colored(text, color)
end

-- ItemShapes.lua's ChoiceText gives nil for a value the list lacks.
local function Choice(list, value)
    return RB.ChoiceText(list, value) or ""
end

local function Look(e)
    local race = e.extraId and e.extraId > 0 and (Choice(RB.RACES, e.race) .. (e.sex == 1 and " F" or " M")) or "plain model"
    return string.format("%s, %g%%", race, (e.probability or 0) * 100)
end

local PICK_COLUMNS = {
    creature = { { "Display", 70, "RIGHT" }, { "Look" }, { "Source", 80 } },
    item = { { "Display", 70, "RIGHT" }, { "Appearance" }, { "Source", 80 } },
    set = { { "Item", 70, "RIGHT" }, { "Name" }, { "Source", 80 } },
}

local function PickCells(kind, e)
    if kind == "item" then
        return { e.displayId, "Appearance " .. (e.appearanceId or 0), Tag(e.custom, e.displayId, true) }
    elseif kind == "set" then
        local slot = Choice(RB.INVENTORY_TYPES, e.inventoryType)
        return { e.itemId, (e.name or "") .. (slot ~= "" and (", " .. slot) or ""), Tag(e.custom, e.displayId, true) }
    end
    return { e.displayId, Look(e), Tag(e.custom, e.displayId, false) }
end

-- What a right-click (or Ctrl+C, the first id) copies from a pick row: RB.CopyChoices reads ids, name and rowParts.
local function UserIdLabel(kind)
    return (kind == "model" and "model fdid") or kind .. " id"
end

local function PickCopy(kind, e)
    if e.kind then
        return { title = e.name, ids = { { UserIdLabel(e.kind), e.id }, { "display", e.displayId } }, name = e.name,
            rowParts = { e.id, e.name } }
    elseif kind == "item" then
        return { title = "Display " .. (e.displayId or 0), rowParts = { e.displayId, e.appearanceId }, ids = {
            { "display", e.displayId }, { "appearance", e.appearanceId }, { "modified appearance", e.modifiedAppearanceId },
            { "model fdid", e.models and e.models[1] } } }
    elseif kind == "set" then
        return { title = e.name, name = e.name, rowParts = { e.itemId, e.name }, ids = {
            { "item id", e.itemId }, { "display", e.displayId }, { "modified appearance", e.modifiedAppearanceId } } }
    end
    return { title = "Display " .. (e.displayId or 0), rowParts = { e.displayId, e.modelFdid }, ids = {
        { "display", e.displayId }, { "model fdid", e.modelFdid }, { "NPC extra", e.extraId } } }
end

local function WithCells(entry, cells)
    entry.cells = cells
    return entry
end

-- The pick tab: every display (appearance, piece) of the entry; the picked one is focused and its first cell green.
-- Creatures and mounts share the display columns.
function RB.PickRows(d)
    local kind = d and PICK_COLUMNS[d.kind] and d.kind or "creature"
    local _, picked = RB.Picked(d)
    local entries = {}
    for i, e in ipairs(RB.PickList(d)) do
        local cells = PickCells(kind, e)
        if i == picked then
            cells[1] = RB.Colored(cells[1] or 0, T.picked)
        end
        entries[i] = WithCells(PickCopy(kind, e), cells)
    end
    return { columns = PICK_COLUMNS[kind], entries = entries, focused = #entries > 0 and picked or nil }
end

-- Used by: what uses a model (a click opens it).
local USED_COLUMNS = { { "Id", 70, "RIGHT" }, { "Name" }, { "Kind", 80 } }

function RB.UsedByRows(model)
    local entries = {}
    for i, user in ipairs(model and model.users or {}) do
        local entry = WithCells(PickCopy(nil, user), { user.id, user.name, Choice(RB.SAVED_KINDS, user.kind) })
        entry.open = { kind = user.kind, id = user.id }
        entries[i] = entry
    end
    return { columns = USED_COLUMNS, entries = entries }
end

-- The model fdid whose users Used by lists: a model's own, else the picked appearance's or display's model.
function RB.UsedByFdid(d)
    if not d then
        return nil
    elseif d.kind == "model" then
        return d.fdid
    end
    local picked = RB.Picked(d)
    if d.kind == "item" then
        return picked and picked.models and picked.models[1]
    end
    return picked and picked.modelFdid
end

-- A labelled value's copy menu (Raw rows, Overview facts): the value (named in the menu when short), then "label = value".
local NAMED_VALUE_MAX = 24

function RB.FieldCopy(label, value)
    local text = value ~= nil and tostring(value) or ""
    local copy = { title = label, texts = { { "field = value", text ~= "" and (label .. " = " .. text) or "" } } }
    if #text <= NAMED_VALUE_MAX then
        copy.ids = { { "value", text } }
    else
        table.insert(copy.texts, 1, { "value", text })
    end
    return copy
end

-- Raw: every labelled field as a key and a value; a click copies the field's copy value.
function RB.FieldEntries(d)
    local entries = {}
    for _, field in ipairs(d and d.fields or {}) do
        local entry = WithCells(RB.FieldCopy(field.label, field.copy or field.value), { field.label, RB.Colored(field.value, T.mono) })
        entry.copy = field.copy or field.value
        entries[#entries + 1] = entry
    end
    return entries
end
