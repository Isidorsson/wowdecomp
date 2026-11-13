-- What the checked rows (of any page) can do: copy their ids, rows (TSV) or CSV, copy their GM commands, send their
-- .additem lines, wear them on the preview, favourite them. The footer (Bulk.lua), the keys (Keys.lua) and the More
-- menu call these. Tests/ load this file with stubs for the checked rows and the clock.

local RB = RetailBrowser

-- The .additem lines go out a few a second (a burst trips the server's chat flood guard); a large batch needs a
-- second press within the confirm window, and Add again stops them.
RB.ADD_EVERY = 0.25
RB.ADD_CONFIRM_ABOVE = 10
RB.ADD_CONFIRM_SECONDS = 5

function RB.CheckedText(count)
    return count > 0 and (count .. " checked") or ""
end

-- The details of each checked row (fetched for rows of other pages too).
local function CheckedDetails()
    local list = {}
    for _, row in ipairs(RB.CheckedRows()) do
        local d = row.d or RB.DetailsOf(row.kind, row.id)
        if d then
            list[#list + 1] = { row = row, d = d }
        end
    end
    return list
end

function RB.BulkCopyIds()
    local ids = {}
    for _, entry in ipairs(CheckedDetails()) do
        ids[#ids + 1] = RB.PrimaryId(entry.d)
    end
    RB.Copy(table.concat(ids, ", "), #ids .. " ids: " .. table.concat(ids, ", "))
end

-- The checked rows as text in the shown list's columns, with a header line.
local function CheckedRowsText(separator)
    local rows = RB.CheckedRows()
    for _, row in ipairs(rows) do
        row.d = row.d or RB.DetailsOf(row.kind, row.id)
    end
    return RB.RowsText(RB.ColumnsNow(), rows, separator)
end

function RB.BulkCopyRows()
    local lines = CheckedRowsText("\t")
    RB.Copy(table.concat(lines, "\n"), (#lines - 1) .. " rows")
end

function RB.BulkCsv()
    local lines = CheckedRowsText(",")
    RB.Copy(table.concat(lines, "\n"), "CSV of " .. (#lines - 1) .. " rows")
end

function RB.BulkGm()
    local lines = {}
    for _, entry in ipairs(CheckedDetails()) do
        local text = RB.GmCommandText(entry.d)
        if text ~= "" then lines[#lines + 1] = text end
    end
    RB.Copy(table.concat(lines, "\n"), #lines .. " GM commands")
end

local adding
local adder = CreateFrame("Frame")
adder:Hide()

function RB.BulkAdding()
    return adding ~= nil
end

local function StopAdding()
    adding = nil
    adder:Hide()
end

-- Sends the next .additem line once it is due.
function RB.StepBulkAdd(now)
    if not adding or now < adding.at then
        return
    end
    RB.SendCommand(adding.lines[adding.next])
    adding.next, adding.at = adding.next + 1, now + RB.ADD_EVERY
    if adding.next > #adding.lines then
        RB.Print(string.format("added: %d .additem lines sent.", #adding.lines))
        StopAdding()
    end
end
adder:SetScript("OnUpdate", function() RB.StepBulkAdd(GetTime()) end)

local function AddCommands()
    local commands = {}
    for _, entry in ipairs(CheckedDetails()) do
        for _, command in ipairs(RB.CommandsFor(entry.d).addItem) do
            commands[#commands + 1] = command
        end
    end
    return commands
end

local function Confirmed(count)
    if count <= RB.ADD_CONFIRM_ABOVE or (RB.addConfirmAt and GetTime() - RB.addConfirmAt < RB.ADD_CONFIRM_SECONDS) then
        return true
    end
    RB.addConfirmAt = GetTime()
    RB.Print(string.format("this sends %d .additem lines (about %d s): press Add again within %d s to go ahead.", count,
        math.ceil(count * RB.ADD_EVERY), RB.ADD_CONFIRM_SECONDS))
    return false
end

-- Sends every .additem line of the checked items and sets; many lines ask for a second press first.
function RB.BulkAdd()
    if adding then
        RB.Print(string.format("stopped adding: %d of %d .additem lines sent.", adding.next - 1, #adding.lines))
        StopAdding()
        return
    end
    local commands = AddCommands()
    if #commands == 0 or not Confirmed(#commands) then
        return
    end
    RB.addConfirmAt = nil
    adding = { lines = commands, next = 1, at = 0 }
    adder:Show()
    if #commands > RB.ADD_CONFIRM_ABOVE then
        RB.Print(string.format("adding %d items, %d a second; press Add again to stop.", #commands, 1 / RB.ADD_EVERY))
    end
end

function RB.BulkTryOn()
    local list = {}
    for _, entry in ipairs(CheckedDetails()) do
        list[#list + 1] = entry.d
    end
    RB.TryOnAll(list)
end

function RB.BulkFavourite()
    local list = CheckedDetails()
    local all = #list > 0
    for _, entry in ipairs(list) do
        all = all and RB.IsFavourite(entry.d.kind, entry.d.id)
    end
    for _, entry in ipairs(list) do
        RB.SetFavourite(entry.d.kind, entry.d.id, entry.d.name, not all)
    end
    RB.Print((all and "removed " or "added ") .. #list .. (all and " favourites" or " to favourites"))
    RB.AfterFavouriteChange()
end
