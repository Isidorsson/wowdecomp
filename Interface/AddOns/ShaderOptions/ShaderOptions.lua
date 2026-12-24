-- The Shaders page of the Video options, listed after Effects: the client's PlayStation 1 style.
-- Built from the stock option templates and panel functions. Unlike the Effects page a change is written to its CVar at
-- once, to be seen while the window is open; Okay and Apply keep it, and Cancel or closing the window takes it back.

-- A client without the CVars (another build) gets no page: GetCVar raises an error for a name it does not know.
for _, cvar in ipairs({ "psxShader", "psxResolution", "psxColorBits", "psxDither", "psxWobble", "psxWarp" }) do
	if not pcall(GetCVar, cvar) then return end
end

-- By CVar, as BlizzardOptionsPanel_OnEvent reads them. format: how the value is written beside the slider's name.
local OPTIONS = {
	psxShader = { text = "PlayStation 1 Style",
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
}

local PANEL = "VideoOptionsShadersPanel"
local BOX_WIDTH = 380
local SLIDER_WIDTH = 160

local panel = CreateFrame("Frame", PANEL, VideoOptionsFramePanelContainer)
panel:Hide()
panel.name = "Shaders"
panel.options = OPTIONS

local refreshing = false

-- ------------------------------------------------------------ Values

local function isPending(control)
	return control.newValue and control.value and control.newValue ~= control.value
end

local function anyPending()
	for _, control in ipairs(panel.controls) do
		if isPending(control) then return true end
	end
	return false
end

-- Puts back the values from before the changes that were not confirmed.
local function revert()
	for _, control in ipairs(panel.controls) do
		if isPending(control) then
			control:SetValue(control.value)
		end
		control.newValue = nil
	end
end

local function showValue(slider)
	local option = OPTIONS[slider.cvar]
	_G[slider:GetName() .. "Text"]:SetText(option.text .. ": " .. option.format:format(slider:GetValue()))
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
	if panel:IsVisible() then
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

local title = panel:CreateFontString(PANEL .. "Title", "ARTWORK", "GameFontNormalLarge")
title:SetPoint("TOPLEFT", 16, -16)
title:SetJustifyH("LEFT")
title:SetText(panel.name)

local subText = panel:CreateFontString(PANEL .. "SubText", "ARTWORK", "GameFontHighlightSmall")
subText:SetPoint("TOPLEFT", title, "BOTTOMLEFT", 0, -8)
subText:SetPoint("RIGHT", panel, "RIGHT", -32, 0)
subText:SetHeight(32)
subText:SetJustifyH("LEFT")
subText:SetJustifyV("TOP")
local SUBTEXT = "These controls change the look of the whole world. The interface stays as it is."
local SUBTEXT_NO_VULKAN = "These controls only work with the Vulkan renderer, which is not running now."

local styleBox = addBox("Style", nil, 44)
local enabled = addCheckbox("Enabled", "psxShader", styleBox, 12, -9)

local pictureBox = addBox("Picture", "Picture", 96, styleBox)
local resolution = addSlider("Resolution", "psxResolution", pictureBox, 16, -26)
local colorBits = addSlider("ColorBits", "psxColorBits", pictureBox, 204, -26)
local dither = addCheckbox("Dither", "psxDither", pictureBox, 12, -62)

local shapeBox = addBox("Shapes", "Models and Textures", 68, pictureBox)
local wobble = addSlider("Wobble", "psxWobble", shapeBox, 16, -26)
local warp = addSlider("Warp", "psxWarp", shapeBox, 204, -26)

-- The stock checkbox code greys these out while it is off.
enabled.dependentControls = { resolution, colorBits, dither, wobble, warp }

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
	if anyPending() then return end
	-- The client's own function: gxApi does not show a client that was started with -vulkan.
	local supported = not IsPsxShaderSupported or IsPsxShaderSupported()
	subText:SetText(supported and SUBTEXT or SUBTEXT_NO_VULKAN)
	refreshing = true
	BlizzardOptionsPanel_Refresh(self)
	refreshing = false
	for _, control in ipairs(self.controls) do
		control.newValue = nil
		if control.type == CONTROLTYPE_SLIDER then
			showValue(control)
		end
	end
end

BlizzardOptionsPanel_OnLoad(panel, nil, nil, setDefaults, refresh)

-- Escape and ForeverUI's close button hide the window without Cancel. A window hidden by Alt-Z still counts as shown.
VideoOptionsFrame:HookScript("OnHide", function(self)
	if not self:IsShown() then revert() end
end)
panel:RegisterEvent("PLAYER_LOGOUT")
panel:HookScript("OnEvent", function(_, event)
	if event == "PLAYER_LOGOUT" then revert() end
end)

-- OptionsFrame_AddCategory only appends, which puts the page after Stereo where that is listed. The list is not redrawn
-- here: the window does that itself when it opens, and doing it from an addon would taint the rows.
local categories = VideoOptionsFrame.categoryList
local position = #categories + 1
for i, category in ipairs(categories) do
	if category == VideoOptionsEffectsPanel then
		position = i + 1
	end
end
tinsert(categories, position, panel)

-- ForeverUI skins the stock pages from a fixed list of names; its own function does the same for this one.
if ForeverUI and ForeverUI.Settings and ForeverUI.Settings.Panel then
	ForeverUI.Settings.Panel(panel)
end
