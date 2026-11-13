-- The inspector's small top tabs (the retail Settings panel's tab art, Kit.lua): the shown entry's tabs in the order
-- RB.InspectorTabsFor gives for its kind (Overview, its list tab, Used by, Raw), each name with its count; short names
-- or tighter padding when the strip is narrow (Layout.FitTabs). Gold text, white on the taller active tab; the keys are
-- in their tooltips. Other files add a tab's panel and refresh with RB.AddInspectorTab.

local RB = RetailBrowser
local Layout = RB.Layout

local TAB_HEIGHT = 26
local TAB_GAP = 2
local PANEL_MIN_HEIGHT = 160

local strip = RB.inspectorStrip
local tabs = {}
RB.inspectorTabs = tabs

local function CreateTabButton(key)
    local button = RB.CreateSmallTab(strip, TAB_HEIGHT)
    button:SetScript("OnClick", function()
        PlaySound("igCharacterInfoTab")
        RB.ShowInspectorTab(key)
    end)
    RB.AttachTip(button, "tab_" .. key)
    return button
end

-- A tab: its panel (scrolled under the preview on Overview), refresh(d), and opts: count (function(d): the number
-- after its name), minHeight (a number or a function; the panel scrolls rather than shrink below it).
function RB.AddInspectorTab(key, panel, refresh, opts)
    opts = opts or {}
    tabs[key] = { key = key, button = CreateTabButton(key), panel = panel, refresh = refresh, count = opts.count,
        minHeight = opts.minHeight or PANEL_MIN_HEIGHT }
    panel:SetParent(RB.inspectorContent)
    panel:Hide()
end

function RB.InspectorTabShown(key, kind)
    for _, shown in ipairs(RB.InspectorTabsFor(kind)) do
        if shown == key then
            return tabs[key] ~= nil
        end
    end
    return false
end

-- A tab's name, short name and count, measured in its font for Layout.FitTabs.
local function MeasureTab(tab, kind)
    local text = tab.button.text
    local name, short = RB.InspectorTabLabel(tab.key, kind), RB.InspectorTabShort(tab.key, kind)
    local count = tab.count and tab.count(RB.details) or 0
    local item = { tab = tab, name = name, short = short, count = count > 0 and count or nil }
    text:SetText(name)
    item.full = text:GetStringWidth()
    text:SetText(Layout.TabText(name, item.count))
    item.extra = text:GetStringWidth() - item.full
    if short then
        text:SetText(short)
        item.shortWidth = text:GetStringWidth()
    end
    return item
end

local function PlaceTab(item, x, fit)
    local button = item.tab.button
    local useShort = fit.short and item.short
    button.text:SetText(Layout.TabText(useShort and item.short or item.name, item.count))
    button:SetWidth((useShort and item.shortWidth or item.full) + item.extra + fit.padding)
    button:ClearAllPoints()
    button:SetPoint("BOTTOMLEFT", strip, "BOTTOMLEFT", x, 0)
    RB.PaintSmallTab(button, item.tab.key == RB.inspectorTab)
    return button:GetWidth()
end

-- The shown kind's tabs on one row in its order; returns the strip's height.
function RB.LayOutInspectorTabs(width)
    local kind = RB.details and RB.details.kind
    for key, tab in pairs(tabs) do
        RB.Shown(tab.button, RB.InspectorTabShown(key, kind))
    end
    local items, measured = {}, {}
    for _, key in ipairs(RB.InspectorTabsFor(kind)) do
        if tabs[key] then
            local item = MeasureTab(tabs[key], kind)
            items[#items + 1] = item
            measured[#items] = { full = item.full, short = item.shortWidth, extra = item.extra }
        end
    end
    local fit = Layout.FitTabs(measured, width, TAB_GAP)
    local x = 0
    for _, item in ipairs(items) do
        x = x + PlaceTab(item, x, fit) + TAB_GAP
    end
    strip:SetHeight(TAB_HEIGHT)
    return TAB_HEIGHT
end
