-- The browser window, the shell of the Ledger layout: about 1280x800 (40 px inside a smaller screen), resizable from
-- its corner grip down to 1100x600, moved by its title bar, its place and size saved per character and kept on
-- screen (with the bottom tabs, Tabs.lua, that hang below it). It is drawn at scale 1 for everyone (an old saved scale
-- is ignored). Under the title bar a page: browse (the main column with the search row, the Filters panel, the chips,
-- the list and its footer, and the inspector, Inspector.lua) or build (the Build SQL page, BuildPage.lua); under the
-- page the status bar (StatusBar.lua). Layout.lua does the maths.

local RB = RetailBrowser
local T = RB.THEME
local Layout = RB.Layout

RB.LAYOUT = {
    rowHeight = 38, searchHeight = 24, queryHeight = 22, bulkHeight = 24, statusHeight = 20, statusBottom = 6,
}
local L = RB.LAYOUT
-- The columns start under the portrait ring, which overhangs the top-left corner (Kit.lua).
local TITLE_SPACE = 62
-- The status bar sits under the columns, above the frame's bottom rail.
local BOTTOM_SPACE = L.statusBottom + L.statusHeight + 4
-- The bottom tabs hang about this far below the frame (an active tab's art reaches 37 px below it, Tabs.lua).
local TAB_HANG = 40
local TITLE_BAR_LEFT, TITLE_BAR_RIGHT, TITLE_BAR_HEIGHT = 58, -28, 22
local PORTRAIT_ICON = "Interface\\Icons\\INV_Misc_Book_11"
local DEFAULT_WIDTH, DEFAULT_HEIGHT = 1280, 800
local MIN_WIDTH, MIN_HEIGHT = 1100, 600
local SCREEN_MARGIN = 40
local DEFAULT_X, DEFAULT_TOP = -14, 134

local frame = CreateFrame("Frame", "RetailBrowserFrame", UIParent)
RB.frame = frame
frame:SetSize(DEFAULT_WIDTH, DEFAULT_HEIGHT)
local portrait = RB.PaintWindowChrome(frame)
SetPortraitToTexture(portrait, PORTRAIT_ICON)
frame:SetToplevel(true)
frame:SetFrameStrata("DIALOG")
frame:EnableMouse(true)
frame:SetMovable(true)
frame:SetResizable(true)
frame:SetMinResize(MIN_WIDTH, MIN_HEIGHT)
frame:SetClampedToScreen(true)
-- The clamp rect takes in the portrait ring over the top-left corner and the tabs under the frame.
frame:SetClampRectInsets(RB.CHROME.ringLeft, 0, RB.CHROME.ringTop, -TAB_HANG)
frame:Hide()

-- Esc closes the window through UISpecialFrames, except on the Build page, which it takes back to the list first
-- (RB.BuildEscape): the game hides this stand-in, shown while the window is, and the stand-in decides.
local escape = CreateFrame("Frame", "RetailBrowserEscape", UIParent)
escape:Hide()
escape:SetScript("OnHide", function(self)
    -- Still flagged shown: only its parent hid (Alt+Z), which is no Esc.
    if self:IsShown() or not frame:IsShown() then
        return
    end
    if RB.page == "build" then
        RB.BuildEscape()
        self:Show()
    else
        frame:Hide()
    end
end)
tinsert(UISpecialFrames, "RetailBrowserEscape")

-- Title bar, over the title strip right of the portrait: drag it to move the window.
local titleBar = CreateFrame("Frame", nil, frame)
titleBar:SetPoint("TOPLEFT", TITLE_BAR_LEFT, 0)
titleBar:SetPoint("TOPRIGHT", TITLE_BAR_RIGHT, 0)
titleBar:SetHeight(TITLE_BAR_HEIGHT)
titleBar:EnableMouse(true)
titleBar:RegisterForDrag("LeftButton")
titleBar:SetScript("OnDragStart", function() frame:StartMoving() end)
titleBar:SetScript("OnDragStop", function()
    frame:StopMovingOrSizing()
    RB.SaveWindowPlace()
end)

local title = RB.CreateText(titleBar, "GameFontNormal", "CENTER")
title:SetPoint("TOP", frame, "TOP", 0, -5)
title:SetText("Retail Browser")
local close = RB.CreateCloseButton(frame, function() frame:Hide() end)
close:SetPoint("TOPRIGHT", 1, 1)
RB.AttachTip(close, "close")

-- The two columns. The inspector takes its width from Layout; the main column takes the rest.
local function Column()
    local column = CreateFrame("Frame", nil, frame)
    column:SetPoint("TOP", 0, -TITLE_SPACE)
    column:SetPoint("BOTTOM", 0, BOTTOM_SPACE)
    return column
end
RB.mainCol, RB.inspectorCol = Column(), Column()
RB.inspectorCol:SetPoint("RIGHT", -Layout.PAD, 0)
RB.mainCol:SetPoint("LEFT", Layout.PAD, 0)
RB.mainCol:SetPoint("RIGHT", RB.inspectorCol, "LEFT", -Layout.GAP, 0)
-- The build page takes the place of the main column and the inspector.
RB.buildCol = Column()
RB.buildCol:SetPoint("LEFT", Layout.PAD, 0)
RB.buildCol:SetPoint("RIGHT", -Layout.PAD, 0)
RB.buildCol:Hide()
RB.page = "browse"

-- page: "browse" (the grid and the inspector) or "build" (the Build SQL page).
function RB.ShowPage(page)
    RB.page = page
    local build = page == "build"
    RB.Shown(RB.mainCol, not build)
    RB.Shown(RB.inspectorCol, not build)
    RB.Shown(RB.buildCol, build)
    if RB.RefreshTabs then
        RB.RefreshTabs()
    end
end

-- The columns' height, from the window's (anchored sizes can lag a frame behind a resize).
function RB.ColumnHeight()
    return frame:GetHeight() - TITLE_SPACE - BOTTOM_SPACE
end

-- The main column's width, from the window's (anchored sizes lag a frame behind a resize).
function RB.MainWidth()
    return frame:GetWidth() - Layout.ColumnsChrome() - RB.InspectorWidth()
end

-- The inspector's set width (the splitter, saved per character), within what this window allows.
function RB.InspectorWidth()
    return Layout.InspectorWidth(RB.inspectorWidth or RB.CharSetting("inspectorWidth"), frame:GetWidth())
end

-- Sets the splitter (saved unless dragging, which saves on release).
function RB.SetInspectorWidth(width, unsaved)
    RB.inspectorWidth = Layout.InspectorWidth(width, frame:GetWidth())
    if not unsaved then
        RB.SetCharSetting("inspectorWidth", RB.inspectorWidth)
    end
    RB.LayOutColumns()
end

function RB.StepInspector(delta)
    RB.SetInspectorWidth(Layout.StepInspector(RB.InspectorWidth(), delta, frame:GetWidth()))
end

-- Other files follow the columns (the tabs, grid rows and columns, the inspector), in load order.
local columnListeners = {}
function RB.OnColumnsResized(listener)
    columnListeners[#columnListeners + 1] = listener
end

-- Column widths for the window's width.
function RB.LayOutColumns()
    RB.inspectorCol:SetWidth(RB.InspectorWidth())
    for _, listener in ipairs(columnListeners) do
        listener()
    end
end

-- Size and place: the saved size (default about 1280x800) within the screen less its margins; offsets of TOPRIGHT
-- from UIParent's TOPRIGHT, in UIParent units.
local function ScreenSize()
    return UIParent:GetWidth(), UIParent:GetHeight()
end

local function WindowSize()
    local screenWidth, screenHeight = ScreenSize()
    local maxWidth, maxHeight = screenWidth - 2 * SCREEN_MARGIN, screenHeight - 2 * SCREEN_MARGIN
    local width = math.min(RB.CharSetting("width", DEFAULT_WIDTH), maxWidth)
    local height = math.min(RB.CharSetting("height", DEFAULT_HEIGHT), maxHeight)
    return math.max(width, math.min(MIN_WIDTH, maxWidth)), math.max(height, math.min(MIN_HEIGHT, maxHeight))
end

function RB.SaveWindowPlace()
    RB.SetCharSetting("x", frame:GetRight() - UIParent:GetRight())
    RB.SetCharSetting("y", frame:GetTop() - UIParent:GetTop())
end

local function DefaultY(height)
    local _, screenHeight = ScreenSize()
    return -math.min(DEFAULT_TOP, math.max(SCREEN_MARGIN, screenHeight - height - SCREEN_MARGIN))
end

local function PlaceWindow()
    frame:SetScale(1)
    local width, height = WindowSize()
    frame:SetSize(width, height)
    frame:SetMaxResize(ScreenSize())
    frame:ClearAllPoints()
    frame:SetPoint("TOPRIGHT", UIParent, "TOPRIGHT", RB.CharSetting("x", DEFAULT_X), RB.CharSetting("y", DefaultY(height)))
end

-- The corner grip, inside the bottom-right metal corner, above the inspector and the status bar.
local GRIP_SIZE, GRIP_INSET = 16, 5
local grip = CreateFrame("Button", nil, frame)
grip:SetSize(GRIP_SIZE, GRIP_SIZE)
grip:SetPoint("BOTTOMRIGHT", -GRIP_INSET, GRIP_INSET)
RB.GRIP_REACH = GRIP_INSET + GRIP_SIZE
grip:SetFrameLevel(frame:GetFrameLevel() + 60)
grip:SetNormalTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Up")
grip:SetHighlightTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Highlight")
grip:SetPushedTexture("Interface\\ChatFrame\\UI-ChatIM-SizeGrabber-Down")
RB.SetVertex(grip:GetNormalTexture(), T.label)
RB.SetVertex(grip:GetHighlightTexture(), T.accent)
RB.SetVertex(grip:GetPushedTexture(), T.accent)
grip:SetScript("OnMouseDown", function() frame:StartSizing("BOTTOMRIGHT") end)
RB.AttachTip(grip, "grip")
grip:SetScript("OnMouseUp", function()
    frame:StopMovingOrSizing()
    RB.SetCharSetting("width", math.floor(frame:GetWidth() + 0.5))
    RB.SetCharSetting("height", math.floor(frame:GetHeight() + 0.5))
    RB.SaveWindowPlace()
end)

frame:SetScript("OnSizeChanged", function() RB.LayOutColumns() end)

frame:SetScript("OnHide", function() escape:Hide() end)

frame:SetScript("OnShow", function()
    escape:Show()
    PlaceWindow()
    RB.LayOutColumns()
    if RB.OnWindowShown then
        RB.OnWindowShown()
    end
end)

-- The window, the bottom tabs under it and an open dropdown menu (the More menu, a choice menu) count as the browser.
function RB.MouseOverWindow()
    local menu = DropDownList1
    return frame:IsMouseOver(RB.CHROME.ringTop, -TAB_HANG, RB.CHROME.ringLeft, 0) or (menu:IsShown() and menu:IsMouseOver())
end

-- Opening leaves the keys with the game, so the player can still move; a click on the list or the inspector takes them.
function RB.Toggle()
    if frame:IsShown() then
        frame:Hide()
        return
    end
    frame:Show()
    if not RB.started then
        RB.started = true
        RB.SetKind("creature")
    end
    RB.ReleaseKeys()
end

function RetailBrowser_Toggle()
    if RB.Available() then
        RB.Toggle()
    end
end
