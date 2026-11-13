-- Every colour the Retail Browser draws, in the native look of a 3.3.5 dialog (CharacterFrame): near-black warm
-- panels, dim bronze borders, gold for titles, section heads, focus and button text, white body text, grey labels,
-- the stock blue list selection, the item quality colours. Every colour is opaque: the window never shows the world
-- through it, so overlays (the selected rows of the inspector lists and the build queue, disabled buttons) are solid
-- pre-mixed colours. The browse list draws its rows with retail art (Kit.lua).
-- Buttons: a dark bronze fill with gold text; the primary action is the stock red with gold text.
-- Frames read colours only from here: { r, g, b } in 0..1.

local RB = RetailBrowser

-- { r, g, b } in 0..1 from "rrggbb", so the palette reads as the mockups write it.
local function FromHex(hex)
    return { tonumber(hex:sub(1, 2), 16) / 255, tonumber(hex:sub(3, 4), 16) / 255, tonumber(hex:sub(5, 6), 16) / 255 }
end

local GOLD = FromHex("ffd100")
local PALE_GOLD = { 0.90, 0.80, 0.50 }
local RETAIL_GREEN = FromHex("1eff00")
local STOCK_AMBER = FromHex("ffb84d")

RB.THEME = {
    panel = FromHex("0d0b08"),
    well = FromHex("080706"),
    band = FromHex("18130c"),
    border = FromHex("4d3e22"),
    borderDim = FromHex("2e271b"),

    accent = GOLD,
    title = GOLD,
    section = GOLD,                 -- Inspector section heads.
    text = FromHex("ffffff"),
    label = FromHex("9d9d9d"),
    disabled = FromHex("5e5a52"),
    value = FromHex("c8c8c8"),
    mono = FromHex("d8d8d8"),       -- Raw values and the SQL box.
    good = { 0, 1, 0 },
    bad = { 1, 0.13, 0.13 },
    picked = { 0.25, 1, 0.25 },     -- The display the preview and the actions use.
    combat = { 0.50, 0.75, 1 },     -- The base item's armour and damage beside the retail ones (Build).
    itemLevel = GOLD,               -- "Item Level" in the Overview's item tooltip, as the game draws it.

    quality = {
        [0] = { 0.62, 0.62, 0.62 }, [1] = { 1, 1, 1 }, [2] = { 0.12, 1, 0 }, [3] = { 0, 0.44, 0.87 },
        [4] = { 0.64, 0.21, 0.93 }, [5] = { 1, 0.50, 0 }, [6] = PALE_GOLD, [7] = { 0, 0.80, 1 },
    },
    -- By rank group: 0 normal, 1 elite, 2 rare, 3 rare elite.
    rank = { [0] = { 1, 1, 1 }, [1] = GOLD, [2] = { 0.78, 0.78, 0.85 }, [3] = { 0.60, 0.80, 1 } },
    -- Where a row's look comes from: served by retail CASC, a custom row, or the stock 3.3.5 one.
    badge = { served = RETAIL_GREEN, custom = { 1, 0.50, 0 }, ["3.3.5"] = STOCK_AMBER },

    -- The selected row of a list drawn with fills (stock list blue).
    selected = FromHex("1f3159"),
    hover = FromHex("1c1708"),      -- Drawn with the ADD blend, so it brightens what is under it.

    input = FromHex("000000"),
    inputBorder = FromHex("5d5d5d"),
    inputFocus = GOLD,
    inputActive = FromHex("c9a227"), -- A filter that holds a value.
    chip = FromHex("262014"),

    tabActive = FromHex("ffffff"),
    tabInactive = GOLD,
    segmentOn = GOLD,

    warning = FromHex("33140f"),
    warningText = FromHex("ffb3a6"),
    preview = FromHex("050505"),

    pending = FromHex("f6c453"),            -- A build row that needs a look (an installed row wins, several displays).
    confirm = FromHex("2a1f0d"),            -- The yellow confirm bar before writing to the world DB.
    confirmBorder = FromHex("5a4316"),
    confirmText = FromHex("f6d38a"),
}

-- How a button draws (retail art from Art.lua, not colours): variant normal (the red button) or primary / confirm (the
-- gold-rimmed one); state normal, hover, pressed, disabled or on (a set toggle, drawn pressed). Returns the art, the
-- slice suffix of its atlas pieces and the label's font.
local BUTTON_STATES = {
    normal = { "", "GameFontNormalSmall" },
    hover = { "", "GameFontHighlightSmall" },
    pressed = { "-pressed", "GameFontHighlightSmall" },
    on = { "-pressed", "GameFontHighlightSmall" },
    disabled = { "-disabled", "GameFontDisableSmall" },
}

function RB.ButtonStyle(variant, state)
    local look = BUTTON_STATES[state] or BUTTON_STATES.normal
    return { art = variant == "normal" and "red" or "goldred", slice = look[1], font = look[2] }
end

-- "|cffrrggbb" of a theme colour, for text that mixes colours.
function RB.Hex(color)
    return string.format("|cff%02x%02x%02x", math.floor(color[1] * 255 + 0.5), math.floor(color[2] * 255 + 0.5), math.floor(color[3] * 255 + 0.5))
end

function RB.Colored(text, color)
    return RB.Hex(color) .. tostring(text) .. "|r"
end

-- A key hint after a label ("Copy ids Ctrl+C").
function RB.Key(text)
    return RB.Colored(text, RB.THEME.label)
end

-- A label ending in an RB.Key hint, split so a button can draw the hint at its right edge: text, hint (nil without).
function RB.SplitKeyHint(label)
    local marker = " " .. RB.Hex(RB.THEME.label)
    local at, from = nil, 1
    while true do
        local found = label:find(marker, from, true)
        if not found then break end
        at, from = found, found + 1
    end
    local hint = at and label:sub(at + #marker):match("^([^|]+)|r$")
    if not hint then
        return label
    end
    return label:sub(1, at - 1), hint
end

function RB.SetColor(region, color)
    region:SetTextColor(color[1], color[2], color[3], color[4] or 1)
end

function RB.SetVertex(texture, color)
    texture:SetVertexColor(color[1], color[2], color[3], color[4] or 1)
end

function RB.SetBorder(frame, color)
    frame:SetBackdropBorderColor(color[1], color[2], color[3], color[4] or 1)
end

function RB.SetBack(frame, color)
    frame:SetBackdropColor(color[1], color[2], color[3], color[4] or 1)
end
