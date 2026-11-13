-- The inspector's list tabs, each a scrolling List.lua table of 3 columns (InspectorData.lua builds the rows): the pick
-- tab (Displays, Appearances or Pieces; the picked one drives the preview and every action, with its Retail / Stock
-- 3.3.5 source tag), Used by (what uses the picked display's model, or a model's own users; click opens one) and Raw
-- (every field RetailDetails labels as key and value; click copies). On every row right-click opens its copy menu, and
-- Shift+click or Ctrl+C over it copies its main id (List.lua).

local RB = RetailBrowser

local displays = RB.CreateList("Displays", function(entry, index)
    if entry then
        RB.PickDisplay(index)
        RB.FocusGrid()
    end
end, "list_displays")

local PICK_HINTS = { item = "appearances", set = "pieces" }

RB.AddInspectorTab("displays", displays.panel, function(d)
    local rows = RB.PickRows(d)
    local hint = "Left/Right pick the " .. (PICK_HINTS[d and d.kind] or "display") .. "; right-click: copy menu, Ctrl+C copies the id"
    RB.ShowListEntries(displays, rows.columns, rows.entries, hint, rows.focused)
end, { count = function(d) return #RB.PickList(d) end })

local usedBy = RB.CreateList("UsedBy", function(entry)
    if entry then RB.OpenEntry(entry.open.kind, entry.open.id) end
end, "list_usedby")

local function UsedByTitle(fdid, model, listed)
    if not model then
        return "the picked display has no retail model"
    end
    local count = model.userCount or listed
    local more = count > listed and (" (" .. listed .. " listed)") or ""
    return string.format("model %d: %d users%s, click opens one, right-click copies", fdid, count, more)
end

RB.AddInspectorTab("usedby", usedBy.panel, function(d)
    local fdid = RB.UsedByFdid(d)
    local model = fdid and fdid > 0 and (d.kind == "model" and d or RB.DetailsOf("model", fdid)) or nil
    local rows = RB.UsedByRows(model)
    RB.ShowListEntries(usedBy, rows.columns, rows.entries, UsedByTitle(fdid, model, #rows.entries))
end, { count = function(d) return d and d.kind == "model" and (d.userCount or 0) or 0 end })

local raw = RB.CreateList("Raw", function(entry)
    if entry then RB.Copy(entry.copy, entry.cells[1] .. " (" .. entry.copy .. ")") end
end, "list_field")

RB.AddInspectorTab("raw", raw.panel, function(d)
    RB.ShowListEntries(raw, { { "Field", 150 }, { "Value" } }, RB.FieldEntries(d), "click copies a field, right-click: copy menu; Ctrl+Shift+C copies them all")
end, { count = function(d) return #(d and d.fields or {}) end })
