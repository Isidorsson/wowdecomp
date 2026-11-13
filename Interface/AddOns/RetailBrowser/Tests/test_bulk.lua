local h = require("harness")
local RB = RetailBrowser

-- Runs fn with RB.CheckedRows giving n checked items of one .additem line each, a clock and a record of what is sent.
local function WithAdds(n, fn)
    local saved = { RB.CheckedRows, RB.CommandsFor, RB.SendCommand, RB.Print, _G.GetTime }
    local clock = { now = 100 }
    local sent, printed = {}, {}
    local rows = {}
    for i = 1, n do
        rows[i] = { kind = "item", id = i, d = { kind = "item", id = i } }
    end
    RB.CheckedRows = function() return rows end
    RB.CommandsFor = function(d) return { addItem = { ".additem " .. d.id } } end
    RB.SendCommand = function(line) sent[#sent + 1] = line end
    RB.Print = function(line) printed[#printed + 1] = line end
    _G.GetTime = function() return clock.now end
    local ok, err = pcall(fn, clock, sent, printed)
    if RB.BulkAdding() then
        RB.BulkAdd()
    end
    RB.addConfirmAt = nil
    RB.CheckedRows, RB.CommandsFor, RB.SendCommand, RB.Print, _G.GetTime = saved[1], saved[2], saved[3], saved[4], saved[5]
    if not ok then error(err, 0) end
end

h.describe("Bulk add", function()
    h.it("a few lines start at once and go out one per step", function()
        WithAdds(3, function(clock, sent)
            RB.BulkAdd()
            h.assertTrue(RB.BulkAdding(), "adding")
            RB.StepBulkAdd(clock.now)
            h.assertEq(sent, { ".additem 1" })
            RB.StepBulkAdd(clock.now + RB.ADD_EVERY / 2)
            h.assertEq(#sent, 1, "throttled")
            RB.StepBulkAdd(clock.now + RB.ADD_EVERY)
            RB.StepBulkAdd(clock.now + 2 * RB.ADD_EVERY)
            h.assertEq(sent, { ".additem 1", ".additem 2", ".additem 3" })
            h.assertTrue(not RB.BulkAdding(), "done after the last line")
        end)
    end)

    h.it("a large batch asks for a second press first", function()
        WithAdds(RB.ADD_CONFIRM_ABOVE + 2, function(clock, sent, printed)
            RB.BulkAdd()
            h.assertTrue(not RB.BulkAdding(), "waits for the second press")
            h.assertEq(#sent, 0)
            h.assertTrue(printed[1]:find("press Add again", 1, true) ~= nil, printed[1])
            clock.now = clock.now + 1
            RB.BulkAdd()
            h.assertTrue(RB.BulkAdding(), "the second press starts it")
        end)
    end)

    h.it("a second press after the confirm window asks again", function()
        WithAdds(RB.ADD_CONFIRM_ABOVE + 2, function(clock)
            RB.BulkAdd()
            clock.now = clock.now + RB.ADD_CONFIRM_SECONDS + 1
            RB.BulkAdd()
            h.assertTrue(not RB.BulkAdding(), "asks again")
        end)
    end)

    h.it("pressing Add while adding stops it", function()
        WithAdds(3, function(clock, sent, printed)
            RB.BulkAdd()
            RB.StepBulkAdd(clock.now)
            RB.BulkAdd()
            h.assertTrue(not RB.BulkAdding(), "stopped")
            RB.StepBulkAdd(clock.now + 10)
            h.assertEq(#sent, 1)
            h.assertTrue(printed[#printed]:find("stopped adding: 1 of 3", 1, true) ~= nil, printed[#printed])
        end)
    end)

    h.it("nothing checked sends nothing", function()
        WithAdds(0, function()
            RB.BulkAdd()
            h.assertTrue(not RB.BulkAdding())
        end)
    end)
end)

h.describe("Footer texts", function()
    h.it("the checked count, or nothing", function()
        h.assertEq(RB.CheckedText(0), "")
        h.assertEq(RB.CheckedText(3), "3 checked")
    end)
end)
