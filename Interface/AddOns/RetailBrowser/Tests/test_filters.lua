local h = require("harness")
local RB = RetailBrowser
local FM = RB.FilterModel
local Layout = RB.Layout

h.describe("Range filter text", function()
    local function Range(text) return { FM.ParseRange(text) } end

    h.it("an open-ended range either way", function()
        h.assertEq(Range("200-"), { 200, nil, true })
        h.assertEq(Range("-300"), { nil, 300, true })
    end)

    h.it("a closed range, spaces allowed", function()
        h.assertEq(Range("100-200"), { 100, 200, true })
        h.assertEq(Range(" 100 - 200 "), { 100, 200, true })
    end)

    h.it("comparisons: >= and <= keep the bound, > and < step past it", function()
        h.assertEq(Range(">=5"), { 5, nil, true })
        h.assertEq(Range(">5"), { 6, nil, true })
        h.assertEq(Range("<=5"), { nil, 5, true })
        h.assertEq(Range("<5"), { nil, 4, true })
    end)

    h.it("a single number, with or without =, is exact", function()
        h.assertEq(Range("=5"), { 5, 5, true })
        h.assertEq(Range("5"), { 5, 5, true })
    end)

    h.it("< 0 stops at 0", function()
        h.assertEq(Range("<0"), { nil, 0, true })
    end)

    h.it("empty is no filter, junk is not a range", function()
        h.assertEq(Range(""), { nil, nil, true })
        h.assertEq(Range("abc"), { nil, nil, false })
        h.assertEq(Range("5-x"), { nil, nil, false })
    end)
end)

h.describe("Exact filter text", function()
    h.it("a number, with or without =", function()
        h.assertEq({ FM.ParseExact("=30606") }, { 30606, true })
        h.assertEq({ FM.ParseExact(" 12 ") }, { 12, true })
    end)

    h.it("empty is no filter, junk is invalid", function()
        h.assertEq({ FM.ParseExact("") }, { nil, true })
        h.assertEq({ FM.ParseExact("x") }, { nil, false })
    end)
end)

h.describe("Chip text", function()
    h.it("search text reads as contains", function()
        h.assertEq(FM.ChipText("Name", "search", "storm"), "Name ~ storm")
    end)

    h.it("a picked choice reads as equals", function()
        h.assertEq(FM.ChipText("Slot", "choice", "Chest"), "Slot = Chest")
    end)

    h.it("a range or exact cell shows its text after the label", function()
        h.assertEq(FM.ChipText("iLvl", "range", "200-"), "iLvl 200-")
        h.assertEq(FM.ChipText("Display", "exact", "=5"), "Display =5")
    end)

    h.it("a column without a label still makes a chip", function()
        h.assertEq(FM.ChipText(nil, "choice", "Elite"), " = Elite")
    end)
end)

h.describe("Sort choices", function()
    local columns = {
        { key = "check" },
        { key = "name", label = "Name", sort = 0 },
        { key = "class", label = "Class" },
        { key = "id", label = "Item id", sort = 1 },
    }

    h.it("two choices per sortable column, ascending first", function()
        local choices = FM.SortChoices(columns)
        h.assertEq(#choices, 4)
        h.assertEq(choices[1], { "name:asc", "Name, ascending" })
        h.assertEq(choices[4], { "id:desc", "Item id, descending" })
    end)

    h.it("a choice becomes the search's sort, nil the default order", function()
        h.assertEq(FM.SortFor(columns, "id:desc"), { key = "id", code = 1, descending = true })
        h.assertEq(FM.SortFor(columns, "name:asc"), { key = "name", code = 0, descending = false })
        h.assertEq(FM.SortFor(columns, nil), nil)
        h.assertEq(FM.SortFor(columns, "class:asc"), nil)
    end)

    h.it("the sort's choice value and label round-trip", function()
        local sort = FM.SortFor(columns, "id:desc")
        h.assertEq(FM.SortValue(sort), "id:desc")
        h.assertEq(FM.SortText(columns, sort), "Item id, descending")
        h.assertEq(FM.SortValue(nil), nil)
        h.assertEq(FM.SortText(columns, nil), "Default order")
    end)

    h.it("the saved lists sort by row field names", function()
        local saved = { { key = "name", label = "Name", sort = "name" }, { key = "kind", label = "Kind", sort = "kind" } }
        h.assertEq(FM.SortFor(saved, "kind:asc"), { key = "kind", code = "kind", descending = false })
    end)
end)

h.describe("The search's sort", function()
    local byName = { key = "name", code = 0, descending = false }

    h.it("no text and no sort lists the newest ids first", function()
        h.assertEq(FM.SearchSort(nil, ""), { key = "id", code = RB.SORT.id, descending = true })
        h.assertEq(FM.SearchSort(nil, "   "), { key = "id", code = RB.SORT.id, descending = true })
    end)

    h.it("text without a sort keeps the text ranking", function()
        h.assertEq(FM.SearchSort(nil, "storm"), nil)
    end)

    h.it("a chosen sort wins, with or without text", function()
        h.assertEq(FM.SearchSort(byName, ""), byName)
        h.assertEq(FM.SearchSort(byName, "storm"), byName)
    end)

    h.it("only the implicit order is the newest first", function()
        h.assertEq(FM.IsNewestFirst(nil, ""), true)
        h.assertEq(FM.IsNewestFirst(nil, "storm"), false)
        h.assertEq(FM.IsNewestFirst(byName, ""), false)
    end)
end)

h.describe("Filter cells flow", function()
    h.it("fills a row left to right, then wraps", function()
        local flow = Layout.FlowCells({ 100, 100, 100 }, 250, 10)
        h.assertEq(flow.rows, 2)
        h.assertEq(flow.places[1], { x = 0, row = 1 })
        h.assertEq(flow.places[2], { x = 110, row = 1 })
        h.assertEq(flow.places[3], { x = 0, row = 2 })
    end)

    h.it("the gap only goes between cells", function()
        local flow = Layout.FlowCells({ 100, 100 }, 210, 10)
        h.assertEq(flow.rows, 1)
    end)

    h.it("a cell wider than the row gets a row of its own", function()
        local flow = Layout.FlowCells({ 300, 50 }, 200, 10)
        h.assertEq(flow.places[1], { x = 0, row = 1 })
        h.assertEq(flow.places[2], { x = 0, row = 2 })
    end)

    h.it("no cells is no rows", function()
        h.assertEq(Layout.FlowCells({}, 200, 10), { places = {}, rows = 0 })
    end)
end)
