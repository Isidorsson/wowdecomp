local h = require("harness")
local RB = RetailBrowser

local function Near(a, b)
    return math.abs(a - b) < 1e-6
end

h.describe("Retail art atlas", function()
    h.it("every piece is a rect inside its sheet", function()
        local bad = {}
        for name in pairs(RB.ATLAS) do
            local piece = RB.AtlasPiece(name)
            local ok = piece and piece.w > 0 and piece.h > 0
            for _, coord in ipairs(piece and { piece.l, piece.r, piece.t, piece.b } or {}) do
                ok = ok and coord >= 0 and coord <= 1
            end
            if not ok then bad[#bad + 1] = name end
        end
        table.sort(bad)
        h.assertEq(bad, {})
    end)

    h.it("a piece's texcoords are its pixel rect over the sheet size", function()
        local piece = RB.AtlasPiece("petlist-buttonselect")
        h.assertEq(piece.file, "retail\\922036.blp")
        h.assertTrue(Near(piece.l, 1 / 512) and Near(piece.r, 210 / 512), "x")
        h.assertTrue(Near(piece.t, 241 / 512) and Near(piece.b, 287 / 512), "y")
        h.assertEq({ piece.w, piece.h }, { 209, 46 })
    end)

    h.it("an unknown name is nil, and SetAtlas refuses it loudly", function()
        h.assertEq(RB.AtlasPiece("no-such-piece"), nil)
        h.assertTrue(not pcall(RB.SetAtlas, {}, "no-such-piece"), "SetAtlas errors")
    end)

    h.it("SetAtlas sets the file and the texcoords", function()
        local calls = {}
        local texture = {
            SetTexture = function(_, file) calls.file = file end,
            SetTexCoord = function(_, l, r, t, b) calls.coords = { l, r, t, b } end,
        }
        RB.SetAtlas(texture, "redbutton-exit-2x")
        h.assertEq(calls.file, "retail\\4698972.blp")
        h.assertEq(#calls.coords, 4)
    end)

    h.it("every button state has all three slices", function()
        for _, art in ipairs({ "goldred", "red" }) do
            for _, suffix in ipairs({ "", "-pressed", "-disabled" }) do
                for _, part in ipairs({ "128-" .. art .. "button-left", "_128-" .. art .. "button-center", "128-" .. art .. "button-right" }) do
                    h.assertTrue(RB.ATLAS[part .. suffix] ~= nil, part .. suffix)
                end
            end
        end
    end)

    h.it("tile backgrounds are retail files", function()
        h.assertEq(RB.RetailFile(RB.ART_TILES.rock), "retail\\374155.blp")
    end)

    h.it("the quality icon frame is retail's white icon frame", function()
        h.assertEq(RB.RetailFile(RB.ART_FILES.iconBorder), "retail\\651080.blp")
    end)
end)

h.describe("Atlas slices", function()
    h.it("cuts a piece into fixed caps and a stretching centre, in the sheet's texcoords", function()
        local slices = RB.AtlasSlices("petlist-buttonbackground", 12, 12)
        local piece = RB.AtlasPiece("petlist-buttonbackground")
        h.assertTrue(Near(slices[1].l, piece.l) and Near(slices[3].r, piece.r), "outer edges")
        h.assertTrue(Near(slices[1].r, (1 + 12) / 512) and Near(slices[2].l, slices[1].r), "left cap")
        h.assertTrue(Near(slices[3].l, (210 - 12) / 512) and Near(slices[2].r, slices[3].l), "right cap")
        for i = 1, 3 do
            h.assertTrue(Near(slices[i].t, piece.t) and Near(slices[i].b, piece.b), "rows " .. i)
        end
        h.assertEq({ slices[1].w, slices[2].w, slices[3].w }, { 12, 209 - 24, 12 })
    end)

    h.it("an unknown piece has no slices", function()
        h.assertEq(RB.AtlasSlices("no-such-piece", 4, 4), nil)
    end)
end)

h.describe("Slice widths", function()
    h.it("caps keep the art's aspect at the button's height", function()
        local left, center, right = RB.SliceWidths(200, 32, 114, 292)
        h.assertTrue(Near(left, 28.5) and Near(right, 73), left .. " " .. right)
        h.assertTrue(Near(left + center + right, 200), "fills the width")
    end)

    h.it("a narrow button shrinks its caps together and keeps a centre", function()
        local left, center, right = RB.SliceWidths(40, 22, 114, 292)
        h.assertTrue(center >= 4, "centre " .. center)
        h.assertTrue(Near(left / right, 114 / 292), "cap ratio")
        h.assertTrue(Near(left + center + right, 40), "fills the width")
    end)
end)

h.describe("Inspector top tabs art", function()
    h.it("the options tab pieces exist, the active ones taller", function()
        for _, part in ipairs({ "left", "middle", "right" }) do
            local inactive, active = RB.AtlasPiece("options_tab_" .. part), RB.AtlasPiece("options_tab_active_" .. part)
            h.assertTrue(inactive and active, part)
            h.assertEq(inactive.file, "retail\\1318750.blp")
            h.assertTrue(active.h > inactive.h, part)
        end
    end)
end)

h.describe("Window frame art", function()
    local PIECES = {
        "UI-Frame-PortraitMetal-CornerTopLeft", "UI-Frame-Metal-CornerTopRight", "UI-Frame-Metal-CornerBottomLeft",
        "UI-Frame-Metal-CornerBottomRight", "_UI-Frame-Metal-EdgeTop", "_UI-Frame-Metal-EdgeBottom",
        "!UI-Frame-Metal-EdgeLeft", "!UI-Frame-Metal-EdgeRight",
    }

    h.it("has the metal corner and edge of every side", function()
        for _, name in ipairs(PIECES) do
            h.assertTrue(RB.AtlasPiece(name) ~= nil, name)
        end
    end)

    h.it("draws the 2x metal sheets at their 1x size", function()
        local corner = RB.AtlasPiece("UI-Frame-Metal-CornerBottomLeft")
        h.assertEq(corner.file, "retail\\2406979.blp")
        h.assertEq({ corner.w, corner.h }, { 32, 32 })
        h.assertTrue(Near(corner.l, 153 / 512) and Near(corner.r, 217 / 512), "texcoords stay in sheet pixels")
        h.assertEq(RB.AtlasPiece("!UI-Frame-Metal-EdgeLeft").w, 75)
        h.assertEq(RB.AtlasPiece("_UI-Frame-Metal-EdgeBottom").h, 32)
    end)
end)
