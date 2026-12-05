-- The filter text and sort rules behind the Filters panel, pure so Tests/ can run them: a range cell's text (200-,
-- -300, 100-200, >=5, >5, <=5, <5, =5 or 5), an exact cell's number, a chip's label, and the sort menu's choices
-- (each sortable column ascending and descending; a value is "key:asc" or "key:desc"), and the sort a search sends.

local RB = RetailBrowser

local FilterModel = {}
RB.FilterModel = FilterModel

local DEFAULT_ORDER = "Default order"

function FilterModel.Trim(text)
    return (text or ""):match("^%s*(.-)%s*$")
end
local Trim = FilterModel.Trim

-- min, max of a range text; ok is false for text that is not a range.
function FilterModel.ParseRange(text)
    text = Trim(text)
    if text == "" then
        return nil, nil, true
    end
    local a, b = text:match("^(%d+)%s*%-%s*(%d+)$")
    if a then return tonumber(a), tonumber(b), true end
    a = text:match("^(%d+)%s*%-$") or text:match("^>=%s*(%d+)$")
    if a then return tonumber(a), nil, true end
    a = text:match("^%-%s*(%d+)$") or text:match("^<=%s*(%d+)$")
    if a then return nil, tonumber(a), true end
    a = text:match("^>%s*(%d+)$")
    if a then return tonumber(a) + 1, nil, true end
    a = text:match("^<%s*(%d+)$")
    if a then return nil, math.max(0, tonumber(a) - 1), true end
    a = text:match("^=?%s*(%d+)$")
    if a then return tonumber(a), tonumber(a), true end
    return nil, nil, false
end

-- The number of an exact cell; ok is false for text that is not one.
function FilterModel.ParseExact(text)
    text = Trim(text)
    local value = tonumber(text:match("^=?%s*(%d+)$"))
    return value, text == "" or value ~= nil
end

-- "Name ~ storm" (search), "Slot = Chest" (choice), "iLvl 200-" (a range or exact cell's text).
function FilterModel.ChipText(label, filterType, value)
    local joint = filterType == "search" and " ~ " or filterType == "choice" and " = " or " "
    return (label or "") .. joint .. value
end

local DIRECTIONS = { { "asc", "ascending" }, { "desc", "descending" } }

function FilterModel.SortChoices(columns)
    local choices = {}
    for _, column in ipairs(columns) do
        if column.sort ~= nil then
            for _, direction in ipairs(DIRECTIONS) do
                choices[#choices + 1] = { column.key .. ":" .. direction[1], (column.label or column.key) .. ", " .. direction[2] }
            end
        end
    end
    return choices
end

local function SortColumn(columns, key)
    for _, column in ipairs(columns) do
        if column.key == key and column.sort ~= nil then
            return column
        end
    end
end

-- The search's sort for a menu value: { key, code (the RetailSearch column, or a row field for the saved lists),
-- descending }; nil for the default order or a column that does not sort.
function FilterModel.SortFor(columns, value)
    local key, direction = (value or ""):match("^(.-):(%a+)$")
    local column = key and SortColumn(columns, key)
    if not column then
        return nil
    end
    return { key = key, code = column.sort, descending = direction == "desc" }
end

function FilterModel.SortValue(sort)
    return sort and (sort.key .. ":" .. (sort.descending and "desc" or "asc")) or nil
end

function FilterModel.SortText(columns, sort)
    local value = FilterModel.SortValue(sort)
    for _, choice in ipairs(FilterModel.SortChoices(columns)) do
        if choice[1] == value then
            return choice[2]
        end
    end
    return DEFAULT_ORDER
end

-- The sort a search sends: the chosen one; without one, the newest ids first while there is no text (what the browser
-- opens on), else the text ranking (nil).
function FilterModel.SearchSort(sort, text)
    if sort then
        return sort
    end
    if Trim(text) == "" then
        return { key = "id", code = RB.SORT.id, descending = true }
    end
    return nil
end

-- True when the list shows the implicit newest-first order, not one the user chose.
function FilterModel.IsNewestFirst(sort, text)
    return sort == nil and Trim(text) == ""
end

FilterModel.DEFAULT_ORDER = DEFAULT_ORDER
