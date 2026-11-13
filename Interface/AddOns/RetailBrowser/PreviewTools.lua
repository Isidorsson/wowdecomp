-- The slim tool row under the inspector's preview: turn left and right (the stock rotation buttons), zoom in and out,
-- Fit, and on the right the display picker, "Display N, i of n" (RB.PickerText) between previous and next.

local RB = RetailBrowser
local T = RB.THEME

local TURN_STEP = math.pi / 8
local ICON_SIZE = 24
local BUTTON_HEIGHT = 20
local ZOOM_WIDTH = 24
local FIT_WIDTH = 40
local GAP = 2

local slot = RB.inspectorPreviewSlot
local row = CreateFrame("Frame", nil, slot)
row:SetPoint("BOTTOMLEFT")
row:SetPoint("BOTTOMRIGHT")
row:SetHeight(RB.PREVIEW_TOOLBAR)

-- A button drawn with stock art: "<path>-Up", "-Down" and, when it has one, "-Disabled".
local function ArtButton(path, highlight, onClick, tipKey)
    local button = CreateFrame("Button", nil, row)
    button:SetSize(ICON_SIZE, ICON_SIZE)
    button:SetNormalTexture(path .. "-Up")
    button:SetPushedTexture(path .. "-Down")
    button:SetHighlightTexture(highlight, "ADD")
    button:SetScript("OnClick", onClick)
    RB.AttachTip(button, tipKey)
    return button
end

local turnLeft = ArtButton("Interface\\Buttons\\UI-RotationLeft-Button", "Interface\\Buttons\\ButtonHilight-Round",
    function() RB.TurnPreview(-TURN_STEP) end, "tool_turnLeft")
turnLeft:SetPoint("LEFT", 0, 0)
local turnRight = ArtButton("Interface\\Buttons\\UI-RotationRight-Button", "Interface\\Buttons\\ButtonHilight-Round",
    function() RB.TurnPreview(TURN_STEP) end, "tool_turnRight")
turnRight:SetPoint("LEFT", turnLeft, "RIGHT", GAP, 0)

local zoomOut = RB.CreateButton(row, "-", ZOOM_WIDTH, BUTTON_HEIGHT, function() RB.ZoomPreview(-1) end)
zoomOut:SetPoint("LEFT", turnRight, "RIGHT", GAP + 4, 0)
RB.AttachTip(zoomOut, "tool_zoomOut")
local zoomIn = RB.CreateButton(row, "+", ZOOM_WIDTH, BUTTON_HEIGHT, function() RB.ZoomPreview(1) end)
zoomIn:SetPoint("LEFT", zoomOut, "RIGHT", GAP, 0)
RB.AttachTip(zoomIn, "tool_zoomIn")
local fit = RB.CreateButton(row, "Fit", FIT_WIDTH, BUTTON_HEIGHT, function() RB.FitPreview() end)
fit:SetPoint("LEFT", zoomIn, "RIGHT", GAP, 0)
RB.AttachTip(fit, "tool_fit")

local nextPick = ArtButton("Interface\\Buttons\\UI-SpellbookIcon-NextPage", "Interface\\Buttons\\UI-Common-MouseHilight",
    function() RB.StepPick(1) end, "tool_next")
nextPick:SetDisabledTexture("Interface\\Buttons\\UI-SpellbookIcon-NextPage-Disabled")
nextPick:SetPoint("RIGHT", 0, 0)
local picker = RB.CreateText(row, "RetailBrowserSmallFont", "CENTER")
picker:SetPoint("RIGHT", nextPick, "LEFT", -2, 0)
picker:SetPoint("LEFT", fit, "RIGHT", ICON_SIZE + 8, 0)
RB.SetColor(picker, T.value)
local prevPick = ArtButton("Interface\\Buttons\\UI-SpellbookIcon-PrevPage", "Interface\\Buttons\\UI-Common-MouseHilight",
    function() RB.StepPick(-1) end, "tool_prev")
prevPick:SetDisabledTexture("Interface\\Buttons\\UI-SpellbookIcon-PrevPage-Disabled")
prevPick:SetPoint("RIGHT", picker, "LEFT", -2, 0)

local function SetStepEnabled(button, on)
    if on then button:Enable() else button:Disable() end
end

-- The picked display's caption; previous and next only step when there are several.
function RB.RefreshPicker()
    local text = RB.PickerText(RB.details)
    picker:SetText(text or "")
    local several = #RB.PickList(RB.details) > 1
    SetStepEnabled(prevPick, several)
    SetStepEnabled(nextPick, several)
    RB.Shown(prevPick, text)
    RB.Shown(nextPick, text)
end
