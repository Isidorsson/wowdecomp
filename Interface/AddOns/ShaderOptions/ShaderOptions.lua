-- Four pages of the Video options, listed after Effects. Shaders: the client's looks of the world (WorldFrame_Look.h)
-- and its PlayStation 1 style (WorldFrame_Psx.h). Textures: retro textures and text that follows the look
-- (WorldFrame_Look.h). Lighting: the moving sun and moon (WorldSun.h), shadows (WorldShadow.h) and soft shading
-- (WorldFrame_Shade.h). Fog: fog with light beams (WorldFrame_Fog.h). All of it is off until the player turns it on.
-- Built from the stock option templates and panel functions. Unlike the Effects page a change is written to its CVar at
-- once, to be seen while the window is open; Okay and Apply keep it, and Cancel or closing the window takes it back.

-- For a name it does not know GetCVar raises an error or returns nil.
local function hasCVar(name)
	local known, value = pcall(GetCVar, name)
	return known and value ~= nil
end

-- A client without the CVars (another build) gets no page.
for _, cvar in ipairs({ "worldLook", "worldLookStrength", "worldLookDetail", "worldLookColor", "worldLookGhost", "worldShade", "worldShadeStrength", "worldShadeReach", "psxShader", "psxResolution", "psxColorBits", "psxDither", "psxWobble", "psxWarp", "retroTextures", "retroTextureSize", "retroColors", "retroDither", "shaderText", "shaderTextSize" }) do
	if not hasCVar(cvar) then return end
end

-- The newer parts are left out one by one in a client that does not have them.
local function hasCVars(...)
	for i = 1, select("#", ...) do
		if not hasCVar((select(i, ...))) then return false end
	end
	return true
end

-- By CVar, as BlizzardOptionsPanel_OnEvent reads them. format: how the value is written beside the slider's name.
-- power: the value is a power of two, and that number is what is written.
local OPTIONS = {
	worldLook = { text = "World Look" },
	worldLookStrength = { text = "Strength", minValue = 0.1, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much of the look shows over the normal picture." },
	worldLookDetail = { text = "Detail", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How fine the look's lines, strokes or tiles are." },
	worldLookColor = { text = "World Color", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much of the world's own color stays." },
	worldLookGhost = { text = "Spirit Sight While Dead",
		tooltip = "Shows the world in Spirit Sight while you are dead, whatever look is chosen." },
	worldShade = { text = "Enable",
		tooltip = "Softly darkens corners and the ground under things, so the world looks more solid. Works with any look." },
	worldShadeStrength = { text = "Strength", minValue = 0.1, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How dark the corners get." },
	worldShadeReach = { text = "Reach", minValue = 0.5, maxValue = 4, valueStep = 0.5, format = "%.1f yards",
		tooltip = "How far the shading spreads from a corner." },
	worldSun = { text = "Enable",
		tooltip = "The sun and moon cross the sky through the day, and light the world from where they stand." },
	worldShadow = { text = "Quality",
		tooltip = "Trees, buildings and creatures cast real shadows. Higher settings look sharper and cost more frames." },
	worldShadowStrength = { text = "Strength", minValue = 0.1, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How dark the shadows are." },
	worldFog = { text = "Enable",
		tooltip = "Fills the air with fog that lies in the world and catches the light. There is more of it at dawn, at night and in bad weather, and each zone has its own. There is none indoors." },
	worldFogDensity = { text = "Amount", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How thick the fog in the air is." },
	worldFogGround = { text = "Ground Mist", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much mist lies on low ground, mostly in the morning and at night." },
	worldFogBeams = { text = "Light Beams", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How brightly the sun and moon shine in the fog. Turn on Shadows on the Lighting page to see beams between trees and buildings." },
	worldFogLamps = { text = "Glowing Lamps",
		tooltip = "Lamps, torches and fires light the fog around them, mostly when it is dark." },
	worldFogQuality = { text = "Quality",
		tooltip = "How finely the fog is drawn. Lower settings cost fewer frames." },
	psxShader = { text = "Enable",
		tooltip = "Draws the world the way a PlayStation 1 would. The interface stays sharp." },
	psxResolution = { text = "Resolution", minValue = 120, maxValue = 480, valueStep = 40, format = "%d",
		tooltip = "How many lines the world is drawn with. Lower gives bigger pixels. The PlayStation 1 used 240." },
	psxColorBits = { text = "Color Depth", minValue = 3, maxValue = 8, valueStep = 1, format = "%d bits",
		tooltip = "Bits per color channel. Lower gives fewer colors. The PlayStation 1 used 5." },
	psxDither = { text = "Dithering",
		tooltip = "Mixes neighboring pixels in a fixed pattern to hide the steps between colors." },
	psxWobble = { text = "Model Wobble", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much models and terrain shake as they move." },
	psxWarp = { text = "Texture Warping", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much textures bend on large surfaces seen at an angle." },
	retroTextures = { text = "Enable",
		tooltip = "Turns every texture into small pixel art with its own few colors. Models and light stay smooth." },
	retroTextureSize = { text = "Texture Size", minValue = 4, maxValue = 8, valueStep = 1, format = "%d", power = true,
		tooltip = "How many pixels wide a texture is. Lower gives bigger pixels. Very large textures, such as a character's skin, get more." },
	retroColors = { text = "Colors", minValue = 4, maxValue = 64, valueStep = 4, format = "%d",
		tooltip = "How many colors each texture gets. They are chosen for that texture alone." },
	retroDither = { text = "Dithering", minValue = 0, maxValue = 1, valueStep = 0.1, format = "%.1f",
		tooltip = "How much neighboring pixels mix two colors in a pattern to hide the steps between them." },
	shaderText = { text = "Text Follows the Shader",
		tooltip = "Draws all letters in the style of the look you use: pixels, brush strokes, stitches, frost and more." },
	shaderTextSize = { text = "Letter Pixels", minValue = 1, maxValue = 3, valueStep = 1, format = "%d",
		tooltip = "How big the pixels of pixel letters are. Small text always stays readable." },
}

-- The looks by their number in the CVar, in the order of the menu; 0 is none. The numbers are the runtime's.
local LOOKS = {
	{ 0, "None", "The world as it is." },
	{ 1, "Living Map", "An old map drawn in ink on parchment, with height lines on the hills." },
	{ 2, "Spirit Sight", "The pale world the dead see, with living colors burning through the mist." },
	{ 3, "Ink Comic", "Clean ink lines and calm, bright colors, like a fantasy comic." },
	{ 4, "One-Bit Ink", "Two colors only: ink dots on paper." },
	{ 5, "Oil Painting", "Thick brush strokes that follow the shapes." },
	{ 6, "Rune Mosaic", "Small stone tiles, many carved with glowing runes." },
	{ 7, "Tapestry", "Dyed wool threads, woven over everything." },
	{ 8, "Paper Diorama", "Layers of cut paper with soft shadows between them." },
	{ 9, "Ley Lines", "Dusk, with streams of magic running through the land." },
	{ 10, "Endless Winter", "Snow and frost over the whole world." },
	{ 11, "Pixel Textures", "Chunky pixels over the whole world, with outlines." },
}

-- The menus with a few settings: value and name.
local SHADOW_QUALITY = { { 0, "Off" }, { 1, "Low" }, { 2, "Medium" }, { 3, "High" } }
local FOG_QUALITY = { { 0, "Low" }, { 1, "Medium" }, { 2, "High" } }

local BOX_WIDTH = 380
local SLIDER_WIDTH = 160

local SUBTEXT = "Changes how the world is drawn. All of it is off by default."
local SUBTEXT_NO_VULKAN = "Only works with the Vulkan renderer, which is not running now."

-- The page the controls below are being added to, and its name.
local panel, PANEL
local pages = {}

local function addPage(suffix, name)
	PANEL = "VideoOptions" .. suffix .. "Panel"
	panel = CreateFrame("Frame", PANEL, VideoOptionsFramePanelContainer)
	panel:Hide()
	panel.name = name
	panel.options = OPTIONS
	tinsert(pages, panel)

	local title = panel:CreateFontString(PANEL .. "Title", "ARTWORK", "GameFontNormalLarge")
	title:SetPoint("TOPLEFT", 16, -16)
	title:SetJustifyH("LEFT")
	title:SetText(name)

	panel.subText = panel:CreateFontString(PANEL .. "SubText", "ARTWORK", "GameFontHighlightSmall")
	panel.subText:SetPoint("TOPLEFT", title, "BOTTOMLEFT", 0, -8)
	panel.subText:SetPoint("RIGHT", panel, "RIGHT", -32, 0)
	panel.subText:SetHeight(32)
	panel.subText:SetJustifyH("LEFT")
	panel.subText:SetJustifyV("TOP")
	return panel
end

local refreshing = false

-- ------------------------------------------------------------ Values

local function isPending(control)
	return control.newValue and control.value and control.newValue ~= control.value
end

local function anyPending(page)
	for _, control in ipairs(page.controls) do
		if isPending(control) then return true end
	end
	return false
end

-- Puts back the values from before the changes that were not confirmed.
local function revert()
	for _, page in ipairs(pages) do
		for _, control in ipairs(page.controls) do
			if isPending(control) then
				control:SetValue(control.value)
			end
			control.newValue = nil
		end
	end
end

local function showValue(slider)
	local option = OPTIONS[slider.cvar]
	local value = slider:GetValue()
	if option.power then value = 2 ^ floor(value + 0.5) end
	_G[slider:GetName() .. "Text"]:SetText(option.text .. ": " .. option.format:format(value))
end

-- The nearest step, without the float error of the slider's own value (0.3 and not 0.30000001).
local function toStep(option, value)
	local steps = floor((value - option.minValue) / option.valueStep + 0.5)
	return tonumber(("%.2f"):format(option.minValue + steps * option.valueStep))
end

local function onSliderChanged(self, value)
	showValue(self)
	-- No value yet: the stock code is still setting the slider's limits, and must not write the CVar.
	if refreshing or not self.value then return end
	self.newValue = toStep(OPTIONS[self.cvar], value)
	BlizzardOptionsPanel_SetCVarSafe(self.cvar, self.newValue)
	if self:IsVisible() then
		VideoOptionsFrameApply:Enable()
	end
end

-- ------------------------------------------------------------ Controls

-- title: written above the box, or nil. above: the box it goes under, or nil for the first.
local function addBox(suffix, title, height, above)
	local box = CreateFrame("Frame", PANEL .. suffix, panel, "OptionsBoxTemplate")
	box:SetWidth(BOX_WIDTH)
	box:SetHeight(height)
	if above then
		box:SetPoint("TOPLEFT", above, "BOTTOMLEFT", 0, -24)
	else
		box:SetPoint("TOPLEFT", panel, "TOPLEFT", 16, -72)
	end
	box:SetBackdropBorderColor(0.4, 0.4, 0.4)
	box:SetBackdropColor(0.15, 0.15, 0.15)
	_G[box:GetName() .. "Title"]:SetText(title or "")
	return box
end

local function addCheckbox(suffix, cvar, box, x, y)
	local check = CreateFrame("CheckButton", PANEL .. suffix, panel, "VideoOptionsSmallCheckButtonTemplate")
	check:SetPoint("TOPLEFT", box, "TOPLEFT", x, y)
	check.type = CONTROLTYPE_CHECKBOX
	check.cvar = cvar
	check.setFunc = function(setting) BlizzardOptionsPanel_SetCVarSafe(cvar, setting) end
	BlizzardOptionsPanel_RegisterControl(check, panel)
	return check
end

-- Updates what depends on the look: its description, and the sliders, which do nothing without one.
local function showLook(control)
	local shown = control.newValue or control.value
	for _, look in ipairs(LOOKS) do
		if look[1] == shown then
			UIDropDownMenu_SetText(control, look[2])
			control.description:SetText(look[3])
		end
	end
	local used = shown ~= 0 or GetCVarBool("worldLookGhost")
	for _, slider in ipairs(control.sliders) do
		if used then BlizzardOptionsPanel_Slider_Enable(slider) else BlizzardOptionsPanel_Slider_Disable(slider) end
	end
end

local function onLookPicked(button, control)
	control.newValue = button.value
	BlizzardOptionsPanel_SetCVarSafe(control.cvar, button.value)
	showLook(control)
	VideoOptionsFrameApply:Enable()
end

local function addLookMenu(suffix, cvar, box, x, y)
	local menu = CreateFrame("Frame", PANEL .. suffix, panel, "UIDropDownMenuTemplate")
	menu:SetPoint("TOPLEFT", box, "TOPLEFT", x, y)
	menu.type = CONTROLTYPE_DROPDOWN
	menu.cvar = cvar
	menu.defaultValue = 0
	menu.sliders = {}
	menu.description = panel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
	menu.description:SetPoint("TOPLEFT", box, "TOPLEFT", 190, y)
	menu.description:SetWidth(178)
	menu.description:SetHeight(28)
	menu.description:SetJustifyH("LEFT")
	menu.description:SetJustifyV("MIDDLE")
	menu.GetValue = function(self) return tonumber(GetCVar(self.cvar)) or 0 end
	menu.SetValue = function(self, value)
		self.value, self.newValue = value, nil
		BlizzardOptionsPanel_SetCVarSafe(self.cvar, value)
		showLook(self)
	end
	menu.RefreshValue = function(self)
		self.value, self.newValue = self:GetValue(), nil
		showLook(self)
	end
	UIDropDownMenu_SetWidth(menu, 130)
	UIDropDownMenu_Initialize(menu, function()
		for _, look in ipairs(LOOKS) do
			local info = UIDropDownMenu_CreateInfo()
			info.text, info.value, info.func, info.arg1 = look[2], look[1], onLookPicked, menu
			info.checked = look[1] == (menu.newValue or menu.value)
			UIDropDownMenu_AddButton(info)
		end
	end)
	BlizzardOptionsPanel_RegisterControl(menu, panel)
	return menu
end

-- A menu of a few settings with its name above it. sliders: these are greyed out at 0, where that means off.
local function addChoiceMenu(suffix, cvar, choices, box, x, y, sliders)
	local menu = CreateFrame("Frame", PANEL .. suffix, panel, "UIDropDownMenuTemplate")
	menu:SetPoint("TOPLEFT", box, "TOPLEFT", x - 16, y)
	menu.type = CONTROLTYPE_DROPDOWN
	menu.cvar = cvar
	menu.label = panel:CreateFontString(nil, "ARTWORK", "GameFontNormalSmall")
	menu.label:SetPoint("BOTTOMLEFT", menu, "TOPLEFT", 18, 2)
	menu.label:SetText(OPTIONS[cvar].text)

	local function show()
		local shown = menu.newValue or menu.value
		for _, choice in ipairs(choices) do
			if choice[1] == shown then UIDropDownMenu_SetText(menu, choice[2]) end
		end
		for _, slider in ipairs(sliders or {}) do
			if shown ~= 0 then BlizzardOptionsPanel_Slider_Enable(slider) else BlizzardOptionsPanel_Slider_Disable(slider) end
		end
	end

	menu.GetValue = function(self) return tonumber(GetCVar(self.cvar)) or 0 end
	menu.SetValue = function(self, value)
		self.value, self.newValue = value, nil
		BlizzardOptionsPanel_SetCVarSafe(self.cvar, value)
		show()
	end
	menu.RefreshValue = function(self)
		self.value, self.newValue = self:GetValue(), nil
		show()
	end
	menu.Enable = function(self)
		UIDropDownMenu_EnableDropDown(self)
		self.label:SetTextColor(NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b)
	end
	menu.Disable = function(self)
		UIDropDownMenu_DisableDropDown(self)
		self.label:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b)
	end

	local function onPicked(button)
		menu.newValue = button.value
		BlizzardOptionsPanel_SetCVarSafe(cvar, button.value)
		show()
		VideoOptionsFrameApply:Enable()
	end
	UIDropDownMenu_SetWidth(menu, 130)
	UIDropDownMenu_Initialize(menu, function()
		for _, choice in ipairs(choices) do
			local info = UIDropDownMenu_CreateInfo()
			info.text, info.value, info.func = choice[2], choice[1], onPicked
			info.checked = choice[1] == (menu.newValue or menu.value)
			UIDropDownMenu_AddButton(info)
		end
	end)

	-- The button takes the mouse over most of the menu, the frame over the rest.
	local function showTooltip(self)
		GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
		GameTooltip:SetText(OPTIONS[cvar].tooltip, nil, nil, nil, nil, 1)
	end
	local function hideTooltip() GameTooltip:Hide() end
	menu:EnableMouse(true)
	for _, frame in ipairs({ menu, _G[menu:GetName() .. "Button"] }) do
		frame:HookScript("OnEnter", showTooltip)
		frame:HookScript("OnLeave", hideTooltip)
	end
	BlizzardOptionsPanel_RegisterControl(menu, panel)
	return menu
end

local function addSlider(suffix, cvar, box, x, y)
	local slider = CreateFrame("Slider", PANEL .. suffix, panel, "OptionsSliderTemplate")
	slider:SetWidth(SLIDER_WIDTH)
	slider:SetHeight(17)
	slider:SetPoint("TOPLEFT", box, "TOPLEFT", x, y)
	slider.type = CONTROLTYPE_SLIDER
	slider.cvar = cvar
	-- As on the stock pages: SetDisplayValue moves the slider, SetValue writes the CVar too.
	slider.SetDisplayValue = slider.SetValue
	slider.SetValue = function(self, value)
		self:SetDisplayValue(value)
		BlizzardOptionsPanel_SetCVarSafe(self.cvar, value)
	end
	_G[slider:GetName() .. "Text"]:SetFontObject("GameFontNormalSmall")
	slider:SetScript("OnValueChanged", onSliderChanged)
	BlizzardOptionsPanel_RegisterControl(slider, panel)
	return slider
end

local shaders = addPage("Shaders", "Shaders")

local lookBox = addBox("Look", "World Look", 134)
local look = addLookMenu("LookMenu", "worldLook", lookBox, -4, -10)
look.sliders[1] = addSlider("LookStrength", "worldLookStrength", lookBox, 16, -60)
look.sliders[2] = addSlider("LookDetail", "worldLookDetail", lookBox, 204, -60)
look.sliders[3] = addSlider("LookColor", "worldLookColor", lookBox, 16, -102)
local ghost = addCheckbox("LookGhost", "worldLookGhost", lookBox, 200, -96)
ghost:HookScript("OnClick", function() showLook(look) end)

local psxBox = addBox("Psx", "PlayStation 1 Style", 138, lookBox)
local enabled = addCheckbox("Enabled", "psxShader", psxBox, 12, -9)
local dither = addCheckbox("Dither", "psxDither", psxBox, 200, -9)
local resolution = addSlider("Resolution", "psxResolution", psxBox, 16, -58)
local colorBits = addSlider("ColorBits", "psxColorBits", psxBox, 204, -58)
local wobble = addSlider("Wobble", "psxWobble", psxBox, 16, -104)
local warp = addSlider("Warp", "psxWarp", psxBox, 204, -104)

-- The stock checkbox code greys these out while it is off.
enabled.dependentControls = { resolution, colorBits, dither, wobble, warp }

local textures = addPage("Textures", "Textures")

local retroBox = addBox("Retro", "Retro Textures", 138)
local retro = addCheckbox("RetroEnabled", "retroTextures", retroBox, 12, -9)
local retroDither = addSlider("RetroDither", "retroDither", retroBox, 16, -104)
local retroSize = addSlider("RetroSize", "retroTextureSize", retroBox, 16, -58)
local retroColors = addSlider("RetroColors", "retroColors", retroBox, 204, -58)
retro.dependentControls = { retroDither, retroSize, retroColors }

local textBox = addBox("Text", "Text", 92, retroBox)
local text = addCheckbox("TextEnabled", "shaderText", textBox, 12, -9)
text.dependentControls = { addSlider("TextSize", "shaderTextSize", textBox, 16, -58) }

addPage("Lighting", "Lighting")

local lastBox
if hasCVars("worldSun") then
	lastBox = addBox("Sun", "Sun and Moon", 44)
	addCheckbox("SunEnabled", "worldSun", lastBox, 12, -9)
end
if hasCVars("worldShadow", "worldShadowStrength") then
	lastBox = addBox("Shadow", "Shadows", 74, lastBox)
	local strength = addSlider("ShadowStrength", "worldShadowStrength", lastBox, 204, -34)
	addChoiceMenu("ShadowQuality", "worldShadow", SHADOW_QUALITY, lastBox, 16, -28, { strength })
end

local shadeBox = addBox("Shade", "Soft Shading", 92, lastBox)
local shade = addCheckbox("ShadeEnabled", "worldShade", shadeBox, 12, -9)
shade.dependentControls = {
	addSlider("ShadeStrength", "worldShadeStrength", shadeBox, 16, -58),
	addSlider("ShadeReach", "worldShadeReach", shadeBox, 204, -58),
}

if hasCVars("worldFog", "worldFogDensity", "worldFogGround", "worldFogBeams", "worldFogLamps", "worldFogQuality") then
	addPage("Fog", "Fog")

	local fogBox = addBox("Box", "Fog and Light Beams", 144)
	local fog = addCheckbox("Enabled", "worldFog", fogBox, 12, -9)
	fog.dependentControls = {
		addCheckbox("Lamps", "worldFogLamps", fogBox, 200, -9),
		addSlider("Density", "worldFogDensity", fogBox, 16, -58),
		addSlider("Ground", "worldFogGround", fogBox, 204, -58),
		addSlider("Beams", "worldFogBeams", fogBox, 16, -104),
		addChoiceMenu("Quality", "worldFogQuality", FOG_QUALITY, fogBox, 204, -102),
	}
end

-- ------------------------------------------------------------ Page

-- The stock default function leaves a control alone when only its unconfirmed value differs from the default.
local function setDefaults(self)
	for _, control in ipairs(self.controls) do
		control:SetValue(control.defaultValue)
		control.value = control.defaultValue
		control.newValue = nil
	end
end

-- Runs each time the window shows, also when the interface comes back after Alt-Z. Changes that wait for Okay are kept
-- then, or Cancel would no longer know the old values.
local function refresh(self)
	if anyPending(self) then return end
	-- The client's own function: gxApi does not show a client that was started with -vulkan.
	local supported = not IsPsxShaderSupported or IsPsxShaderSupported()
	self.subText:SetText(supported and SUBTEXT or SUBTEXT_NO_VULKAN)
	refreshing = true
	BlizzardOptionsPanel_Refresh(self)
	refreshing = false
	for _, control in ipairs(self.controls) do
		control.newValue = nil
		if control.type == CONTROLTYPE_SLIDER then
			showValue(control)
		end
	end
	if self == shaders then showLook(look) end
end

for _, page in ipairs(pages) do
	BlizzardOptionsPanel_OnLoad(page, nil, nil, setDefaults, refresh)
end

-- Escape and ForeverUI's close button hide the window without Cancel. A window hidden by Alt-Z still counts as shown.
VideoOptionsFrame:HookScript("OnHide", function(self)
	if not self:IsShown() then revert() end
end)
shaders:RegisterEvent("PLAYER_LOGOUT")
shaders:HookScript("OnEvent", function(_, event)
	if event == "PLAYER_LOGOUT" then revert() end
end)

-- OptionsFrame_AddCategory only appends, which puts the pages after Stereo where that is listed. The list is not redrawn
-- here: the window does that itself when it opens, and doing it from an addon would taint the rows.
local categories = VideoOptionsFrame.categoryList
local position = #categories + 1
for i, category in ipairs(categories) do
	if category == VideoOptionsEffectsPanel then
		position = i + 1
	end
end
for i, page in ipairs(pages) do
	tinsert(categories, position + i - 1, page)
end

-- ForeverUI skins the stock pages from a fixed list of names; its own function does the same for these.
if ForeverUI and ForeverUI.Settings and ForeverUI.Settings.Panel then
	for _, page in ipairs(pages) do ForeverUI.Settings.Panel(page) end
end
