local h = require("harness")
local RB = RetailBrowser
local T = RB.THEME

local VARIANTS = { "normal", "primary", "confirm" }
local STATES = { "normal", "hover", "pressed", "disabled", "on" }

h.describe("Button style", function()
    h.it("a normal button is the retail red button with gold text", function()
        h.assertEq(RB.ButtonStyle("normal", "normal"), { art = "red", slice = "", font = "GameFontNormalSmall" })
    end)

    h.it("primary and confirm are the gold-rimmed red button", function()
        h.assertEq(RB.ButtonStyle("primary", "normal").art, "goldred")
        h.assertEq(RB.ButtonStyle("confirm", "normal").art, "goldred")
    end)

    h.it("hover lights the text but keeps the art", function()
        local style = RB.ButtonStyle("normal", "hover")
        h.assertEq(style.slice, "")
        h.assertEq(style.font, "GameFontHighlightSmall")
    end)

    h.it("pressed and a set toggle draw the pressed art", function()
        h.assertEq(RB.ButtonStyle("normal", "pressed").slice, "-pressed")
        h.assertEq(RB.ButtonStyle("normal", "on").slice, "-pressed")
    end)

    h.it("a set toggle looks unlike a hovered one", function()
        local on, hover = RB.ButtonStyle("normal", "on"), RB.ButtonStyle("normal", "hover")
        h.assertTrue(on.slice ~= hover.slice, "different art")
    end)

    h.it("disabled draws the disabled art and grey text, never a faded button", function()
        for _, variant in ipairs(VARIANTS) do
            local style = RB.ButtonStyle(variant, "disabled")
            h.assertEq(style.slice, "-disabled", variant)
            h.assertEq(style.font, "GameFontDisableSmall", variant)
            h.assertEq(style.alpha, nil, variant)
        end
    end)

    h.it("every state of every variant names atlas pieces that exist", function()
        for _, variant in ipairs(VARIANTS) do
            for _, state in ipairs(STATES) do
                local style = RB.ButtonStyle(variant, state)
                for _, part in ipairs({ "128-%sbutton-left", "_128-%sbutton-center", "128-%sbutton-right" }) do
                    local name = part:format(style.art) .. style.slice
                    h.assertTrue(RB.ATLAS[name] ~= nil, variant .. "/" .. state .. ": " .. name)
                end
            end
        end
    end)
end)

h.describe("Key hints", function()
    h.it("splits a trailing key hint off a label", function()
        local text, hint = RB.SplitKeyHint("Copy id " .. RB.Key("Ctrl+C"))
        h.assertEq(text, "Copy id")
        h.assertEq(hint, "Ctrl+C")
    end)

    h.it("leaves a label without a trailing hint whole", function()
        h.assertEq({ RB.SplitKeyHint("Clear filters") }, { "Clear filters" })
        local prev = RB.Key("[") .. " Prev"
        h.assertEq({ RB.SplitKeyHint(prev) }, { prev })
    end)

    h.it("keeps other colour codes in the text", function()
        local text, hint = RB.SplitKeyHint(RB.Colored("x", T.bad) .. " Fav " .. RB.Key("F"))
        h.assertEq(text, RB.Colored("x", T.bad) .. " Fav")
        h.assertEq(hint, "F")
    end)
end)
