-- Painters for the retail chrome (pieces from Art.lua): the window's metal ButtonFrame with its portrait, insets, the
-- 3-slice red and gold-red buttons, the red X, the Mount Journal list-row states and the model preview's well. Every
-- surface gets an opaque fill under its art, so nothing shows the world through it.

local RB = RetailBrowser
local T = RB.THEME

-- Where the ButtonFrame's metal pieces sit, in pixels from the frame's edges (retail NineSlice PortraitFrameTemplate):
-- the corners overhang the frame by these offsets and the edges run between them, so every side shows the same rim
-- just inside the frame's edge.
local CHROME = {
    left = -13, top = 16, right = 4, bottom = -3,
    portraitX = -4, portraitY = 7, portraitSize = 58,   -- Under the top-left corner's ring.
    ringLeft = -5, ringTop = 8,                         -- How far the ring reaches past the frame.
    inner = 3,                                          -- An inset's border sits this far outside its fill.
}
RB.CHROME = CHROME

local function Piece(parent, name, layer)
    local texture = parent:CreateTexture(nil, layer or "BORDER")
    local piece = RB.SetAtlas(texture, name)
    texture:SetSize(piece.w, piece.h)
    return texture
end

-- An opaque fill, then a retail background stretched over it (tile: "rock" or "marble"; nil leaves the fill).
local function Background(parent, color, tile, inset)
    inset = inset or 0
    local fill = RB.CreateFill(parent, "BACKGROUND", color)
    fill:ClearAllPoints()
    fill:SetPoint("TOPLEFT", inset, -inset)
    fill:SetPoint("BOTTOMRIGHT", -inset, inset)
    if not tile then
        return fill
    end
    local art = parent:CreateTexture(nil, "BACKGROUND")
    art:SetTexture(RB.RetailFile(RB.ART_TILES[tile]))
    art:SetAllPoints(fill)
    return fill, art
end

-- The window: rock behind, the four metal corners (the top-left one rings the portrait, the top ones carry the title
-- bar) and an edge between each pair. Returns the portrait texture (SetPortraitToTexture it).
function RB.PaintWindowChrome(frame)
    local C = CHROME
    Background(frame, T.panel, "rock", 2)
    local tl = Piece(frame, "UI-Frame-PortraitMetal-CornerTopLeft", "OVERLAY")
    tl:SetPoint("TOPLEFT", C.left, C.top)
    local tr = Piece(frame, "UI-Frame-Metal-CornerTopRight", "OVERLAY")
    tr:SetPoint("TOPRIGHT", C.right, C.top)
    local bl = Piece(frame, "UI-Frame-Metal-CornerBottomLeft", "OVERLAY")
    bl:SetPoint("BOTTOMLEFT", C.left, C.bottom)
    local br = Piece(frame, "UI-Frame-Metal-CornerBottomRight", "OVERLAY")
    br:SetPoint("BOTTOMRIGHT", C.right, C.bottom)

    local top = Piece(frame, "_UI-Frame-Metal-EdgeTop", "OVERLAY")
    top:SetPoint("TOPLEFT", tl, "TOPRIGHT")
    top:SetPoint("TOPRIGHT", tr, "TOPLEFT")
    local bottom = Piece(frame, "_UI-Frame-Metal-EdgeBottom", "OVERLAY")
    bottom:SetPoint("BOTTOMLEFT", bl, "BOTTOMRIGHT")
    bottom:SetPoint("BOTTOMRIGHT", br, "BOTTOMLEFT")
    local left = Piece(frame, "!UI-Frame-Metal-EdgeLeft", "OVERLAY")
    left:SetPoint("TOPLEFT", tl, "BOTTOMLEFT")
    left:SetPoint("BOTTOMLEFT", bl, "TOPLEFT")
    local right = Piece(frame, "!UI-Frame-Metal-EdgeRight", "OVERLAY")
    right:SetPoint("TOPRIGHT", tr, "BOTTOMRIGHT")
    right:SetPoint("BOTTOMRIGHT", br, "TOPRIGHT")

    local portrait = frame:CreateTexture(nil, "ARTWORK")
    portrait:SetSize(C.portraitSize, C.portraitSize)
    portrait:SetPoint("TOPLEFT", C.portraitX, C.portraitY)
    return portrait
end

-- Retail's thin inner border, CHROME.inner outside the frame's edges.
local function InsetBorder(frame)
    local d = CHROME.inner
    local tl = Piece(frame, "UI-Frame-InnerTopLeft")
    tl:SetPoint("TOPLEFT", -d, d)
    local tr = Piece(frame, "UI-Frame-InnerTopRight")
    tr:SetPoint("TOPRIGHT", d, d)
    local bl = Piece(frame, "UI-Frame-InnerBotLeftCorner")
    bl:SetPoint("BOTTOMLEFT", -d, -d)
    local br = Piece(frame, "UI-Frame-InnerBotRight")
    br:SetPoint("BOTTOMRIGHT", d, -d)
    local top = Piece(frame, "_UI-Frame-InnerTopTile")
    top:SetPoint("TOPLEFT", tl, "TOPRIGHT")
    top:SetPoint("TOPRIGHT", tr, "TOPLEFT")
    local left = Piece(frame, "!UI-Frame-InnerLeftTile")
    left:SetPoint("TOPLEFT", tl, "BOTTOMLEFT")
    left:SetPoint("BOTTOMLEFT", bl, "TOPLEFT")
    local bottom = Piece(frame, "_UI-Frame-InnerBotTile")
    bottom:SetPoint("BOTTOMLEFT", bl, "BOTTOMRIGHT")
    bottom:SetPoint("BOTTOMRIGHT", br, "BOTTOMLEFT")
    local right = Piece(frame, "!UI-Frame-InnerRightTile")
    right:SetPoint("TOPRIGHT", tr, "BOTTOMRIGHT")
    right:SetPoint("BOTTOMRIGHT", br, "TOPRIGHT")
end

-- An inset: an opaque fill (marble for "marble", else the well colour) inside retail's thin inner border.
function RB.PaintInset(frame, tile)
    Background(frame, tile and T.panel or T.well, tile)
    InsetBorder(frame)
end

-- The model preview's well: plain near-black inside the inset border.
function RB.PaintModelBackdrop(frame)
    Background(frame, T.preview)
    InsetBorder(frame)
end

-- A 3-slice button's textures (left, centre, right) and its additive highlight, under the label.
function RB.CreateButtonSlices(button)
    button.slices = {
        button:CreateTexture(nil, "BACKGROUND"), button:CreateTexture(nil, "BACKGROUND"), button:CreateTexture(nil, "BACKGROUND"),
    }
    local left, center, right = button.slices[1], button.slices[2], button.slices[3]
    left:SetPoint("TOPLEFT")
    left:SetPoint("BOTTOMLEFT")
    right:SetPoint("TOPRIGHT")
    right:SetPoint("BOTTOMRIGHT")
    center:SetPoint("TOPLEFT", left, "TOPRIGHT")
    center:SetPoint("BOTTOMRIGHT", right, "BOTTOMLEFT")
    button.glow = button:CreateTexture(nil, "HIGHLIGHT")
    button.glow:SetAllPoints()
    button.glow:SetBlendMode("ADD")
end

-- Paints a button's slices for its style (RB.ButtonStyle) and fits the caps to its size.
function RB.PaintButtonSlices(button, style)
    local art = style.art
    RB.SetAtlas(button.slices[1], "128-" .. art .. "button-left" .. style.slice)
    RB.SetAtlas(button.slices[2], "_128-" .. art .. "button-center" .. style.slice)
    RB.SetAtlas(button.slices[3], "128-" .. art .. "button-right" .. style.slice)
    RB.SetAtlas(button.glow, "128-" .. art .. "button-highlight")
    local leftPiece, rightPiece = RB.AtlasPiece("128-" .. art .. "button-left"), RB.AtlasPiece("128-" .. art .. "button-right")
    local leftWidth, _, rightWidth = RB.SliceWidths(button:GetWidth(), button:GetHeight(), leftPiece.w, rightPiece.w)
    button.slices[1]:SetWidth(math.max(1, leftWidth))
    button.slices[3]:SetWidth(math.max(1, rightWidth))
end

-- The red X close button.
function RB.CreateCloseButton(parent, onClick)
    local button = CreateFrame("Button", nil, parent)
    button:SetSize(24, 24)
    local art = button:CreateTexture(nil, "ARTWORK")
    art:SetAllPoints()
    RB.SetAtlas(art, "redbutton-exit-2x")
    local glow = button:CreateTexture(nil, "HIGHLIGHT")
    glow:SetAllPoints()
    RB.SetAtlas(glow, "redbutton-highlight-2x")
    glow:SetBlendMode("ADD")
    button:SetScript("OnMouseDown", function() RB.SetAtlas(art, "redbutton-exit-pressed-2x") end)
    button:SetScript("OnMouseUp", function() RB.SetAtlas(art, "redbutton-exit-2x") end)
    button:SetScript("OnClick", onClick)
    return button
end

-- A Mount Journal list row piece as a 3-slice in layer: the caps keep their shape at the row's height, the centre
-- stretches across it.
local ROW_CAP = 12

local function RowSlices(row, name, layer, height)
    local slices = RB.AtlasSlices(name, ROW_CAP, ROW_CAP)
    local piece = RB.AtlasPiece(name)
    local cap = ROW_CAP * height / piece.h
    local textures = {}
    for i, slice in ipairs(slices) do
        local texture = row:CreateTexture(nil, layer)
        texture:SetTexture(piece.file)
        texture:SetTexCoord(slice.l, slice.r, slice.t, slice.b)
        textures[i] = texture
    end
    local left, center, right = textures[1], textures[2], textures[3]
    left:SetPoint("TOPLEFT")
    left:SetPoint("BOTTOMLEFT")
    left:SetWidth(cap)
    right:SetPoint("TOPRIGHT")
    right:SetPoint("BOTTOMRIGHT")
    right:SetWidth(cap)
    center:SetPoint("TOPLEFT", left, "TOPRIGHT")
    center:SetPoint("BOTTOMRIGHT", right, "BOTTOMLEFT")
    return textures
end

-- A list row (a Button of this height): the row background, the blue hover highlight and the gold select frame.
-- Returns the select slices; show them on the focused row.
function RB.PaintListRow(row, height)
    RowSlices(row, "petlist-buttonbackground", "BACKGROUND", height)
    for _, texture in ipairs(RowSlices(row, "petlist-buttonhighlight", "HIGHLIGHT", height)) do
        texture:SetBlendMode("ADD")
    end
    return RowSlices(row, "petlist-buttonselect", "BORDER", height)
end

-- The retail Settings panel's small top tab (options_tab art) as a Button of height: gold text, the active tab's
-- taller art and white text, and an inactive tab under the mouse drawing its own art again, added (as the bottom tabs
-- do). Paint it with RB.PaintSmallTab.
local SMALL_TAB_TEXT_Y, SMALL_TAB_ACTIVE_TEXT_Y = -1, 1
local SMALL_TAB_HIGHLIGHT_ALPHA = 0.4

local function TabSlices(button, prefix, layer)
    local left, middle, right = button:CreateTexture(nil, layer), button:CreateTexture(nil, layer), button:CreateTexture(nil, layer)
    local piece = RB.SetAtlas(left, prefix .. "_left")
    left:SetSize(piece.w, piece.h)
    left:SetPoint("BOTTOMLEFT")
    piece = RB.SetAtlas(right, prefix .. "_right")
    right:SetSize(piece.w, piece.h)
    right:SetPoint("BOTTOMRIGHT")
    RB.SetAtlas(middle, prefix .. "_middle")
    middle:SetPoint("TOPLEFT", left, "TOPRIGHT")
    middle:SetPoint("BOTTOMRIGHT", right, "BOTTOMLEFT")
    return { left, middle, right }
end

local function ShowSlices(slices, shown)
    for _, slice in ipairs(slices) do
        RB.Shown(slice, shown)
    end
end

function RB.CreateSmallTab(parent, height)
    local button = CreateFrame("Button", nil, parent)
    button:SetHeight(height)
    button.inactive = TabSlices(button, "options_tab", "BACKGROUND")
    button.active = TabSlices(button, "options_tab_active", "BACKGROUND")
    button.highlight = TabSlices(button, "options_tab", "HIGHLIGHT")
    for _, slice in ipairs(button.highlight) do
        slice:SetBlendMode("ADD")
        slice:SetAlpha(SMALL_TAB_HIGHLIGHT_ALPHA)
    end
    button.text = RB.CreateText(button, "GameFontNormalSmall", "CENTER")
    return button
end

function RB.PaintSmallTab(button, on)
    ShowSlices(button.active, on)
    ShowSlices(button.inactive, not on)
    ShowSlices(button.highlight, not on)
    button.text:ClearAllPoints()
    button.text:SetPoint("CENTER", 0, on and SMALL_TAB_ACTIVE_TEXT_Y or SMALL_TAB_TEXT_Y)
    RB.SetColor(button.text, on and T.tabActive or T.tabInactive)
end
