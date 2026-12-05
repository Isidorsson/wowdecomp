-- The inspector, the right column on the dialog body: the shown entry's name (coloured by quality or rank) with the
-- favourite star and a dim line of facts, the small top tabs (InspectorTabs.lua), an opaque notice when an installed
-- display row wins, then the open tab: on Overview the 3D preview (Preview.lua) above its scrolling panel, on the
-- other tabs the panel alone. The action bar is pinned at the bottom (Actions.lua). The splitter on its left edge (or
-- Ctrl+Left / Ctrl+Right) sets its width, 560 px by default, at least 420, saved per character.

local RB = RetailBrowser
local T = RB.THEME
local Layout = RB.Layout

local HEADER_HEIGHT = 46
local STAR_SIZE = 20
local STAR_OFF_ALPHA = 0.45
local WARN_PADDING = 4
local GAP = 6
local PREVIEW_HEIGHT = 300
local PANEL_MIN_HEIGHT = 160
local SCROLLBAR_SPACE = 22
local SPLITTER_LINE = 2
local SPLITTER_LINE_INSET = 40

local inspector = CreateFrame("Frame", nil, RB.inspectorCol)
inspector:SetPoint("TOPRIGHT", RB.inspectorCol, "TOPRIGHT")
inspector:SetPoint("BOTTOMRIGHT", RB.inspectorCol, "BOTTOMRIGHT")
inspector:SetWidth(Layout.INSPECTOR_DEFAULT)
inspector:EnableMouse(true)
-- A click on the inspector gives the grid the keys (Keys.lua), so its letter keys work on what it shows.
inspector:SetScript("OnMouseDown", function() RB.FocusGrid() end)

local heading = RB.CreateText(inspector, "GameFontNormalLarge")
local star = CreateFrame("Button", nil, inspector)
star:SetSize(STAR_SIZE, STAR_SIZE)
star:SetPoint("TOPRIGHT", 0, -2)
star.icon = star:CreateTexture(nil, "ARTWORK")
star.icon:SetAllPoints()
RB.SetAtlas(star.icon, "PetJournal-FavoritesIcon")
star:SetScript("OnClick", function() RB.RunAction("favourite") end)
RB.AttachTip(star, "action_favourite")
star:Hide()

function RB.RefreshStar()
    local d = RB.details
    RB.Shown(star, d)
    local on = d and RB.IsFavourite(d.kind, d.id)
    star.icon:SetDesaturated(not on)
    -- A desaturated texture ignores its vertex colour on this client, so the grey star is the gold one, faded.
    star:SetAlpha(on and 1 or STAR_OFF_ALPHA)
end

heading:SetPoint("TOPLEFT", 0, -4)
heading:SetPoint("RIGHT", star, "LEFT", -6, 0)
local subline = RB.CreateText(inspector, "RetailBrowserLabelFont")
subline:SetPoint("TOPLEFT", heading, "BOTTOMLEFT", 0, -4)
subline:SetPoint("RIGHT", 0, 0)

RB.inspectorStrip = CreateFrame("Frame", nil, inspector)
RB.inspectorStrip:SetPoint("TOPLEFT", 0, -HEADER_HEIGHT)
RB.inspectorStrip:SetPoint("TOPRIGHT", 0, -HEADER_HEIGHT)
local stripLine = RB.CreateFill(RB.inspectorStrip, "BORDER", T.border)
stripLine:ClearAllPoints()
stripLine:SetPoint("TOPLEFT", RB.inspectorStrip, "BOTTOMLEFT")
stripLine:SetPoint("TOPRIGHT", RB.inspectorStrip, "BOTTOMRIGHT")
stripLine:SetHeight(1)

local warning = CreateFrame("Frame", nil, inspector)
warning:SetPoint("TOPLEFT", RB.inspectorStrip, "BOTTOMLEFT", 0, -GAP)
warning:SetPoint("TOPRIGHT", RB.inspectorStrip, "BOTTOMRIGHT", 0, -GAP)
RB.CreateFill(warning, "BACKGROUND", T.warning)
-- Wraps to the inspector's width; the band grows to fit it (LayOutInspector).
local warningText = RB.CreateText(warning, "RetailBrowserSmallFont")
warningText:SetPoint("TOPLEFT", 6, -WARN_PADDING)
RB.SetColor(warningText, T.warningText)
warning:Hide()

RB.inspectorActionsSlot = CreateFrame("Frame", nil, inspector)
RB.inspectorActionsSlot:SetPoint("BOTTOMLEFT")
RB.inspectorActionsSlot:SetPoint("BOTTOMRIGHT")

-- The preview stays out of the scroll frame: a model inside one draws at the wrong place on this client. It is shown
-- on Overview only.
RB.inspectorPreviewSlot = CreateFrame("Frame", nil, inspector)
RB.inspectorPreviewSlot:SetHeight(PREVIEW_HEIGHT)
local scroll = CreateFrame("ScrollFrame", "RetailBrowserInspectorScroll", inspector, "UIPanelScrollFrameTemplate")
local scrollBar = RetailBrowserInspectorScrollScrollBar
RB.inspectorContent = CreateFrame("Frame", nil, scroll)
RB.inspectorContent:SetSize(1, 1)
scroll:SetScrollChild(RB.inspectorContent)
scroll:HookScript("OnScrollRangeChanged", function(_, _, yRange)
    RB.Shown(scrollBar, (yRange or 0) > 0.5)
end)

RB.inspectorTab = "overview"

local function MinHeight(tab)
    local minHeight = tab and tab.minHeight or PANEL_MIN_HEIGHT
    return type(minHeight) == "function" and minHeight() or minHeight
end

-- The open tab between the strip (and notice) and the actions: on Overview the preview, then the scrolling panel,
-- which fills what is left or scrolls past its minimum height.
local function LayOutContent(top, bottom, width)
    local preview = RB.inspectorPreviewSlot
    local withPreview = RB.inspectorTab == "overview"
    local previewSpace = withPreview and PREVIEW_HEIGHT + GAP or 0
    RB.Shown(preview, withPreview)
    preview:ClearAllPoints()
    preview:SetPoint("TOPLEFT", 0, -top)
    preview:SetPoint("TOPRIGHT", 0, -top)
    scroll:ClearAllPoints()
    scroll:SetPoint("TOPLEFT", 0, -top - previewSpace)
    scroll:SetPoint("BOTTOMRIGHT", -SCROLLBAR_SPACE, bottom)
    local viewWidth = width - SCROLLBAR_SPACE
    local minHeight = MinHeight(RB.inspectorTabs[RB.inspectorTab])
    local panelHeight = math.max(RB.ColumnHeight() - top - previewSpace - bottom, minHeight)
    RB.inspectorContent:SetSize(viewWidth, panelHeight)
    for _, other in pairs(RB.inspectorTabs) do
        other.panel:ClearAllPoints()
        other.panel:SetPoint("TOPLEFT", RB.inspectorContent, "TOPLEFT", 0, 0)
        other.panel:SetSize(viewWidth, panelHeight)
    end
end

local function LayOutInspector()
    local width = RB.InspectorWidth()
    inspector:SetWidth(width)
    local top = HEADER_HEIGHT + RB.LayOutInspectorTabs(width) + GAP
    if warning:IsShown() then
        warningText:SetWidth(width - 12)
        warning:SetHeight(warningText:GetStringHeight() + 2 * WARN_PADDING)
        top = top + warning:GetHeight() + GAP
    end
    local actionsHeight = RB.LayOutActions(width)
    RB.inspectorActionsSlot:SetHeight(math.max(1, actionsHeight))
    LayOutContent(top, actionsHeight + GAP, width)
end

local function ShowPanels()
    for key, other in pairs(RB.inspectorTabs) do
        RB.Shown(other.panel, key == RB.inspectorTab)
    end
end

function RB.ShowInspectorTab(key)
    if not RB.InspectorTabShown(key, RB.details and RB.details.kind) then
        return
    end
    RB.inspectorTab = key
    ShowPanels()
    scrollBar:SetValue(0)
    LayOutInspector()
    RB.inspectorTabs[key].refresh(RB.details)
end

-- The notice when the picked display's installed DBC row wins over the retail one.
local function RefreshWarning(d)
    local text = RB.WarningText(d)
    warningText:SetText(text or "")
    RB.Shown(warning, text)
end

-- Everything that shows the picked display: the notice, the open tab, the picker, the actions.
function RB.RefreshInspector()
    local d = RB.details
    RefreshWarning(d)
    LayOutInspector()
    RB.inspectorTabs[RB.inspectorTab].refresh(d)
    RB.RefreshPicker()
    RB.UpdateActions()
end

function RB.PickDisplay(index)
    local d = RB.details
    if d and RB.Pick(d, index) then
        RB.RefreshInspector()
        RB.Prefetch(d.kind, d.id)
        RB.SchedulePreview(true)
        RB.ScheduleBuild()
    end
end

function RB.StepPick(step)
    local d = RB.details
    local _, index = RB.Picked(d)
    local count = #RB.PickList(d)
    if count > 0 then
        RB.PickDisplay((index - 1 + step) % count + 1)
    end
end

local function HeadingColor(d)
    if d.kind == "item" then
        return RB.QualityColor(d.quality)
    elseif d.kind == "creature" then
        return RB.RankColor(RB.RankGroup(d.classification))
    end
    return T.text[1], T.text[2], T.text[3]
end

subline:SetText("Pick a row in the list.")

-- Shows an entry: its tab stays when the kind has it, else Overview.
function RB.ShowDetails(kind, id, now)
    local d, err = RB.DetailsOf(kind, id)
    if not d then
        RB.SetStatus(RB.Colored(tostring(err), T.bad))
        return
    end
    -- Another kind lays out other sections: start them from the top.
    if not RB.details or RB.details.kind ~= d.kind then
        scrollBar:SetValue(0)
    end
    RB.details = d
    if not (RB.pick and RB.pick.owner == d) then
        RB.pick = nil
    end
    heading:SetText(d.name or "")
    heading:SetTextColor(HeadingColor(d))
    subline:SetText(RB.HeaderFacts(d))
    if not RB.InspectorTabShown(RB.inspectorTab, d.kind) then
        RB.inspectorTab = "overview"
    end
    ShowPanels()
    RB.RefreshStar()
    RB.RefreshInspector()
    RB.Prefetch(kind, id)
    RB.SchedulePreview(now)
    RB.ScheduleBuild()
end

RB.LayOutInspector = LayOutInspector
RB.OnColumnsResized(LayOutInspector)

-- The splitter: a grip in the gap left of the inspector; dragging it left widens the inspector.
local splitter = CreateFrame("Frame", nil, RB.inspectorCol)
splitter:SetFrameLevel(inspector:GetFrameLevel() + 5)
splitter:SetPoint("TOPRIGHT", inspector, "TOPLEFT", 0, 0)
splitter:SetPoint("BOTTOMRIGHT", inspector, "BOTTOMLEFT", 0, 0)
splitter:SetWidth(Layout.GAP)
splitter:EnableMouse(true)

local line = splitter:CreateTexture(nil, "ARTWORK")
line:SetTexture("Interface\\ChatFrame\\ChatFrameBackground")
line:SetPoint("TOP", 0, -SPLITTER_LINE_INSET)
line:SetPoint("BOTTOM", 0, SPLITTER_LINE_INSET)
line:SetWidth(SPLITTER_LINE)
RB.SetVertex(line, T.borderDim)

local function CursorX()
    local x = GetCursorPosition()
    return x / splitter:GetEffectiveScale()
end

splitter:SetScript("OnEnter", function()
    RB.SetVertex(line, T.accent)
    SetCursor("UI-Cursor-Size")
end)
splitter:SetScript("OnLeave", function(self)
    if not self.dragging then
        RB.SetVertex(line, T.borderDim)
    end
    ResetCursor()
end)
RB.AttachTip(splitter, "splitter")

splitter:SetScript("OnMouseDown", function(self)
    self.dragging = { x = CursorX(), width = RB.InspectorWidth() }
end)
splitter:SetScript("OnMouseUp", function(self)
    self.dragging = nil
    RB.SetInspectorWidth(RB.InspectorWidth())
    if not MouseIsOver(self) then
        RB.SetVertex(line, T.borderDim)
    end
end)
splitter:SetScript("OnUpdate", function(self)
    local drag = self.dragging
    if drag then
        RB.SetInspectorWidth(drag.width + (drag.x - CursorX()), true)
    end
end)
