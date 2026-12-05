-- The 3D previews. The inspector's (on Overview only): two DressUpModels in a near-black inset well, one shown at a
-- time. The player model wears an item display or a whole set (TryOnDisplay) and is framed on the item's slot
-- (Layout.ItemView: a helm shows the head, a shield turns the left side toward you). The display model shows a
-- creature or mount display (SetDisplayInfo, dressed and baked for humanoid NPCs) whole, sized by scale
-- (Layout.DisplayScale). They are kept apart because a model that once had the player's camera frames displays
-- differently. Drag turns the model and the wheel zooms; the tool row under it (PreviewTools.lua) turns, zooms, fits
-- and picks the display. The hover preview: one shared model shown after the mouse rests on a list row.

local RB = RetailBrowser
local T = RB.THEME
local Layout = RB.Layout

local PREVIEW_DELAY = 0.25
local SCROLL_QUIET = 0.2
RB.PREVIEW_TOOLBAR = 26
local TOOLBAR_HEIGHT = RB.PREVIEW_TOOLBAR
local INSET = 4
-- A zoom step: this much nearer for the player model, this factor larger for a display.
local PLAYER_ZOOM_STEP = 0.15
local DISPLAY_ZOOM_FACTOR = 1.15
-- How big a creature looks for its fit, per retail creature type (Beast 1, Dragonkin 2, Elemental 4, Giant 5,
-- Mechanical 9); mounts are a little bigger (Layout.DisplayScale shrinks by it).
local FIT_BY_TYPE = { [1] = 1, [2] = 4.5, [4] = 1.5, [5] = 3.5, [9] = 1.5 }
local FIT_MOUNT = 2.5

local slot = RB.inspectorPreviewSlot
-- The well's border sits outside its fill, so the fill is inset by it to keep the border inside the slot.
local WELL_INSET = RB.CHROME.inner
local back = CreateFrame("Frame", nil, slot)
back:SetPoint("TOPLEFT", WELL_INSET, -WELL_INSET)
back:SetPoint("BOTTOMRIGHT", -WELL_INSET, TOOLBAR_HEIGHT + WELL_INSET)
RB.PaintModelBackdrop(back)

-- The caption is a region of the backdrop: a child frame draws over its parent's regions, so on the slot the opaque
-- backdrop would hide it.
local caption = RB.CreateText(back, "RetailBrowserLabelFont", "CENTER")
caption:SetPoint("BOTTOMLEFT", 6, 6)
caption:SetPoint("BOTTOMRIGHT", -6, 6)

local function CreateModel(name)
    local model = CreateFrame("DressUpModel", name, slot)
    -- Siblings on one level draw in no fixed order: keep the model above the opaque backdrop.
    model:SetFrameLevel(back:GetFrameLevel() + 1)
    model:SetPoint("TOPLEFT", INSET, -INSET)
    model:SetPoint("BOTTOMRIGHT", -INSET, TOOLBAR_HEIGHT + INSET)
    model:EnableMouse(true)
    model:EnableMouseWheel(true)
    model:Hide()
    return model
end

local playerModel = CreateModel("RetailBrowserPreview")
local displayModel = CreateModel("RetailBrowserDisplayPreview")

-- Each model stands in a box of a fixed shape on the preview's floor (Layout.ModelBox), so it frames the body the same
-- however wide the inspector is.
local function FitBox(model, aspect)
    local width, height = Layout.ModelBox(slot:GetWidth() - 2 * INSET, slot:GetHeight() - TOOLBAR_HEIGHT - 2 * INSET, aspect)
    model:ClearAllPoints()
    model:SetSize(math.max(1, width), math.max(1, height))
    model:SetPoint("BOTTOM", slot, "BOTTOM", 0, TOOLBAR_HEIGHT + INSET)
end

local function FitBoxes()
    FitBox(playerModel, Layout.PLAYER_ASPECT)
    FitBox(displayModel, Layout.DISPLAY_ASPECT)
end
FitBoxes()
local active = displayModel
-- The player model's view (distance, height, facing) and the display model's fitted scale; zoom counts steps from them.
local view, displayScale, zoom = Layout.WHOLE_VIEW, 1, 0

local function Use(model)
    active = model
    RB.Shown(playerModel, model == playerModel)
    RB.Shown(displayModel, model == displayModel)
end

local function ApplyView()
    if active == playerModel then
        playerModel:SetPosition(view.x + zoom * PLAYER_ZOOM_STEP, 0, view.z)
    else
        displayModel:SetPosition(0, 0, 0)
        displayModel:SetModelScale(displayScale * DISPLAY_ZOOM_FACTOR ^ zoom)
    end
end

local function ResetView()
    zoom = 0
    active:SetFacing(active == playerModel and view.facing or 0)
    ApplyView()
end

for _, model in ipairs({ playerModel, displayModel }) do
    RB.AttachTip(model, "preview")
    model:SetScript("OnMouseDown", function(self)
        RB.FocusGrid()
        self.dragX = GetCursorPosition()
        self.dragFacing = self:GetFacing()
    end)
    model:SetScript("OnMouseUp", function(self) self.dragX = nil end)
    model:SetScript("OnMouseWheel", function(self, delta) RB.ZoomPreview(delta) end)
    model:SetScript("OnUpdate", function(self)
        if self.dragX then
            local x = GetCursorPosition()
            self:SetFacing(self.dragFacing + (x - self.dragX) / 80)
        end
    end)
end

local function Wear(target, displayId, inventoryType, sheathe, classId, subclassId)
    return displayId and displayId > 0 and target:TryOnDisplay(displayId, inventoryType or 0, sheathe or 0, classId or 0, subclassId or 0)
end

local function WearItem(target, item, look)
    target:SetUnit("player")
    look = look or (item.appearances and item.appearances[1])
    return look and Wear(target, look.displayId, item.inventoryType, item.sheatheType, item.classId, item.subclassId)
end

-- A transmog set lists every item of each look (often several per slot): the first of each slot is worn.
local function WearPieces(target, pieces, slots)
    local worn = 0
    for _, piece in ipairs(pieces) do
        local slotId = piece.inventoryType == 20 and 5 or piece.inventoryType
        if not slots[slotId] and Wear(target, piece.displayId, piece.inventoryType) then
            slots[slotId] = true
            worn = worn + 1
        end
    end
    return worn
end

local function WearSet(target, set)
    target:SetUnit("player")
    target:Undress()
    return WearPieces(target, set.pieces or {}, {})
end

-- Whether an entry is shown as the player wearing it (items, sets, item models) rather than as a display.
local function WornByPlayer(d)
    return d.kind == "item" or d.kind == "set" or (d.kind == "model" and not d.creature)
end

-- Shows an entry on a model; the caption text and, when the player wears it, the view of the worn slot.
local function ShowOn(target, d, picked)
    if d.kind == "item" then
        local worn = WearItem(target, d, picked)
        return worn and ("on you, display " .. picked.displayId) or "this slot has no model", Layout.ItemView(d.inventoryType)
    elseif d.kind == "set" then
        return WearSet(target, d) .. " slots worn, " .. #(d.pieces or {}) .. " pieces", Layout.WHOLE_VIEW
    elseif d.kind == "model" and not d.creature then
        local user = picked or (d.users and d.users[1])
        local item = user and RB.DetailsOf("item", user.id)
        local text = item and WearItem(target, item) and ("on you, item " .. user.id) or "no item to wear"
        return text, Layout.ItemView(item and item.inventoryType)
    end
    local display = RB.ActionDisplay(d)
    if not display then
        return "no display"
    end
    target:SetDisplayInfo(display)
    return "Display " .. display
end

-- The display model's scale that shows a creature or mount whole in the box.
local function FitScale(d, picked)
    local typeFit = d.kind == "mount" and FIT_MOUNT or FIT_BY_TYPE[d.type or 0] or 0
    return Layout.DisplayScale(slot:GetHeight() - TOOLBAR_HEIGHT - 2 * INSET, typeFit, picked and picked.scale)
end

-- What the preview shows now, drawn again when the model's place settles (an entry, or the checked rows worn).
local redraw

function RB.Preview(d)
    if not d then
        return
    end
    redraw = function() RB.Preview(RB.details) end
    local picked = RB.Picked(d)
    Use(WornByPlayer(d) and playerModel or displayModel)
    local text, worn = ShowOn(active, d, picked)
    view = worn or Layout.WHOLE_VIEW
    displayScale = FitScale(d, picked)
    ResetView()
    caption:SetText(text)
end

function RB.FitPreview()
    ResetView()
end

function RB.ZoomPreview(steps)
    zoom = zoom + steps
    ApplyView()
end

function RB.TurnPreview(radians)
    active:SetFacing(active:GetFacing() + radians)
end

-- A model frame keeps the projection of the place and size it was first drawn at: when the box moves or changes size
-- (the inspector's width, the notice above it, Overview shown again) it is hidden and shown to take the new one, and
-- drawn again. The refresh waits until the place has held for a few frames, so the model's rect has caught up.
local SETTLE_FRAMES = 3
local placeWatch, place, still = CreateFrame("Frame", nil, slot), "", 0
slot:SetScript("OnShow", function() place, still = "", 0 end)
placeWatch:SetScript("OnUpdate", function()
    local now = string.format("%.1f %.1f %.1f %.1f", slot:GetLeft() or 0, slot:GetTop() or 0, slot:GetRight() or 0, slot:GetBottom() or 0)
    if now ~= place then
        place, still = now, 0
        return
    end
    still = still + 1
    if still ~= SETTLE_FRAMES then
        return
    end
    FitBoxes()
    active:Hide()
    active:Show()
    if redraw then
        redraw()
    end
end)

local function WearAll(list)
    Use(playerModel)
    playerModel:SetUnit("player")
    playerModel:Undress()
    local slots, worn = {}, 0
    for _, d in ipairs(list) do
        if d.kind == "item" then
            local look = d.appearances and d.appearances[1]
            worn = worn + WearPieces(playerModel, look and { { inventoryType = d.inventoryType, displayId = look.displayId } } or {}, slots)
        elseif d.kind == "set" then
            worn = worn + WearPieces(playerModel, d.pieces or {}, slots)
        end
    end
    caption:SetText(worn .. " slots worn from " .. #list .. " rows")
    view = Layout.WHOLE_VIEW
    ResetView()
end

-- Wears every checked item and set at once (the footer's Try on), on Overview.
function RB.TryOnAll(list)
    redraw = function() WearAll(list) end
    RB.ShowInspectorTab("overview")
    WearAll(list)
end

-- The creature display a preview of d builds (worn kinds build none) and its prefetch state; no state without the
-- client's prefetch.
local function PrefetchState(d)
    local display = not WornByPlayer(d) and RB.ActionDisplay(d)
    if not display or type(RetailPrefetchState) ~= "function" then
        return nil, display
    end
    return RetailPrefetchState(display), display
end

-- Whether a preview of d may build its model now (Layout.ModelGate), asking for the prefetch again when another
-- selection replaced it and mayRequest.
local function Gate(d, since, mayRequest)
    local state, display = PrefetchState(d)
    local gate = Layout.ModelGate(state, GetTime() - since)
    if gate == "request" and mayRequest then
        RetailPrefetch("display", display)
    end
    return gate == "load", display
end

-- The inspector preview follows the focused row after a pause (arrowing through rows loads one model at the end);
-- now skips the pause. Either way a creature display is built once the prefetch has prepared it.
function RB.SchedulePreview(now)
    RB.previewSince = GetTime()
    RB.previewAt = RB.previewSince + (now and 0 or PREVIEW_DELAY)
end

local function PreviewWhenPrepared()
    local d = RB.details
    local ready, display = true, nil
    if d then
        ready, display = Gate(d, RB.previewSince, true)
    end
    RB.previewWaiting = not ready
    if not ready then
        caption:SetText("Preparing display " .. display .. "...")
        return
    end
    RB.previewAt = nil
    RB.Preview(d)
    if d then RB.RememberViewed(d.kind, d.id, d.name) end
end

-- Hover preview: one shared model on an opaque card.
local hover = CreateFrame("Frame", "RetailBrowserHover", UIParent)
hover:SetSize(170, 210)
hover:SetFrameStrata("TOOLTIP")
hover:SetBackdrop(RB.PANEL_BACKDROP)
RB.SetBack(hover, T.panel)
RB.SetBorder(hover, T.border)
hover:Hide()
local hoverModel = CreateFrame("DressUpModel", "RetailBrowserHoverModel", hover)
hoverModel:SetPoint("TOPLEFT", 4, -4)
hoverModel:SetPoint("BOTTOMRIGHT", -4, 16)
local hoverCaption = RB.CreateText(hover, "RetailBrowserLabelFont", "CENTER")
hoverCaption:SetPoint("BOTTOMLEFT", 4, 4)
hoverCaption:SetPoint("BOTTOMRIGHT", -4, 4)

-- The inspector's preview goes first: while it waits for its display, a hover asks for no prefetch, as that would
-- replace the inspector's.
function RB.HoverRow(row)
    local entry = RB.rows[row.index]
    RB.hoverRow, RB.hoverEntry = row, entry
    RB.hoverSince = GetTime()
    RB.hoverAt = entry and RB.hoverSince + Layout.HOVER_DELAY
    if entry and not RB.previewWaiting then
        RB.Prefetch(entry.kind, entry.id)
    end
end

function RB.HoverEnd()
    RB.hoverRow, RB.hoverEntry, RB.hoverAt = nil, nil, nil
    hover:Hide()
end

local function PlaceHover(row)
    local scale = row:GetEffectiveScale() / UIParent:GetEffectiveScale()
    local x = GetCursorPosition() / UIParent:GetEffectiveScale()
    hover:ClearAllPoints()
    hover:SetPoint("BOTTOMLEFT", UIParent, "BOTTOMLEFT", x + 24, row:GetBottom() * scale - 60)
    hover:SetClampedToScreen(true)
    hover:Show()
end

-- The card shows at once; its model once the display is prepared (until then the card says so, empty). True when done.
local function ShowHover()
    local row, entry = RB.hoverRow, RB.hoverEntry
    local d = entry and (entry.d or RB.DetailsOf(entry.kind, entry.id))
    if not d or not row:IsVisible() then
        return true
    end
    local ready, display = Gate(d, RB.hoverSince, not RB.previewWaiting)
    if not ready then
        if not hover:IsShown() then
            PlaceHover(row)
            hoverModel:ClearModel()
            hoverCaption:SetText("Preparing display " .. display .. "...")
        end
        return false
    end
    PlaceHover(row)
    local list = RB.PickList(d)
    local text = ShowOn(hoverModel, d, list[1])
    hoverModel:SetFacing(0)
    hoverCaption:SetText(text or "")
    return true
end

local timer = CreateFrame("Frame", nil, RB.frame)
timer:SetScript("OnUpdate", function()
    local now = GetTime()
    if RB.previewAt and now >= RB.previewAt then
        PreviewWhenPrepared()
    end
    if RB.hoverAt and now >= RB.hoverAt then
        if RB.scrolledAt and now - RB.scrolledAt < SCROLL_QUIET then
            RB.hoverAt = now + SCROLL_QUIET
        elseif ShowHover() then
            RB.hoverAt = nil
        end
    end
end)
RB.frame:HookScript("OnHide", RB.HoverEnd)
