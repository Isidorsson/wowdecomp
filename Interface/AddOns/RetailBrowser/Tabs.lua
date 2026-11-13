-- The bottom tabs, hanging under the frame like CharacterFrame's: a tab per dataset (Creatures to Mounts, Ctrl+1 to
-- Ctrl+5, from RB.KINDS), Favourites (F8), History (F9) and Build SQL (B; its count is the rows it builds), each with
-- its count. Drawn with retail's uiframe-tab pieces: gold text on the inactive tabs, white on the taller active one.
-- When they do not fit the window's width the counts go first, then the labels shorten (Layout.FitBottomTabs).

local RB = RetailBrowser
local T = RB.THEME
local Layout = RB.Layout
local frame = RB.frame

local TAB_HEIGHT = 32
local FIRST_X, TOP_Y = 11, 1         -- The first tab's top-left from the frame's bottom-left, just under the metal rim.
local GAP = 2
local PADDING = 18
local MIN_WIDTH = 64                 -- Narrower, the caps would overlap.
local RIGHT_SPACE = 24
-- Where the art sits on the tab (retail PanelTabButtonTemplate): the caps' offsets, and the active tab's art raised over
-- the frame's bottom rim (2-4 px above the frame's bottom) so it joins the frame. The text's lift on each.
local INACTIVE = { left = -3, right = 7, y = 0 }
local ACTIVE = { left = -1, right = 8, y = 4 }
local TEXT_Y, ACTIVE_TEXT_Y = 2, 1
-- Retail lights an inactive tab under the mouse with its own art drawn again, added at this alpha.
local HIGHLIGHT_ALPHA = 0.4

local function Slices(tab, prefix, place, layer)
    layer = layer or "BACKGROUND"
    local left, center, right = tab:CreateTexture(nil, layer), tab:CreateTexture(nil, layer), tab:CreateTexture(nil, layer)
    local piece = RB.SetAtlas(left, prefix .. "-left")
    left:SetSize(piece.w, piece.h)
    left:SetPoint("TOPLEFT", place.left, place.y)
    piece = RB.SetAtlas(right, prefix .. "-right")
    right:SetSize(piece.w, piece.h)
    right:SetPoint("TOPRIGHT", place.right, place.y)
    RB.SetAtlas(center, "_" .. prefix .. "-center")
    center:SetPoint("TOPLEFT", left, "TOPRIGHT")
    center:SetPoint("BOTTOMRIGHT", right, "BOTTOMLEFT")
    return { left, center, right }
end

local function HighlightSlices(tab)
    local slices = Slices(tab, "uiframe-tab", INACTIVE, "HIGHLIGHT")
    for _, slice in ipairs(slices) do
        slice:SetBlendMode("ADD")
        slice:SetAlpha(HIGHLIGHT_ALPHA)
    end
    return slices
end

local function ShowSlices(slices, shown)
    for _, slice in ipairs(slices) do
        RB.Shown(slice, shown)
    end
end

local function OpenTab(tab)
    PlaySound("igCharacterInfoTab")
    if tab.key == "build" then
        RB.ShowBuild()
        return
    end
    if RB.page == "build" then
        RB.LeaveBuildPage()
    end
    if tab.kind then
        RB.SetKind(tab.key)
    else
        RB.ShowSaved(tab.key)
    end
end

local tabs = {}
for i, info in ipairs(Layout.Tabs(RB.KINDS)) do
    local tab = CreateFrame("Button", nil, frame)
    tab.key, tab.label, tab.short, tab.kind = info.key, info.label, info.short, info.kind
    tab:SetHeight(TAB_HEIGHT)
    tab:SetPoint("TOPLEFT", i == 1 and frame or tabs[i - 1], i == 1 and "BOTTOMLEFT" or "TOPRIGHT", i == 1 and FIRST_X or GAP,
        i == 1 and TOP_Y or 0)
    tab.inactive = Slices(tab, "uiframe-tab", INACTIVE)
    tab.active = Slices(tab, "uiframe-activetab", ACTIVE)
    tab.highlight = HighlightSlices(tab)
    tab.text = RB.CreateText(tab, "GameFontNormalSmall", "CENTER")
    tab:SetScript("OnClick", OpenTab)
    RB.AttachTip(tab, "tab_" .. info.key)
    tabs[i] = tab
end

local function TabCount(key)
    if key == "favourites" then
        return #RB.Favourites()
    elseif key == "history" then
        return #RB.History()
    elseif key == "build" then
        return RB.BuildScopeCount and RB.BuildScopeCount()
    end
    return RB.info and RB.info.counts[key]
end

-- Measures each tab's label, count and short label in its font, then sets the text the window's width allows.
local function FitTexts()
    local widths = {}
    for i, tab in ipairs(tabs) do
        local text = tab.text
        text:SetText(tab.label)
        local label = text:GetStringWidth()
        text:SetText(Layout.TabText(tab.label, tab.count))
        widths[i] = { label = label, count = text:GetStringWidth() - label, short = 0 }
        text:SetText(tab.short)
        widths[i].short = text:GetStringWidth()
    end
    local fit = Layout.FitBottomTabs(widths, frame:GetWidth() - FIRST_X - RIGHT_SPACE, PADDING, GAP, MIN_WIDTH)
    for _, tab in ipairs(tabs) do
        local label = fit.short and tab.short or tab.label
        tab.text:SetText(Layout.TabText(label, fit.counts and tab.count or nil))
        tab:SetWidth(Layout.BottomTabWidth(tab.text:GetStringWidth(), PADDING, MIN_WIDTH))
    end
end

-- The selected tab draws its taller art over the frame's bottom rim.
local function PaintTab(tab, on)
    ShowSlices(tab.active, on)
    ShowSlices(tab.inactive, not on)
    ShowSlices(tab.highlight, not on)
    tab.text:ClearAllPoints()
    tab.text:SetPoint("CENTER", 0, on and ACTIVE_TEXT_Y or TEXT_Y)
    RB.SetColor(tab.text, on and T.tabActive or T.tabInactive)
    tab:SetFrameLevel(frame:GetFrameLevel() + (on and 2 or 1))
end

-- Counts (once the index is ready) and the selected tab.
function RB.RefreshTabs()
    local selected = Layout.ActiveTab(RB.state, RB.page)
    for _, tab in ipairs(tabs) do
        tab.count = TabCount(tab.key)
        PaintTab(tab, tab.key == selected)
    end
    FitTexts()
end

RB.OnColumnsResized(FitTexts)
