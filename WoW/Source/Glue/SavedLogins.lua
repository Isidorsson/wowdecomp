-- Not in the original. Built into the client (SavedLogins.cpp, embedded by cmake/EmbedLua.cmake) and run once the
-- login screens' frames have loaded. The client remembers every account that logs in, with its password
-- (GetSavedLogins, newest first); this fills the login screen with the newest and adds an arrow in the Account Name
-- box listing all of them, as wide as the box. Clicking an account fills it in, Shift-clicking logs in with it, and
-- Up and Down in the box step through them. Typing a saved name fills its password. The last row opens a list of
-- accounts to forget, each asking first. Works on the stock 3.3.5 login screen and on ForeverUI's, whose dropdown
-- arrow it borrows when it is there.

local nameEdit = AccountLoginAccountEdit
local passwordEdit = AccountLoginPasswordEdit
if not (AccountLogin and AccountLoginUI and nameEdit and passwordEdit and GetSavedLogins and GlueDialog_Show) then
	return
end

local ARROW_INSET = 10
local ARROW_SIZE = 24
local ARROW_HINT = "Saved accounts\nShift-click an account to log in with it.\nUp and Down in the box switch accounts."
local FORGET_MENU_TEXT = "Forget an account"
local FORGET_MENU_COLOR = "|cffff7060"
local FORGET_DIALOG = "SAVED_LOGINS_FORGET"
local FORGET_PROMPT = "Forget %s and its saved password?"
local FORGET_BUTTON = "Forget"
local FORGET_LEVEL = 2
-- The client remembers every login, so the screen's own choice goes
local REMEMBER_WIDGETS = {
	"AccountLoginSaveAccountName", "AccountLoginSaveAccountNameText",
	"AccountLoginSavePassword", "AccountLoginSavePasswordText",
}

-- True while the password box holds a saved password this file put there, so a name that is not saved can take it
-- back out without touching a password that was typed
local passwordFilled = false

-- 3.3.5 keeps a Blizzard account's game licences in accountList, which a TrinityCore login never has; an older
-- login screen kept passwords there. Cleared so the stock screen shows no licence dropdown from it.
SetSavedAccountList("")

-- Ticked, so the stock AccountLogin_Login keeps the account name it saves; the stock box unticks it on every change
local function keepAccountNameTicked()
	if AccountLoginSaveAccountName then
		AccountLoginSaveAccountName:SetChecked(1)
	end
end

local function hideRememberWidgets()
	for _, name in ipairs(REMEMBER_WIDGETS) do
		local widget = _G[name]
		if widget then
			widget:Hide()
		end
	end
	keepAccountNameTicked()
end

local function savedNames()
	return { GetSavedLogins() }
end

local function currentName()
	return string.upper(nameEdit:GetText() or "")
end

-- ------------------------------------------------------------ Up and Down

-- The box's own edit history steps through the accounts. With every slot filled, Down shows the second slot and Up
-- the last, so the name in the box goes first and the accounts follow in list order. A name that is not saved keeps
-- its slot, so stepping round comes back to it.
local function syncHistory()
	local names = savedNames()
	local current = currentName()
	local first = nil
	for i, name in ipairs(names) do
		if name == current then
			first = i
		end
	end
	local ordered = {}
	if not first then
		ordered[1] = nameEdit:GetText() or ""
		first = 1
	end
	for k = 0, #names - 1 do
		ordered[#ordered + 1] = names[(first - 1 + k) % #names + 1]
	end

	nameEdit:ClearHistory()
	if #names == 0 then
		nameEdit:SetHistoryLines(0)
		return
	end
	nameEdit:SetHistoryLines(#ordered)
	for _, name in ipairs(ordered) do
		nameEdit:AddHistoryLine(name)
	end
end

-- ------------------------------------------------------------ Filling, logging in, forgetting

local function fill(name)
	nameEdit:SetText(name)
	passwordEdit:SetText(GetSavedLoginPassword(name) or "")
	passwordFilled = true
	syncHistory()
end

local function logInWith(name)
	fill(name)
	-- As the box's Enter does
	if TOSFrame and TOSFrame:IsShown() then
		return
	end
	AccountLogin_Login()
end

local toggle

local function refreshToggle()
	if GetSavedLogins() then
		toggle:Show()
	else
		toggle:Hide()
	end
end

local function forget(name)
	ForgetSavedLogin(name)
	if currentName() == name then
		passwordEdit:SetText("")
		passwordFilled = false
	end
	syncHistory()
	refreshToggle()
end

GlueDialogTypes[FORGET_DIALOG] = {
	text = "",
	button1 = FORGET_BUTTON,
	button2 = CANCEL,
	escapeHides = true,
	OnAccept = function()
		forget(GlueDialog.data)
	end,
	OnCancel = function()
	end,
}

local function confirmForget(name)
	-- The row's click closes only its own list; the accounts list would stay open behind the dialog
	CloseDropDownMenus()
	GlueDialog_Show(FORGET_DIALOG, string.format(FORGET_PROMPT, name), name)
end

-- Runs after the stock script and whenever the text changes, history steps included
local function onNameChanged(_, userInput)
	keepAccountNameTicked()
	local saved = GetSavedLoginPassword(currentName())
	if saved then
		if passwordEdit:GetText() ~= saved then
			passwordEdit:SetText(saved)
		end
		passwordFilled = true
	elseif passwordFilled then
		passwordEdit:SetText("")
		passwordFilled = false
	end
	-- A history step must not rebuild the history it is stepping through
	if userInput then
		syncHistory()
	end
end

local function onPasswordChanged(_, userInput)
	if userInput then
		passwordFilled = false
	end
end

-- ------------------------------------------------------------ Dropdown

-- The client's glue dropdown only needs a named frame carrying the init function; it stays hidden
local dropDown = CreateFrame("Frame", "SavedLoginsDropDown", AccountLoginUI, "GlueDropDownMenuTemplate")
dropDown:Hide()

toggle = CreateFrame("Button", "SavedLoginsDropDownToggle", AccountLoginUI)
toggle:SetFrameLevel(nameEdit:GetFrameLevel() + 2)
toggle:SetPoint("RIGHT", nameEdit, "RIGHT", -ARROW_INSET, 0)

local function foreverUIArrow()
	local G = ForeverUIGlue
	return G and G.PlaceAtlas and G.atlas and G.atlas["common-dropdown-a-button"] and G
end

local function skinArrow()
	local G = foreverUIArrow()
	if not G then
		toggle:SetWidth(ARROW_SIZE)
		toggle:SetHeight(ARROW_SIZE)
		toggle:SetNormalTexture("Interface\\ChatFrame\\UI-ChatIcon-ScrollDown-Up")
		toggle:SetPushedTexture("Interface\\ChatFrame\\UI-ChatIcon-ScrollDown-Down")
		toggle:SetHighlightTexture("Interface\\Buttons\\UI-Common-MouseHilight", "ADD")
		return
	end

	local function arrowTexture(layer, atlas)
		local texture = toggle:CreateTexture(nil, layer)
		local entry = G.PlaceAtlas(texture, atlas, true)
		texture:SetPoint("CENTER", toggle, "CENTER")
		return texture, entry
	end
	local normal, entry = arrowTexture("ARTWORK", "common-dropdown-a-button")
	local pressed = arrowTexture("ARTWORK", "common-dropdown-a-button-pressed")
	local hover = arrowTexture("HIGHLIGHT", "common-dropdown-a-button-hover")
	toggle:SetWidth(entry[6])
	toggle:SetHeight(entry[7])
	pressed:Hide()
	hover:SetBlendMode("BLEND")
	toggle:SetScript("OnMouseDown", function()
		normal:Hide()
		pressed:Show()
	end)
	toggle:SetScript("OnMouseUp", function()
		pressed:Hide()
		normal:Show()
	end)
end

local function addAccountRows()
	local current = currentName()
	for _, name in ipairs(savedNames()) do
		GlueDropDownMenu_AddButton({
			text = name,
			value = name,
			checked = name == current and 1 or nil,
			func = function()
				if IsShiftKeyDown() then
					logInWith(name)
				else
					fill(name)
				end
			end,
		})
	end
	-- A blank row sets forgetting apart from picking
	GlueDropDownMenu_AddButton({ text = "", notCheckable = 1, notClickable = 1 })
	-- No func: a click keeps the list open, hovering opens the accounts to forget
	GlueDropDownMenu_AddButton({
		text = FORGET_MENU_TEXT,
		colorCode = FORGET_MENU_COLOR,
		notCheckable = 1,
		hasArrow = 1,
	})
end

local function addForgetRows()
	for _, name in ipairs(savedNames()) do
		GlueDropDownMenu_AddButton({
			text = name,
			notCheckable = 1,
			func = function() confirmForget(name) end,
		}, FORGET_LEVEL)
	end
end

dropDown.initialize = function(level)
	if level == FORGET_LEVEL then
		addForgetRows()
	else
		addAccountRows()
	end
end

-- The list sizes itself to its text; this widens it to the account box. The list has its own scale (ForeverUI sets
-- GlueParent's on it), so the box's width is converted through both effective scales. The rows keep the inset the
-- list gave them.
local function matchAccountBoxWidth()
	local list = DropDownList1
	if not (list and list:IsShown() and GLUEDROPDOWNMENU_OPEN_MENU == dropDown:GetName()) then
		return
	end
	local width = nameEdit:GetWidth() * nameEdit:GetEffectiveScale() / list:GetEffectiveScale()
	local listWidth = list:GetWidth()
	if width <= listWidth then
		return
	end
	local rowInset = listWidth - DropDownList1Button1:GetWidth()
	list:SetWidth(width)
	for i = 1, list.numButtons or 0 do
		_G["DropDownList1Button" .. i]:SetWidth(width - rowInset)
	end
end

toggle:SetScript("OnClick", function(self)
	PlaySound("igMainMenuOptionCheckBoxOn")
	ToggleDropDownMenu(self, 1, nil, dropDown, nameEdit:GetName(), 0, 0)
	matchAccountBoxWidth()
end)

if GlueTooltip_SetOwner and GlueTooltip_SetText then
	toggle:SetScript("OnEnter", function(self)
		GlueTooltip_SetOwner(self)
		GlueTooltip_SetText(ARROW_HINT, nil, 1.0, 1.0, 1.0)
	end)
	toggle:SetScript("OnLeave", function()
		GlueTooltip:Hide()
	end)
end

-- ------------------------------------------------------------ Login screen

-- After the screen's own OnShow, which puts the saved account name in and empties the password
local function onShow()
	hideRememberWidgets()
	local newest = GetSavedLogins()
	if newest then
		fill(newest)
	else
		syncHistory()
	end
	refreshToggle()
end

-- The stock AccountLogin_Login empties the password box on every click; a saved account gets its password back,
-- so a failed attempt (server down, realm full) can be retried with Enter
local stockLogin = AccountLogin_Login
function AccountLogin_Login(...)
	stockLogin(...)
	local saved = GetSavedLoginPassword(currentName())
	if saved then
		passwordEdit:SetText(saved)
		passwordFilled = true
	end
end

skinArrow()
-- Off, so Up and Down reach the box's history instead of passing to the screen
nameEdit:SetAltArrowKeyMode(false)
nameEdit:HookScript("OnTextChanged", onNameChanged)
passwordEdit:HookScript("OnTextChanged", onPasswordChanged)
AccountLogin:HookScript("OnShow", onShow)
if AccountLogin:IsShown() then
	onShow()
else
	hideRememberWidgets()
	syncHistory()
	refreshToggle()
end
