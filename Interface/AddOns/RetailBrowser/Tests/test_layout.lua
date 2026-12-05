local h = require("harness")
local Layout = RetailBrowser.Layout

h.describe("Bottom tabs", function()
    h.it("lists the datasets from RB.KINDS, then the saved lists and Build SQL", function()
        local keys, hotkeys = {}, {}
        for i, tab in ipairs(Layout.Tabs(RetailBrowser.KINDS)) do
            keys[i], hotkeys[i] = tab.key, tab.hotkey
        end
        h.assertEq(keys, { "creature", "item", "set", "model", "mount", "favourites", "history", "build" })
        h.assertEq(hotkeys, { "Ctrl+1", "Ctrl+2", "Ctrl+3", "Ctrl+4", "Ctrl+5", "F8", "F9", "B" })
    end)

    h.it("follows a dataset added to RB.KINDS", function()
        local tabs = Layout.Tabs({ { key = "a", label = "Alpha" } })
        h.assertEq(tabs[1], { key = "a", label = "Alpha", short = "Alp", hotkey = "Ctrl+1", kind = true })
        h.assertEq(#tabs, 4)
    end)

    h.it("marks the searched dataset, a saved list or the build page", function()
        h.assertEq(Layout.ActiveTab({ source = "search", kind = "item" }, "browse"), "item")
        h.assertEq(Layout.ActiveTab({ source = "history", kind = "item" }, "browse"), "history")
        h.assertEq(Layout.ActiveTab({ source = "favourites", kind = "item" }, "build"), "build")
    end)

    h.it("puts the count after the label", function()
        h.assertEq(Layout.TabText("Items", 340), "Items (340)")
        h.assertEq(Layout.TabText("Items", nil), "Items")
    end)

    -- label, count and short are text widths; a tab is text + 2 * padding, at least minWidth.
    local function Tabs(n, label, count, short)
        local tabs = {}
        for i = 1, n do
            tabs[i] = { label = label, count = count, short = short }
        end
        return tabs
    end

    h.it("keeps labels and counts when they fit", function()
        h.assertEq(Layout.FitBottomTabs(Tabs(8, 50, 30, 20), 1100, 18, 2, 64), { counts = true, short = false, fits = true })
    end)

    h.it("drops the counts before shortening the labels", function()
        h.assertEq(Layout.FitBottomTabs(Tabs(8, 60, 40, 20), 900, 18, 2, 64), { counts = false, short = false, fits = true })
    end)

    h.it("shortens the labels last, and says when even that overflows", function()
        h.assertEq(Layout.FitBottomTabs(Tabs(8, 80, 40, 20), 700, 18, 2, 64), { counts = false, short = true, fits = true })
        h.assertEq(Layout.FitBottomTabs(Tabs(8, 80, 40, 20), 300, 18, 2, 64), { counts = false, short = true, fits = false })
    end)

    h.it("counts a narrow tab at its minimum width", function()
        h.assertEq(Layout.BottomTabWidth(10, 18), 46)
        h.assertEq(Layout.BottomTabWidth(10, 18, 64), 64)
    end)
end)

h.describe("Inspector width", function()
    h.it("defaults to 560", function()
        h.assertEq(Layout.InspectorWidth(nil, 1280), 560)
    end)

    h.it("never goes below 420", function()
        h.assertEq(Layout.InspectorWidth(100, 1280), 420)
    end)

    h.it("leaves the grid its minimum", function()
        local width = Layout.InspectorWidth(5000, 1280)
        h.assertEq(1280 - Layout.ColumnsChrome() - width, Layout.MAIN_MIN)
    end)

    h.it("keeps 420 when even that crowds the grid", function()
        h.assertEq(Layout.InspectorWidth(560, 700), 420)
    end)

    h.it("fits 560 at the 1100 minimum window", function()
        h.assertEq(Layout.InspectorWidth(560, 1100), 560)
    end)

    h.it("steps by a fixed amount and clamps", function()
        h.assertEq(Layout.StepInspector(560, 1, 1280), 560 + Layout.INSPECTOR_STEP)
        h.assertEq(Layout.StepInspector(440, -1, 1280), 420)
    end)
end)

h.describe("Grid rows", function()
    h.it("takes whole rows of the height", function()
        h.assertEq(Layout.GridRows(200, 40, 16, 40), 10)
        h.assertEq(Layout.GridRows(215, 40, 16, 40), 10)
    end)

    h.it("fits whole 38 px icon rows", function()
        h.assertEq(Layout.GridRows(388, 8, 38, 28), 10)
        h.assertEq(Layout.GridRows(387, 8, 38, 28), 9)
    end)

    h.it("clamps to 1 and the pool size", function()
        h.assertEq(Layout.GridRows(10, 40, 16, 40), 1)
        h.assertEq(Layout.GridRows(5000, 40, 16, 40), 40)
    end)
end)

h.describe("Chips that fit", function()
    h.it("shows every chip that fits, in order", function()
        h.assertEq(Layout.FitChips({ 50, 60, 70 }, 200, 4), 3)
    end)

    h.it("stops at the first chip past the room", function()
        h.assertEq(Layout.FitChips({ 50, 60, 70 }, 120, 4), 2)
        h.assertEq(Layout.FitChips({ 50, 60, 70 }, 40, 4), 0)
    end)

    h.it("counts the gap after each chip", function()
        h.assertEq(Layout.FitChips({ 50, 50 }, 104, 4), 2)
        h.assertEq(Layout.FitChips({ 50, 50 }, 103, 4), 1)
    end)
end)

h.describe("Tabs on one row", function()
    -- About 6 px a character in the tab font, an 18 px count bubble.
    local function Tab(full, short, count)
        return { full = #full * 6, short = short and #short * 6 or nil, extra = count and 18 or 0 }
    end
    local OVERVIEW, RAW, USED = Tab("Overview"), Tab("Raw", nil, true), Tab("Used by", nil, true)
    local SETS = {
        creature = { OVERVIEW, Tab("Displays", "Disp.", true), RAW },
        item = { OVERVIEW, Tab("Appearances", "Looks", true), USED, RAW },
        set = { OVERVIEW, Tab("Pieces", nil, true), RAW },
        model = { OVERVIEW, USED, RAW },
        mount = { OVERVIEW, Tab("Displays", "Disp.", true), RAW },
    }
    local STRIP_AT_MIN = Layout.INSPECTOR_MIN - 20

    h.it("keeps full labels and padding when they fit", function()
        h.assertEq(Layout.FitTabs(SETS.set, 560, 2), { short = false, padding = 16, fits = true })
    end)

    h.it("every kind's tabs fit one row at the 420 px minimum", function()
        for kind, tabs in pairs(SETS) do
            h.assertTrue(Layout.FitTabs(tabs, STRIP_AT_MIN, 2).fits, kind)
        end
    end)

    h.it("keeps full labels for every kind at the 420 px minimum", function()
        for kind, tabs in pairs(SETS) do
            h.assertEq(Layout.FitTabs(tabs, STRIP_AT_MIN, 2).short, false, kind)
        end
    end)

    h.it("shortens labels before tightening the padding", function()
        local fit = Layout.FitTabs(SETS.item, 280, 2)
        h.assertEq(fit, { short = true, padding = 16, fits = true })
    end)

    h.it("tightens the padding when short labels are not enough", function()
        local fit = Layout.FitTabs(SETS.item, 240, 2)
        h.assertTrue(fit.short and fit.padding < 16 and fit.fits, tostring(fit.padding))
    end)

    h.it("says when nothing fits, at the tightest setting", function()
        h.assertEq(Layout.FitTabs(SETS.item, 100, 2), { short = true, padding = Layout.TAB_PADDINGS[#Layout.TAB_PADDINGS], fits = false })
    end)
end)

h.describe("SQL box width", function()
    h.it("wrap on: the visible width", function()
        h.assertEq(Layout.SqlBoxWidth(true, 400, 900, 24), 400)
    end)

    h.it("wrap off: the longest line plus padding", function()
        h.assertEq(Layout.SqlBoxWidth(false, 400, 900, 24), 924)
    end)

    h.it("wrap off never narrower than the visible width", function()
        h.assertEq(Layout.SqlBoxWidth(false, 400, 100, 24), 400)
    end)
end)

h.describe("Item preview framing", function()
    local HEAD, CHEST, LEGS, FEET, ONE_HAND, SHIELD, TWO_HAND, MAIN_HAND, OFF_HAND, HOLDABLE, FINGER, BACK =
        1, 5, 7, 8, 13, 14, 17, 21, 22, 23, 11, 16

    h.it("a slot's view is closer than the whole body", function()
        for _, slot in ipairs({ HEAD, CHEST, LEGS, FEET, MAIN_HAND, SHIELD }) do
            h.assertTrue(Layout.ItemView(slot).x > Layout.WHOLE_VIEW.x, "slot " .. slot)
        end
    end)

    h.it("the head is framed above the chest, the chest above the legs, the legs above the feet", function()
        h.assertTrue(Layout.ItemView(HEAD).z < Layout.ItemView(CHEST).z)
        h.assertTrue(Layout.ItemView(CHEST).z < Layout.ItemView(LEGS).z)
        h.assertTrue(Layout.ItemView(LEGS).z < Layout.ItemView(FEET).z)
    end)

    h.it("main-hand and one-hand weapons turn the right side toward you", function()
        h.assertTrue(Layout.ItemView(MAIN_HAND).facing > 0)
        h.assertEq(Layout.ItemView(ONE_HAND).facing, Layout.ItemView(MAIN_HAND).facing)
    end)

    h.it("off-hands, shields and held-in-off-hand items turn the left side toward you", function()
        for _, slot in ipairs({ OFF_HAND, SHIELD, HOLDABLE }) do
            h.assertTrue(Layout.ItemView(slot).facing < 0, "slot " .. slot)
        end
    end)

    h.it("a cloak is seen from behind", function()
        h.assertTrue(math.abs(Layout.ItemView(BACK).facing) > 3)
    end)

    h.it("two-handers show the whole body", function()
        h.assertEq(Layout.ItemView(TWO_HAND).x, Layout.WHOLE_VIEW.x)
    end)

    h.it("slots with no model, and unknown slots, show the whole body", function()
        h.assertEq(Layout.ItemView(FINGER), Layout.WHOLE_VIEW)
        h.assertEq(Layout.ItemView(nil), Layout.WHOLE_VIEW)
        h.assertEq(Layout.ItemView(99), Layout.WHOLE_VIEW)
    end)
end)

h.describe("Display preview scale", function()
    h.it("the default inspector box shows a humanoid at the measured scale", function()
        local scale = Layout.DisplayScale(262, 0, 1)
        h.assertTrue(scale > 0.55 and scale < 0.62, tostring(scale))
    end)

    h.it("a shorter box shrinks the model, a taller one never grows it past 1", function()
        h.assertTrue(Layout.DisplayScale(200, 0, 1) < Layout.DisplayScale(262, 0, 1))
        h.assertEq(Layout.DisplayScale(2000, 0, 1), 1)
    end)

    h.it("big creature types and big display scales shrink it further", function()
        h.assertTrue(Layout.DisplayScale(262, 4.5, 1) < Layout.DisplayScale(262, 0, 1))
        h.assertTrue(Layout.DisplayScale(262, 0, 2) < Layout.DisplayScale(262, 0, 1))
    end)

    h.it("a box with no height yet keeps the model's own size", function()
        h.assertEq(Layout.DisplayScale(0, 0, 1), 1)
    end)
end)

h.describe("Pager", function()
    h.it("the page's rows of the total, then the page of the pages", function()
        h.assertEq(RetailBrowser.PageText(1, 50, 340, 1, 7), "1-50 of 340, page 1 / 7")
        h.assertEq(RetailBrowser.PageText(301, 340, 340, 7, 7), "301-340 of 340, page 7 / 7")
    end)

    h.it("a single page leaves the page out", function()
        h.assertEq(RetailBrowser.PageText(1, 12, 12, 1, 1), "1-12 of 12")
    end)

    h.it("a single row is not a range", function()
        h.assertEq(RetailBrowser.PageText(1, 1, 1, 1, 1), "1 of 1")
        h.assertEq(RetailBrowser.PageText(51, 51, 51, 2, 2), "51 of 51, page 2 / 2")
    end)

    h.it("no rows says no matches", function()
        h.assertEq(RetailBrowser.PageText(0, 0, 0, 1, 0), "No matches")
    end)
end)

h.describe("Clear filters label", function()
    h.it("is plain while every chip shows", function()
        h.assertEq(Layout.ClearFiltersLabel(2, 2), "Clear filters")
    end)

    h.it("counts hidden filters, singular and plural", function()
        h.assertEq(Layout.ClearFiltersLabel(1, 0), "Clear 1 filter")
        h.assertEq(Layout.ClearFiltersLabel(3, 1), "Clear 3 filters")
    end)
end)

h.describe("Fact grid", function()
    h.it("two columns side by side, filled row by row", function()
        local grid = Layout.FactGrid(3, 410, 10, 150)
        h.assertEq(grid.columns, 2)
        h.assertEq(grid.width, 200)
        h.assertEq(grid.rows, 2)
        h.assertEq(grid.places, { { x = 0, row = 1 }, { x = 210, row = 1 }, { x = 0, row = 2 } })
    end)

    h.it("one column when two would be narrower than the minimum", function()
        local grid = Layout.FactGrid(3, 250, 10, 150)
        h.assertEq(grid.columns, 1)
        h.assertEq(grid.width, 250)
        h.assertEq(grid.rows, 3)
        h.assertEq(grid.places[3], { x = 0, row = 3 })
    end)

    h.it("no facts, no rows", function()
        h.assertEq(Layout.FactGrid(0, 400, 10, 150).rows, 0)
    end)
end)

h.describe("Row click", function()
    h.it("Shift+click checks a range, even on the checkbox", function()
        h.assertEq(Layout.RowClickAction("LeftButton", true, true, false), "range")
        h.assertEq(Layout.RowClickAction("LeftButton", false, true, false), "range")
    end)

    h.it("the checkbox and Ctrl+click toggle one row", function()
        h.assertEq(Layout.RowClickAction("LeftButton", true, false, false), "toggle")
        h.assertEq(Layout.RowClickAction("LeftButton", false, false, true), "toggle")
    end)

    h.it("right-click opens the row menu, on the checkbox and with modifiers too", function()
        h.assertEq(Layout.RowClickAction("RightButton", false, false, false), "menu")
        h.assertEq(Layout.RowClickAction("RightButton", true, false, false), "menu")
        h.assertEq(Layout.RowClickAction("RightButton", false, true, true), "menu")
    end)

    h.it("a plain click elsewhere on the row focuses it", function()
        h.assertEq(Layout.RowClickAction("LeftButton", false, false, false), "focus")
    end)
end)

h.describe("Row checkbox", function()
    h.it("the checkbox strip at the row's left edge checks; the rest of the row focuses", function()
        h.assertTrue(Layout.OnRowCheck(105, 100), "on the box")
        h.assertTrue(Layout.OnRowCheck(100 + Layout.ROW_CHECK_WIDTH - 1, 100), "inside the strip")
        h.assertTrue(not Layout.OnRowCheck(100 + Layout.ROW_CHECK_WIDTH, 100), "the icon is not the box")
    end)
end)

h.describe("Row under the cursor", function()
    -- Rows start 40 px below the grid's top at y = 500, 16 px each; the list is scrolled 10 rows; 20 rows show.
    local function At(y) return Layout.RowUnderCursor(500, y, 40, 16, 10, 20) end

    h.it("the first visible row is the scroll offset plus one", function()
        h.assertEq(At(459), 11)
    end)

    h.it("each row height down is the next row", function()
        h.assertEq(At(459 - 16), 12)
        h.assertEq(At(460 - 40), 13)
    end)

    h.it("above the rows or below the last visible one is clamped to the edge rows", function()
        h.assertEq(At(480), 11)
        h.assertEq(At(0), 30)
    end)

    h.it("38 px icon rows under a 4 px inset", function()
        h.assertEq(Layout.RowUnderCursor(500, 495, 4, 38, 0, 10), 1)
        h.assertEq(Layout.RowUnderCursor(500, 500 - 4 - 38, 4, 38, 0, 10), 2)
        h.assertEq(Layout.RowUnderCursor(500, 500 - 4 - 37, 4, 38, 0, 10), 1)
    end)
end)

h.describe("Model box", function()
    h.it("a wide box gets a model box of the shape at the box's height, centred by the caller", function()
        h.assertEq({ Layout.ModelBox(532, 262, Layout.PLAYER_ASPECT) }, { 262 * Layout.PLAYER_ASPECT, 262 })
        h.assertEq({ Layout.ModelBox(532, 262, Layout.DISPLAY_ASPECT) }, { 262, 262 })
    end)

    h.it("a box narrower than the shape keeps its width and gives up height", function()
        local w, hgt = Layout.ModelBox(100, 262, Layout.PLAYER_ASPECT)
        h.assertEq(w, 100)
        h.assertEq(hgt, 100 / Layout.PLAYER_ASPECT)
    end)

    h.it("every box gets the same shape, so the camera frames the body the same", function()
        local w1, h1 = Layout.ModelBox(900, 300, Layout.PLAYER_ASPECT)
        local w2, h2 = Layout.ModelBox(420, 500, Layout.PLAYER_ASPECT)
        h.assertTrue(math.abs(w1 / h1 - w2 / h2) < 1e-9)
    end)
end)

h.describe("Primary action width", function()
    h.it("fits the label and its key hint with padding", function()
        h.assertEq(Layout.ActionButtonWidth(130), 130 + 2 * Layout.ACTION_PADDING)
    end)

    h.it("a short label still gets a full-size button", function()
        h.assertEq(Layout.ActionButtonWidth(40), Layout.ACTION_MIN)
    end)

    h.it("a long label stops at the most a button may take", function()
        h.assertEq(Layout.ActionButtonWidth(400), Layout.ACTION_MAX)
    end)

    h.it("the widest primary still leaves Build SQL and More room in the narrowest inspector", function()
        h.assertTrue(Layout.ACTION_MAX + 110 + 80 + 2 * 4 <= Layout.INSPECTOR_MIN)
    end)
end)

h.describe("Keys when the mouse leaves", function()
    h.it("the grid and the Build page hand the keys back once the mouse is off the window", function()
        h.assertTrue(Layout.ReleasesKeys("grid", false, false), "grid")
        h.assertTrue(Layout.ReleasesKeys("build", false, false), "build")
    end)

    h.it("they keep them while the mouse is over the window", function()
        h.assertEq(Layout.ReleasesKeys("grid", true, false), false)
        h.assertEq(Layout.ReleasesKeys("build", true, false), false)
    end)

    h.it("nothing changes while a box is being typed in", function()
        h.assertEq(Layout.ReleasesKeys("build", false, true), false)
        h.assertEq(Layout.ReleasesKeys("search", false, true), false)
        h.assertEq(Layout.ReleasesKeys("filter", false, true), false)
    end)

    h.it("the game keeps what it has", function()
        h.assertEq(Layout.ReleasesKeys("game", false, false), false)
    end)
end)

h.describe("Key owner hint", function()
    local HINTS = { grid = 1, build = 1, game = 1, gameBuild = 1 }

    h.it("each owner shows its own hint", function()
        h.assertEq(Layout.KeyHint("grid", "browse", HINTS), "grid")
        h.assertEq(Layout.KeyHint("build", "build", HINTS), "build")
    end)

    h.it("the game's hint names the list on the browse page and the page on the Build page", function()
        h.assertEq(Layout.KeyHint("game", "browse", HINTS), "game")
        h.assertEq(Layout.KeyHint("game", "build", HINTS), "gameBuild")
    end)

    h.it("an owner with no hint falls back to the game's", function()
        h.assertEq(Layout.KeyHint("nobody", "browse", HINTS), "game")
        h.assertEq(Layout.KeyHint("nobody", "build", HINTS), "gameBuild")
    end)
end)

h.describe("Preview model gate", function()
    h.it("loads a display the prefetch has prepared", function()
        h.assertEq(Layout.ModelGate("ready", 0), "load")
    end)

    h.it("waits while the prefetch prepares it", function()
        h.assertEq(Layout.ModelGate("pending", 1), "wait")
    end)

    h.it("asks again for a display whose prefetch was replaced", function()
        h.assertEq(Layout.ModelGate("idle", 1), "request")
    end)

    h.it("loads anyway once it has waited too long", function()
        h.assertEq(Layout.ModelGate("pending", Layout.PREFETCH_WAIT_MAX), "load")
        h.assertEq(Layout.ModelGate("idle", Layout.PREFETCH_WAIT_MAX), "load")
    end)

    h.it("loads at once without a prefetch (an older client)", function()
        h.assertEq(Layout.ModelGate(nil, 0), "load")
    end)
end)
