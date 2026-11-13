local h = require("harness")
local mock = require("mock_wow")
local RB = RetailBrowser
local THEME = RB.THEME

-- Groups hold colours by key (quality[3], rank[1], badge.served) rather than being colours themselves.
local GROUPS = { quality = true, rank = true, badge = true }

-- Tokens the redesign's later steps read (dialog chrome, bottom tabs, chips, source tags, segments, raw text).
local NEW_TOKENS = { "accent", "section", "pending", "confirm", "confirmBorder", "confirmText",
    "tabActive", "tabInactive", "chip", "segmentOn", "mono" }

-- The native palette (classic dialog, mockup board A), as RB.Hex renders it.
local NATIVE = {
    panel = "0d0b08", well = "080706", band = "18130c", border = "4d3e22", borderDim = "2e271b",
    title = "ffd100", accent = "ffd100", section = "ffd100", text = "ffffff", label = "9d9d9d", value = "c8c8c8",
    selected = "1f3159", input = "000000", inputBorder = "5d5d5d", inputFocus = "ffd100",
    chip = "262014", tabActive = "ffffff", tabInactive = "ffd100",
}

-- Colour literals with an alpha below 1 ("{ r, g, b, 0.3 }") in a file, as "file:line" strings.
local function FadedLiterals(file)
    local found, n = {}, 0
    for line in io.lines(file) do
        n = n + 1
        if line:match("{[^{}]*,[^{}]*,[^{}]*,%s*0?%.%d+%s*}") then
            found[#found + 1] = file .. ":" .. n
        end
    end
    return found
end

local function IsColour(value)
    if type(value) ~= "table" or (#value ~= 3 and #value ~= 4) then
        return false
    end
    local count = 0
    for _ in pairs(value) do count = count + 1 end
    if count ~= #value then
        return false
    end
    for _, channel in ipairs(value) do
        if type(channel) ~= "number" or channel < 0 or channel > 1 then
            return false
        end
    end
    return true
end

local function TocFiles()
    local files = {}
    for line in io.lines("RetailBrowser.toc") do
        if line:match("%.lua%s*$") then
            files[#files + 1] = line:match("^%s*(.-)%s*$")
        end
    end
    return files
end

-- Every "T.key" / "THEME.key" (and "THEME.group.sub") the addon reads, as { token, sub, where }.
local function ThemeReads(files)
    local reads = {}
    for _, file in ipairs(files) do
        local n = 0
        for line in io.lines(file) do
            n = n + 1
            for token, sub in line:gmatch("%f[%w_]T%.([%a_][%w_]*)%.?([%a_]?[%w_]*)") do
                reads[#reads + 1] = { token = token, sub = sub, where = file .. ":" .. n }
            end
            for token, sub in line:gmatch("%f[%w_]THEME%.([%a_][%w_]*)%.?([%a_]?[%w_]*)") do
                reads[#reads + 1] = { token = token, sub = sub, where = file .. ":" .. n }
            end
        end
    end
    return reads
end

-- The reads the theme cannot satisfy with a valid colour, as "where: token" strings.
local function BadReads(theme, reads)
    local bad = {}
    for _, read in ipairs(reads) do
        local value = theme[read.token]
        local ok
        if GROUPS[read.token] then
            ok = type(value) == "table" and (read.sub == "" or IsColour(value[read.sub]))
        else
            ok = IsColour(value)
        end
        if not ok then
            bad[#bad + 1] = read.where .. ": " .. read.token .. (read.sub ~= "" and "." .. read.sub or "")
        end
    end
    return bad
end

local function Without(theme, key)
    local copy = {}
    for k, v in pairs(theme) do copy[k] = v end
    copy[key] = nil
    return copy
end

h.describe("Theme helpers", function()
    h.it("Hex rounds each channel to two hex digits", function()
        h.assertEq(RB.Hex({ 1, 0.5, 0 }), "|cffff8000")
        h.assertEq(RB.Hex({ 0, 0, 0, 0.3 }), "|cff000000")
    end)

    h.it("Colored wraps text in the colour and a reset", function()
        h.assertEq(RB.Colored("Hi", { 1, 1, 1 }), "|cffffffffHi|r")
        h.assertEq(RB.Colored(42, { 0, 0, 1 }), "|cff0000ff42|r")
    end)

    local setters = {
        { "SetColor", "SetTextColor" }, { "SetVertex", "SetVertexColor" },
        { "SetBorder", "SetBackdropBorderColor" }, { "SetBack", "SetBackdropColor" },
    }
    for _, pair in ipairs(setters) do
        local helper, method = pair[1], pair[2]
        h.it(helper .. " passes rgb and defaults alpha to 1", function()
            local region = mock.recorder()
            RB[helper](region, { 0.1, 0.2, 0.3 })
            h.assertEq(region.calls[method], { 0.1, 0.2, 0.3, 1 })
        end)
        h.it(helper .. " keeps an explicit alpha", function()
            local region = mock.recorder()
            RB[helper](region, { 0.1, 0.2, 0.3, 0.4 })
            h.assertEq(region.calls[method], { 0.1, 0.2, 0.3, 0.4 })
        end)
    end
end)

h.describe("Theme tokens", function()
    local reads = ThemeReads(TocFiles())

    h.it("the addon reads theme tokens (scan sanity)", function()
        h.assertTrue(#reads > 50, "found " .. #reads .. " reads")
    end)

    h.it("every token the addon reads is a valid colour", function()
        h.assertEq(BadReads(THEME, reads), {})
    end)

    h.it("every token is read by the addon", function()
        local read = {}
        for _, r in ipairs(reads) do read[r.token] = true end
        local unread = {}
        for key in pairs(THEME) do
            if not read[key] then unread[#unread + 1] = key end
        end
        table.sort(unread)
        h.assertEq(unread, {})
    end)

    h.it("a missing token is reported", function()
        h.assertTrue(#BadReads(Without(THEME, "label"), reads) > 0)
        h.assertTrue(#BadReads(Without(THEME, "badge"), reads) > 0)
    end)

    h.it("every non-group token is a colour and every group entry is one", function()
        for key, value in pairs(THEME) do
            if GROUPS[key] then
                for sub, colour in pairs(value) do
                    h.assertTrue(IsColour(colour), key .. "." .. tostring(sub))
                end
            else
                h.assertTrue(IsColour(value), key)
            end
        end
    end)

    h.it("has the tokens the redesign uses", function()
        for _, key in ipairs(NEW_TOKENS) do
            h.assertTrue(IsColour(THEME[key]), key)
        end
    end)
end)

h.describe("Opaque window", function()
    h.it("every theme colour is opaque", function()
        for key, value in pairs(THEME) do
            local colours = GROUPS[key] and value or { value }
            for sub, colour in pairs(colours) do
                local alpha = colour[4]
                h.assertTrue(alpha == nil or alpha == 1, key .. (GROUPS[key] and "." .. tostring(sub) or "") .. " alpha")
            end
        end
    end)

    h.it("no addon file writes a faded colour literal", function()
        local found = {}
        for _, file in ipairs(TocFiles()) do
            for _, where in ipairs(FadedLiterals(file)) do found[#found + 1] = where end
        end
        h.assertEq(found, {})
    end)

    h.it("the faded-literal scan catches one", function()
        local path = os.tmpname()
        local out = assert(io.open(path, "w"))
        out:write("local FILL = { 1, 1, 1, 0.1 }\nlocal SOLID = { 1, 1, 1 }\n")
        out:close()
        local found = FadedLiterals(path)
        os.remove(path)
        h.assertEq(#found, 1)
    end)

    h.it("a row's selection stands out from the well it sits on", function()
        h.assertTrue(RB.Hex(THEME.selected) ~= RB.Hex(THEME.well), "selected vs well")
    end)
end)

h.describe("Native palette", function()
    local keys = {}
    for key in pairs(NATIVE) do keys[#keys + 1] = key end
    table.sort(keys)
    for _, key in ipairs(keys) do
        local hex = NATIVE[key]
        h.it(key .. " is #" .. hex, function()
            h.assertTrue(IsColour(THEME[key]), key)
            h.assertEq(RB.Hex(THEME[key]), "|cff" .. hex)
        end)
    end

    h.it("source badges: served is retail green, a stock 3.3.5 row is amber", function()
        h.assertEq(RB.Hex(THEME.badge.served), "|cff1eff00")
        h.assertEq(RB.Hex(THEME.badge["3.3.5"]), "|cffffb84d")
    end)
end)
