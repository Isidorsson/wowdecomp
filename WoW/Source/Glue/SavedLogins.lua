-- Not in the original. Built into the client (SavedLogins.cpp, embedded by cmake/EmbedLua.cmake) and run once the
-- login screens' frames have loaded. The client remembers every account that logs in, with its password
-- (GetSavedLogins, newest first); this fills the login screen with the newest and adds an arrow in the Account Name
-- box listing all of them. The last row forgets the account in the box. Works on the stock 3.3.5 login screen and on
-- ForeverUI's, whose dropdown arrow it borrows when it is there.

local nameEdit = AccountLoginAccountEdit
local passwordEdit = AccountLoginPasswordEdit
if not (AccountLogin and AccountLoginUI and nameEdit and passwordEdit and GetSavedLogins) then
	return
end

local ARROW_INSET = 10
local ARROW_SIZE = 24
local FORGET_FORMAT = "Forget %s"
-- The client remembers every login, so the screen's own choice goes
local REMEMBER_WIDGETS = {
	"AccountLoginSaveAccountName", "AccountLoginSaveAccountNameText",
	"AccountLoginSavePassword", "AccountLoginSavePasswordText",
}

-- 3.3.5 keeps a Blizzard account's game licences in accountList, which a TrinityCore login never has; an older
-- login screen kept passwords there. Cleared so the stock screen shows no licence dropdown from it.
SetSavedAccountList("")

local function hideRememberWidgets()
	for _, name in ipairs(REMEMBER_WIDGETS) do
		local widget = _G[name]
		if widget then
			widget:Hide()
		end
	end
	-- Ticked, so the stock AccountLogin_Login keeps the account name it saves
	if AccountLoginSaveAccountName then
		AccountLoginSaveAccountName:SetChecked(1)
	end
end

local function currentName()
	return string.upper(nameEdit:GetText() or "")
end

local function fill(name)
	nameEdit:SetText(name)
	passwordEdit:SetText(GetSavedLoginPassword(name) or "")
end

-- ------------------------------------------------------------ Dropdown

-- The client's glue dropdown only needs a named frame carrying the init function; it stays hidden
local dropDown = CreateFrame("Frame", "SavedLoginsDropDown", AccountLoginUI, "GlueDropDownMenuTemplate")
dropDown:Hide()

local toggle = CreateFrame("Button", "SavedLoginsDropDownToggle", AccountLoginUI)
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
	end
	refreshToggle()
end

dropDown.initialize = function()
	local current = currentName()
	for _, name in ipairs({ GetSavedLogins() }) do
		GlueDropDownMenu_AddButton({
			text = name,
			value = name,
			checked = name == current and 1 or nil,
			func = function() fill(name) end,
		})
	end
	if GetSavedLoginPassword(current) then
		GlueDropDownMenu_AddButton({
			text = string.format(FORGET_FORMAT, current),
			notCheckable = 1,
			func = function() forget(current) end,
		})
	end
end

toggle:SetScript("OnClick", function(self)
	PlaySound("igMainMenuOptionCheckBoxOn")
	ToggleDropDownMenu(self, 1, nil, dropDown, nameEdit:GetName(), 0, 0)
end)

-- ------------------------------------------------------------ Login screen

-- After the screen's own OnShow, which puts the saved account name in and empties the password
local function onShow()
	hideRememberWidgets()
	local newest = GetSavedLogins()
	if newest then
		fill(newest)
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
	end
end

skinArrow()
AccountLogin:HookScript("OnShow", onShow)
if AccountLogin:IsShown() then
	onShow()
else
	hideRememberWidgets()
	refreshToggle()
end
