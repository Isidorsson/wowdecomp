-- The retail UI art the browser draws its chrome with: the Collections journal look (the metal ButtonFrame with a
-- portrait, rock and marble backgrounds, red and gold-red buttons, the red X, the Mount Journal list rows, bottom tabs,
-- the inspector's small top tabs). The client serves retail files by FileDataID from CASC
-- ("retail\<fdid>.blp"), so nothing is shipped with the addon. Retail packs its art into atlas sheets and 3.3.5 has
-- no SetAtlas, so each piece is a pixel rect in its sheet (from UiTextureAtlasMember) turned into texcoords here.
-- Pure: the offline tests load it.

local RB = RetailBrowser

-- Sheet key -> { FileDataID, width, height, density }: a 2x sheet's pieces draw at half their pixel size.
local SHEETS = {
    metal = { 2406979, 512, 512, 2 },       -- interface/framegeneral/uiframemetal2x
    metalV = { 2406984, 512, 32, 2 },       -- interface/framegeneral/uiframemetalvertical2x
    metalH = { 2406987, 64, 256, 2 },       -- interface/framegeneral/uiframemetalhorizontal2x
    frame = { 1723831, 128, 128 },          -- interface/framegeneral/uiframe
    frameH = { 1723833, 256, 128 },         -- interface/framegeneral/uiframehorizontal
    frameV = { 1723832, 64, 256 },          -- interface/framegeneral/uiframevertical
    goldred = { 3856481, 512, 1024 },       -- interface/buttons/128goldredbutton
    red = { 1536801, 512, 2048 },           -- interface/buttons/128redbutton
    red2x = { 4698972, 256, 128 },          -- interface/buttons/redbutton2x
    list = { 922036, 512, 512 },            -- interface/buttons/listbuttons
    favorites = { 922035, 32, 32 },         -- interface/common/favoritesicon
    tabs = { 4707839, 64, 256 },            -- interface/framegeneral/uiframetabs
    options = { 1318750, 1024, 1024 },      -- interface/optionsframe/options
}

-- Whole-file backgrounds that tile.
RB.ART_TILES = {
    rock = 374155,                          -- interface/framegeneral/ui-background-rock
    marble = 374154,                        -- interface/framegeneral/ui-background-marble
}

-- Whole files drawn as they are.
RB.ART_FILES = {
    iconBorder = 651080,                    -- interface/common/whiteiconframe: tinted by item quality
}

-- Name -> { sheet, left, right, top, bottom } in the sheet's pixels.
local ATLAS = {
    -- ButtonFrame (retail NineSlice PortraitFrameTemplate): the portrait ring and title bar in the top-left corner, the
    -- title bar along the top, and one metal rim on every side with a corner at each end.
    ["UI-Frame-PortraitMetal-CornerTopLeft"] = { "metal", 1, 151, 153, 303 },
    ["UI-Frame-Metal-CornerTopRight"] = { "metal", 153, 303, 1, 151 },
    ["UI-Frame-Metal-CornerBottomLeft"] = { "metal", 153, 217, 153, 217 },
    ["UI-Frame-Metal-CornerBottomRight"] = { "metal", 219, 283, 153, 217 },
    ["_UI-Frame-Metal-EdgeTop"] = { "metalH", 0, 64, 1, 151 },
    ["_UI-Frame-Metal-EdgeBottom"] = { "metalH", 0, 32, 153, 217 },
    ["!UI-Frame-Metal-EdgeLeft"] = { "metalV", 1, 151, 0, 32 },
    ["!UI-Frame-Metal-EdgeRight"] = { "metalV", 153, 303, 0, 32 },
    -- The inset's thin border.
    ["UI-Frame-InnerTopLeft"] = { "frame", 97, 103, 71, 77 },
    ["UI-Frame-InnerTopRight"] = { "frame", 105, 111, 71, 77 },
    ["UI-Frame-InnerBotLeftCorner"] = { "frame", 81, 87, 71, 77 },
    ["UI-Frame-InnerBotRight"] = { "frame", 89, 95, 71, 77 },
    ["_UI-Frame-InnerTopTile"] = { "frameH", 0, 256, 116, 119 },
    ["_UI-Frame-InnerBotTile"] = { "frameH", 0, 256, 111, 114 },
    ["!UI-Frame-InnerLeftTile"] = { "frameV", 31, 34, 0, 256 },
    ["!UI-Frame-InnerRightTile"] = { "frameV", 36, 39, 0, 256 },

    -- Buttons: 3-slice, normal / pressed / disabled, plus an additive highlight.
    ["128-goldredbutton-left"] = { "goldred", 295, 409, 521, 649 },
    ["128-goldredbutton-left-pressed"] = { "goldred", 295, 409, 781, 909 },
    ["128-goldredbutton-left-disabled"] = { "goldred", 295, 409, 651, 779 },
    ["_128-goldredbutton-center"] = { "goldred", 0, 64, 1, 129 },
    ["_128-goldredbutton-center-pressed"] = { "goldred", 0, 64, 261, 389 },
    ["_128-goldredbutton-center-disabled"] = { "goldred", 0, 64, 131, 259 },
    ["128-goldredbutton-right"] = { "goldred", 1, 293, 521, 649 },
    ["128-goldredbutton-right-pressed"] = { "goldred", 1, 293, 781, 909 },
    ["128-goldredbutton-right-disabled"] = { "goldred", 1, 293, 651, 779 },
    ["128-goldredbutton-highlight"] = { "goldred", 1, 442, 391, 519 },
    ["128-redbutton-left"] = { "red", 391, 505, 911, 1039 },
    ["128-redbutton-left-pressed"] = { "red", 391, 505, 1171, 1299 },
    ["128-redbutton-left-disabled"] = { "red", 391, 505, 1041, 1169 },
    ["_128-redbutton-center"] = { "red", 0, 64, 1, 129 },
    ["_128-redbutton-center-pressed"] = { "red", 0, 64, 261, 389 },
    ["_128-redbutton-center-disabled"] = { "red", 0, 64, 131, 259 },
    ["128-redbutton-right"] = { "red", 1, 293, 521, 649 },
    ["128-redbutton-right-pressed"] = { "red", 1, 293, 781, 909 },
    ["128-redbutton-right-disabled"] = { "red", 1, 293, 651, 779 },
    ["128-redbutton-highlight"] = { "red", 1, 442, 391, 519 },

    -- The red X.
    ["redbutton-exit-2x"] = { "red2x", 39, 75, 1, 39 },
    ["redbutton-exit-pressed-2x"] = { "red2x", 39, 75, 81, 119 },
    ["redbutton-highlight-2x"] = { "red2x", 115, 151, 1, 39 },

    -- Mount Journal list rows, the favourite star.
    ["petlist-buttonbackground"] = { "list", 1, 210, 193, 239 },
    ["petlist-buttonhighlight"] = { "list", 212, 421, 193, 239 },
    ["petlist-buttonselect"] = { "list", 1, 210, 241, 287 },
    ["PetJournal-FavoritesIcon"] = { "favorites", 1, 26, 1, 26 },

    -- Bottom tabs: inactive and active, 3-slice.
    ["uiframe-tab-left"] = { "tabs", 1, 36, 209, 245 },
    ["_uiframe-tab-center"] = { "tabs", 0, 1, 45, 81 },
    ["uiframe-tab-right"] = { "tabs", 1, 38, 171, 207 },
    ["uiframe-activetab-left"] = { "tabs", 1, 36, 127, 169 },
    ["_uiframe-activetab-center"] = { "tabs", 0, 1, 1, 43 },
    ["uiframe-activetab-right"] = { "tabs", 1, 38, 83, 125 },

    -- Small top tabs (the retail Settings panel's): inactive and the taller active one, 3-slice.
    ["options_tab_left"] = { "options", 607, 614, 52, 75 },
    ["options_tab_middle"] = { "options", 604, 605, 24, 47 },
    ["options_tab_right"] = { "options", 607, 614, 105, 128 },
    ["options_tab_active_left"] = { "options", 607, 614, 24, 50 },
    ["options_tab_active_middle"] = { "options", 604, 605, 49, 75 },
    ["options_tab_active_right"] = { "options", 607, 614, 77, 103 },
}
RB.ATLAS = ATLAS

-- The path the client serves a retail FileDataID at.
function RB.RetailFile(fdid)
    return "retail\\" .. fdid .. ".blp"
end

-- The file, texcoords (left, right, top, bottom) and drawn size of an atlas piece; nil for an unknown name.
function RB.AtlasPiece(name)
    local piece = ATLAS[name]
    local sheet = piece and SHEETS[piece[1]]
    if not sheet then
        return nil
    end
    local width, height, density = sheet[2], sheet[3], sheet[4] or 1
    return {
        file = RB.RetailFile(sheet[1]),
        l = piece[2] / width, r = piece[3] / width, t = piece[4] / height, b = piece[5] / height,
        w = (piece[3] - piece[2]) / density, h = (piece[5] - piece[4]) / density,
    }
end

function RB.SetAtlas(texture, name)
    local piece = RB.AtlasPiece(name)
    if not piece then
        error("RetailBrowser: no atlas piece " .. tostring(name), 2)
    end
    texture:SetTexture(piece.file)
    texture:SetTexCoord(piece.l, piece.r, piece.t, piece.b)
    return piece
end

-- A piece cut into a left cap, a centre and a right cap (pixel widths of the caps), so a wide frame stretches only the
-- centre: three { l, r, t, b, w } in the sheet's texcoords, or nil for an unknown name.
function RB.AtlasSlices(name, leftPixels, rightPixels)
    local piece = ATLAS[name]
    local sheet = piece and SHEETS[piece[1]]
    if not sheet then
        return nil
    end
    local width, height = sheet[2], sheet[3]
    local t, b = piece[4] / height, piece[5] / height
    local cuts = { piece[2], piece[2] + leftPixels, piece[3] - rightPixels, piece[3] }
    local slices = {}
    for i = 1, 3 do
        slices[i] = { l = cuts[i] / width, r = cuts[i + 1] / width, t = t, b = b, w = cuts[i + 1] - cuts[i] }
    end
    return slices
end

-- Left, centre and right widths of a 3-slice button at this size: the caps keep the art's aspect at this height and
-- shrink together, keeping their ratio, when the button is too narrow for them and a minimal centre.
function RB.SliceWidths(width, height, left, right)
    local scale = height / 128
    local leftWidth, rightWidth = left * scale, right * scale
    local minCenter = math.max(4, 16 * scale)
    if leftWidth + rightWidth + minCenter > width then
        local caps = math.max(0, width - minCenter)
        leftWidth = caps * left / (left + right)
        rightWidth = caps - leftWidth
    end
    return leftWidth, width - leftWidth - rightWidth, rightWidth
end
