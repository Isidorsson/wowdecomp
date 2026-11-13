-- The inspector's action bar, pinned under its content and read right to left: More, a menu of the other actions,
-- Export CSV and the checked rows' bulk actions (RB.MoreItems), Build SQL, and the kind's one primary action
-- (RB.PrimaryAction: Try on set, Morph me, Add item, or Copy id when there is no display), as wide as its label
-- (Layout.ActionButtonWidth); and the copy menu a right-click on a row opens. The registry, the menu's entries and the
-- copy choices are ActionModel.lua.

local RB = RetailBrowser
local Layout = RB.Layout

local slot = RB.inspectorActionsSlot
local BUTTON_HEIGHT = 22
local BUTTON_GAP = 4
local BUILD_WIDTH = 110
local MORE_WIDTH = 80

local primary = RB.CreateButton(slot, "", Layout.ACTION_MIN, BUTTON_HEIGHT, function(self)
    RB.RunAction(self.key)
    RB.FocusGrid()
end)
primary:SetPrimary(true)
RB.AttachTip(primary, function(self) return RB.TIPS["action_" .. (self.key or "copyId")] end)

local build = RB.CreateButton(slot, "Build SQL " .. RB.Key("B"), BUILD_WIDTH, BUTTON_HEIGHT, function()
    RB.RunAction("build")
end)
RB.AttachTip(build, "action_build")

local more = RB.CreateButton(slot, "More", MORE_WIDTH, BUTTON_HEIGHT)
more:SetPoint("BOTTOMRIGHT")
RB.AttachTip(more, "action_more")
build:SetPoint("RIGHT", more, "LEFT", -BUTTON_GAP, 0)
primary:SetPoint("RIGHT", build, "LEFT", -BUTTON_GAP, 0)

-- The More menu: a named UIDropDownMenu (3.3.5 taints an unnamed one), rebuilt from RB.MoreItems each time it opens.
local menu = CreateFrame("Frame", "RetailBrowserMoreMenu", UIParent, "UIDropDownMenuTemplate")
menu.displayMode = "MENU"

local function AddMenuItem(item)
    local info = UIDropDownMenu_CreateInfo()
    info.notCheckable = true
    if item.title then
        info.text, info.isTitle = item.title, true
    else
        info.text = item.label .. " " .. RB.Key(item.hotkey)
        info.disabled = not item.enabled
        local tip = RB.TIPS[item.tip]
        if tip then
            info.tooltipTitle, info.tooltipText, info.tooltipOnButton = tip[1], tip[2], true
        end
        info.func = function()
            CloseDropDownMenus()
            RB.RunMoreItem(item)
        end
    end
    UIDropDownMenu_AddButton(info, 1)
end

UIDropDownMenu_Initialize(menu, function()
    for _, item in ipairs(RB.MoreItems(RB.details, #RB.CheckedRows())) do
        AddMenuItem(item)
    end
end, "MENU")

more:SetScript("OnClick", function(self)
    ToggleDropDownMenu(1, nil, menu, self, 0, 0)
end)

-- The copy menu a right-click on an id-bearing row opens at the cursor: the row's title, its actions ({ label, hotkey,
-- func }: a grid row's Check and Open), then RB.CopyChoices; mainKey names the key that copies the first choice.
local copyMenu = CreateFrame("Frame", "RetailBrowserCopyMenu", UIParent, "UIDropDownMenuTemplate")
copyMenu.displayMode = "MENU"
local copyShown

local function AddCopyButton(text, func, disabled)
    local info = UIDropDownMenu_CreateInfo()
    info.notCheckable, info.text, info.disabled = true, text, disabled
    info.func = func and function()
        CloseDropDownMenus()
        func()
    end
    UIDropDownMenu_AddButton(info, 1)
end

local function FillCopyMenu()
    if not copyShown then
        return
    end
    local choices = RB.CopyChoices(copyShown.context)
    local title = copyShown.context.title or (choices[1] and choices[1].what)
    if title and title ~= "" then
        UIDropDownMenu_AddButton({ text = title, isTitle = true, notCheckable = true }, 1)
    end
    for _, action in ipairs(copyShown.actions or {}) do
        AddCopyButton(action.label .. (action.hotkey and " " .. RB.Key(action.hotkey) or ""), action.func)
    end
    for i, choice in ipairs(choices) do
        local key = i == 1 and copyShown.mainKey
        AddCopyButton(choice.label .. (key and " " .. RB.Key(key) or ""), function() RB.Copy(choice.text, choice.what) end)
    end
    if #choices == 0 then
        AddCopyButton("Nothing to copy", nil, true)
    end
end

UIDropDownMenu_Initialize(copyMenu, FillCopyMenu, "MENU")

function RB.ShowCopyMenu(context, actions, mainKey)
    copyShown = { context = context or {}, actions = actions, mainKey = mainKey }
    CloseDropDownMenus()
    ToggleDropDownMenu(1, nil, copyMenu, "cursor", 0, 0)
end

-- Copies a row's main id (RB.MainCopy); false when it has none.
function RB.CopyMain(context)
    local main = RB.MainCopy(context)
    if main then
        RB.Copy(main.text, main.what)
    end
    return main ~= nil
end

-- Ctrl+C over a list row, a fact or a queue row (RB.TrackCopyHover); false when the mouse is over none.
function RB.CopyHovered()
    local hover = RB.copyHover
    if not hover or not hover.frame:IsVisible() or not hover.frame:IsMouseOver() then
        return false
    end
    return RB.CopyMain(hover.context(hover.frame))
end

-- Esc while a dropdown (the copy or More menu) is open closes it rather than the window; false when none is open.
function RB.CloseOpenMenu()
    if not DropDownList1:IsShown() then
        return false
    end
    CloseDropDownMenus()
    return true
end

-- The gap between the label and its key hint (Widgets.lua SetLabel).
local HINT_GAP = 4

-- One row; returns its height.
function RB.LayOutActions()
    return BUTTON_HEIGHT
end

function RB.UpdateActions()
    local d = RB.details
    local action = RB.PrimaryAction(d)
    primary.key = action.key
    primary:SetLabel(action.label .. " " .. RB.Key(RB.ACTIONS[action.key].hotkey))
    local textWidth = primary.label:GetStringWidth() + HINT_GAP + primary.hint:GetStringWidth()
    primary:SetWidth(Layout.ActionButtonWidth(textWidth))
    primary:SetEnabled(RB.ActionEnabled(action.key, d))
    build:SetEnabled(RB.ActionEnabled("build", d))
end

function RB.AfterFavouriteChange()
    RB.RefreshStar()
    RB.RefreshTabs()
    for _, row in ipairs(RB.rows) do
        row.cells = nil
    end
    if RB.state.source == "favourites" then
        RB.RefreshSaved()
    else
        RB.RefreshGrid()
    end
end

local events = CreateFrame("Frame", nil, slot)
events:RegisterEvent("PLAYER_TARGET_CHANGED")
events:SetScript("OnEvent", function() RB.UpdateActions() end)
RB.UpdateActions()
