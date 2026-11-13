-- Widget helpers: panels (retail insets, Kit.lua), the retail red buttons with a primary variant and an on state,
-- flat input wells with a gold focus border, and the grouped choice menu. Colours come from Theme.lua.

local RB = RetailBrowser
local T = RB.THEME

-- Choices per menu level before they are grouped into submenus (3.3.5 lists 24 buttons a level, Any is one).
local DROPDOWN_GROUP = 23
-- UIDropDownMenuTemplate's own arrow button art.
local CHOICE_ARROW = "Interface\\ChatFrame\\UI-ChatIcon-ScrollDown-Up"
local CHOICE_ARROW_SIZE = 16
RB.EDGE_INSET = 4

-- The hover preview card: a tooltip edge.
RB.PANEL_BACKDROP = {
    bgFile = "Interface\\ChatFrame\\ChatFrameBackground",
    edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
    tile = true, tileSize = 16, edgeSize = 12,
    insets = { left = 3, right = 3, top = 3, bottom = 3 },
}
-- A solid fill with a 1 px border: buttons and input wells.
RB.FLAT_BACKDROP = {
    bgFile = "Interface\\Buttons\\WHITE8X8",
    edgeFile = "Interface\\Buttons\\WHITE8X8",
    edgeSize = 1,
    insets = { left = 1, right = 1, top = 1, bottom = 1 },
}

local function MakeFont(name, file, size, color)
    local font = CreateFont(name)
    font:SetFont(file, size, "")
    font:SetTextColor(color[1], color[2], color[3])
    return font
end
MakeFont("RetailBrowserGridFont", "Fonts\\ARIALN.TTF", 11, T.text)
MakeFont("RetailBrowserHeadFont", "Fonts\\FRIZQT__.TTF", 10, T.title)
MakeFont("RetailBrowserSmallFont", "Fonts\\ARIALN.TTF", 10, T.text)
MakeFont("RetailBrowserLabelFont", "Fonts\\ARIALN.TTF", 10, T.label)
MakeFont("RetailBrowserValueFont", "Fonts\\ARIALN.TTF", 11, T.value)
MakeFont("RetailBrowserButtonFont", "Fonts\\ARIALN.TTF", 11, T.text)

-- A retail inset (Kit.lua): style "panel" is marble, a well or band is the dark well colour.
function RB.CreatePanel(parent, style)
    local panel = CreateFrame("Frame", nil, parent)
    RB.PaintInset(panel, (style or "panel") == "panel" and "marble" or nil)
    return panel
end

function RB.CreateText(parent, font, justify)
    local text = parent:CreateFontString(nil, "OVERLAY", font or "RetailBrowserSmallFont")
    text:SetJustifyH(justify or "LEFT")
    return text
end

-- A solid fill in a theme colour (show and hide it; SetAlpha would overwrite the vertex alpha).
function RB.CreateFill(parent, layer, color)
    local fill = parent:CreateTexture(nil, layer or "BACKGROUND")
    fill:SetTexture("Interface\\ChatFrame\\ChatFrameBackground")
    RB.SetVertex(fill, color)
    fill:SetAllPoints()
    return fill
end

-- The additive soft gold highlight of rows and list entries.
function RB.SetHoverHighlight(button)
    local glow = button:CreateTexture(nil, "HIGHLIGHT")
    glow:SetTexture("Interface\\ChatFrame\\ChatFrameBackground")
    RB.SetVertex(glow, T.hover)
    glow:SetBlendMode("ADD")
    glow:SetAllPoints()
    button:SetHighlightTexture(glow)
end

local BUTTON_PADDING = 7

-- The state a button draws: disabled, pressed, on (a set toggle), hover or normal.
local function ButtonState(button)
    if not button.enabled then
        return "disabled"
    elseif button.pressed then
        return "pressed"
    elseif button.on then
        return "on"
    elseif button.hovered then
        return "hover"
    end
    return "normal"
end

local function PaintButton(button)
    local style = RB.ButtonStyle(button.variant, ButtonState(button))
    RB.PaintButtonSlices(button, style)
    button.label:SetFontObject(style.font)
    RB.SetColor(button.hint, button.enabled and T.label or T.disabled)
end

-- The label; a trailing RB.Key hint goes to the right edge in the label colour, the text to the left. Without one the
-- text is centred.
local function SetLabel(button, text)
    local main, hint = RB.SplitKeyHint(text or "")
    button.label:SetText(main)
    button.hint:SetText(hint or "")
    button.label:ClearAllPoints()
    button.label:SetPoint("LEFT", BUTTON_PADDING, 0)
    if hint then
        button.label:SetPoint("RIGHT", button.hint, "LEFT", -4, 0)
        button.label:SetJustifyH("LEFT")
    else
        button.label:SetPoint("RIGHT", -BUTTON_PADDING, 0)
        button.label:SetJustifyH("CENTER")
    end
end

local function SetFlag(key)
    return function(button, on)
        button[key] = on and true or false
        PaintButton(button)
    end
end

local SetOn, SetHovered, SetPressed = SetFlag("on"), SetFlag("hovered"), SetFlag("pressed")

local function SetEnabled(button, on)
    if on then button:Enable() else button:Disable() end
    button.enabled = on and true or false
    PaintButton(button)
end

-- "normal" (the red button), "primary" (the main action of the shown kind) or "confirm" (the go-ahead): the last two
-- are the gold-rimmed button.
local function SetVariant(button, variant)
    button.variant = variant
    PaintButton(button)
end

local function SetPrimary(button, primary)
    SetVariant(button, primary and "primary" or "normal")
end

-- A retail red button (Kit.lua slices): SetLabel, SetOn (toggles, scopes, active chips), SetEnabled, SetPrimary,
-- SetVariant.
function RB.CreateButton(parent, text, width, height, onClick)
    local button = CreateFrame("Button", nil, parent)
    button:SetSize(width, height or 20)
    RB.CreateButtonSlices(button)
    button.label = RB.CreateText(button, "GameFontNormalSmall", "CENTER")
    button.hint = RB.CreateText(button, "RetailBrowserLabelFont", "RIGHT")
    button.hint:SetPoint("RIGHT", -BUTTON_PADDING, 0)
    button.variant, button.enabled = "normal", true
    button.SetLabel, button.SetOn, button.SetEnabled, button.SetPrimary = SetLabel, SetOn, SetEnabled, SetPrimary
    button.SetVariant = SetVariant
    button:SetScript("OnClick", onClick)
    button:SetScript("OnEnter", function(self) SetHovered(self, true) end)
    button:SetScript("OnLeave", function(self) SetHovered(self, false) end)
    button:SetScript("OnMouseDown", function(self) if self.enabled then SetPressed(self, true) end end)
    button:SetScript("OnMouseUp", function(self) SetPressed(self, false) end)
    button:SetScript("OnHide", function(self) self.hovered, self.pressed = false, false; PaintButton(self) end)
    button:SetScript("OnSizeChanged", PaintButton)
    SetLabel(button, text)
    PaintButton(button)
    return button
end

-- A box's placeholder: grey text over an empty box, hidden while it has focus or text (3.3.5 has no placeholder).
function RB.RefreshHint(box)
    RB.Shown(box.hint, box:GetText() == "" and not box:HasFocus())
end

function RB.SetHint(box, text)
    box.hint:SetText(text or "")
    RB.RefreshHint(box)
end

local function WellFocus(self)
    RB.SetBorder(self, T.inputFocus)
    if self.hint then self.hint:Hide() end
end

local function WellBlur(self)
    RB.SetBorder(self, self.edgeColor or T.inputBorder)
    if self.hint then RB.RefreshHint(self) end
end

-- The state colour of a well's border (dim, active, invalid); focus draws it teal meanwhile.
function RB.SetWellEdge(well, color)
    well.edgeColor = color
    if not (well.HasFocus and well:HasFocus()) then
        RB.SetBorder(well, color)
    end
end

local function MakeWell(frame)
    frame:SetBackdrop(RB.FLAT_BACKDROP)
    RB.SetBack(frame, T.input)
    RB.SetBorder(frame, T.inputBorder)
end

-- A dark input well for the Filters panel's cells and the Build options; HookScript its focus events.
function RB.CreateCellBox(parent, name)
    local box = CreateFrame("EditBox", name, parent)
    box:SetHeight(16)
    box:SetAutoFocus(false)
    box:SetFontObject(RetailBrowserSmallFont)
    box:SetTextInsets(4, 4, 0, 0)
    MakeWell(box)
    box:SetScript("OnEditFocusGained", WellFocus)
    box:SetScript("OnEditFocusLost", WellBlur)
    box.hint = RB.CreateText(box, "RetailBrowserSmallFont")
    box.hint:SetPoint("LEFT", 5, 0)
    box.hint:SetPoint("RIGHT", -4, 0)
    box.hint:SetHeight(14)
    RB.SetColor(box.hint, T.disabled)
    return box
end

-- An input-well button for choices (it opens the choice menu), with the stock dropdown arrow at its right end.
function RB.CreateChoiceButton(parent, width, onClick)
    local button = CreateFrame("Button", nil, parent)
    button:SetSize(width, 16)
    MakeWell(button)
    button.arrow = button:CreateTexture(nil, "ARTWORK")
    button.arrow:SetTexture(CHOICE_ARROW)
    button.arrow:SetSize(CHOICE_ARROW_SIZE, CHOICE_ARROW_SIZE)
    button.arrow:SetPoint("RIGHT", -1, 0)
    button.label = RB.CreateText(button, "RetailBrowserSmallFont")
    button.label:SetPoint("LEFT", 5, 0)
    button.label:SetPoint("RIGHT", button.arrow, "LEFT", -2, 0)
    RB.SetHoverHighlight(button)
    button:SetScript("OnClick", function(self, ...)
        if self.enabled ~= false then onClick(self, ...) end
    end)
    button.SetLabel = function(self, text) self.label:SetText(text) end
    -- Off: the label in the disabled colour and clicks ignored. The button stays enabled, so its tooltip still says why
    -- (a disabled button gets no OnEnter).
    button.SetEnabled = function(self, on)
        self.enabled = on and true or false
        RB.SetColor(self.label, on and T.text or T.disabled)
    end
    return button
end

local function AddChoice(menu, choice, level)
    local info = UIDropDownMenu_CreateInfo()
    info.text = choice[2]
    info.checked = menu.value == choice[1] and (choice[3] == nil or choice[3] == menu.valueKey)
    info.func = function()
        CloseDropDownMenus()
        menu.onPick(choice[1], choice[2], choice[3])
    end
    UIDropDownMenu_AddButton(info, level)
end

-- Up to DROPDOWN_GROUP choices are listed; more are grouped in submenus named by their first and last choice. The nil
-- choice (named anyText, else Any; none when anyText is false) comes first. A choice may name its own filter key as its
-- third value.
local function InitializeMenu(menu, level)
    level = level or 1
    local choices = menu.choices or {}
    if level > 1 then
        local group = UIDROPDOWNMENU_MENU_VALUE
        for i = (group - 1) * DROPDOWN_GROUP + 1, math.min(group * DROPDOWN_GROUP, #choices) do
            AddChoice(menu, choices[i], level)
        end
        return
    end
    if menu.anyText ~= false then
        AddChoice(menu, { nil, menu.anyText or "Any" }, level)
    end
    if #choices <= DROPDOWN_GROUP then
        for _, choice in ipairs(choices) do
            AddChoice(menu, choice, level)
        end
        return
    end
    for group = 1, math.ceil(#choices / DROPDOWN_GROUP) do
        local first = choices[(group - 1) * DROPDOWN_GROUP + 1]
        local last = choices[math.min(group * DROPDOWN_GROUP, #choices)]
        local info = UIDropDownMenu_CreateInfo()
        info.text = first[2] .. " - " .. last[2]
        info.hasArrow = true
        info.notCheckable = true
        info.value = group
        UIDropDownMenu_AddButton(info, level)
    end
end

-- One shared menu for every choice cell: onPick(value, text, key) gets the choice.
local choiceMenu = CreateFrame("Frame", "RetailBrowserChoiceMenu", UIParent, "UIDropDownMenuTemplate")
choiceMenu.displayMode = "MENU"
UIDropDownMenu_Initialize(choiceMenu, InitializeMenu, "MENU")

function RB.ShowChoiceMenu(anchor, choices, value, valueKey, onPick, anyText)
    choiceMenu.choices, choiceMenu.value, choiceMenu.valueKey, choiceMenu.onPick = choices, value, valueKey, onPick
    choiceMenu.anyText = anyText
    ToggleDropDownMenu(1, nil, choiceMenu, anchor, 0, 0)
end

function RB.Shown(region, shown)
    if shown then region:Show() else region:Hide() end
end
