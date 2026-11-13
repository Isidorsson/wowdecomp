local h = require("harness")
local RB = RetailBrowser

local function Printed(problem)
    local lines = {}
    _G.DEFAULT_CHAT_FRAME = { AddMessage = function(_, line) lines[#lines + 1] = line end }
    _G.RetailAssetsProblem = problem
    RB.ReportAssetProblem()
    _G.DEFAULT_CHAT_FRAME, _G.RetailAssetsProblem = nil, nil
    return lines
end

h.describe("asset problem at login", function()
    h.it("says nothing on a client without the function", function()
        h.assertEq(#Printed(nil), 0)
    end)

    h.it("says nothing when retail assets work", function()
        h.assertEq(#Printed(function() return nil end), 0)
    end)

    h.it("names the reason and the log when they do not", function()
        local lines = Printed(function() return ".build.info has no active wow build" end)
        h.assertEq(#lines, 1)
        h.assertTrue(lines[1]:find(".build.info has no active wow build", 1, true))
        h.assertTrue(lines[1]:find("Logs\\RetailAssets.log", 1, true))
    end)

    h.it("waits out the chat lines addons print at login, then reports once", function()
        local lines = {}
        _G.DEFAULT_CHAT_FRAME = { AddMessage = function(_, line) lines[#lines + 1] = line end }
        _G.RetailAssetsProblem = function() return "broken" end
        RB.ScheduleAssetReport()
        for _ = 1, RB.ASSET_REPORT_DELAY - 1 do
            RB.TickAssetReport(1)
        end
        h.assertEq(#lines, 0)
        RB.TickAssetReport(1)
        h.assertEq(#lines, 1)
        RB.TickAssetReport(1)
        h.assertEq(#lines, 1)
        _G.DEFAULT_CHAT_FRAME, _G.RetailAssetsProblem = nil, nil
    end)

    h.it("does not count a long first frame after a loading screen as the wait", function()
        local lines = {}
        _G.DEFAULT_CHAT_FRAME = { AddMessage = function(_, line) lines[#lines + 1] = line end }
        _G.RetailAssetsProblem = function() return "broken" end
        RB.ScheduleAssetReport()
        RB.TickAssetReport(RB.ASSET_REPORT_DELAY * 4)
        h.assertEq(#lines, 0)
        for _ = 1, RB.ASSET_REPORT_DELAY do
            RB.TickAssetReport(1)
        end
        h.assertEq(#lines, 1)
        _G.DEFAULT_CHAT_FRAME, _G.RetailAssetsProblem = nil, nil
    end)
end)
