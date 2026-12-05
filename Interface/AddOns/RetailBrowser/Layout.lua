-- The shell's layout maths, pure so Tests/ can run it: the bottom tabs (their order from RB.KINDS, the active one, and
-- labels that fit), the inspector's width (560 by default, at least 420, leaving the grid MAIN_MIN), whole grid rows of
-- a height, the Filters panel's cells in rows, the inspector's tabs on one row, chips that fit, the Overview's fact grid,
-- the primary action's width and when the keys go back to the game.

local RB = RetailBrowser

local Layout = {
    PAD = 10,                 -- Window edge to the outer columns.
    GAP = 8,                  -- Between columns.
    INSPECTOR_DEFAULT = 560,
    INSPECTOR_MIN = 420,
    INSPECTOR_STEP = 40,
    MAIN_MIN = 400,
}
RB.Layout = Layout

-- The bottom tabs: a tab per dataset (Ctrl+1..), then Favourites (F8), History (F9) and Build SQL (B). kind marks a
-- dataset tab.
local SAVED_TABS = {
    { key = "favourites", label = "Favourites", short = "Fav", hotkey = "F8" },
    { key = "history", label = "History", short = "His", hotkey = "F9" },
    { key = "build", label = "Build SQL", short = "SQL", hotkey = "B" },
}

function Layout.Tabs(kinds)
    local tabs = {}
    for i, kind in ipairs(kinds) do
        tabs[i] = { key = kind.key, label = kind.label, short = kind.label:sub(1, 3), hotkey = "Ctrl+" .. i, kind = true }
    end
    for _, tab in ipairs(SAVED_TABS) do
        tabs[#tabs + 1] = { key = tab.key, label = tab.label, short = tab.short, hotkey = tab.hotkey }
    end
    return tabs
end

-- state: RB.state; page: RB.page.
function Layout.ActiveTab(state, page)
    if page == "build" then
        return "build"
    end
    return state.source == "search" and state.kind or state.source
end

function Layout.TabText(label, count)
    if count == nil then
        return label
    end
    return label .. " (" .. count .. ")"
end

function Layout.BottomTabWidth(textWidth, padding, minWidth)
    return math.max(minWidth or 0, textWidth + 2 * padding)
end

-- tabs: { { label = text width, count = width the count adds, short = short label width } }. Counts go first, then
-- the labels shorten. Returns { counts, short, fits } (the tightest setting when nothing fits).
local TAB_MODES = { { counts = true, short = false }, { counts = false, short = false }, { counts = false, short = true } }

local function BottomTabsWidth(tabs, mode, padding, gap, minWidth)
    local width = 0
    for i, tab in ipairs(tabs) do
        local text = (mode.short and tab.short or tab.label) + (mode.counts and tab.count or 0)
        width = width + Layout.BottomTabWidth(text, padding, minWidth) + (i > 1 and gap or 0)
    end
    return width
end

function Layout.FitBottomTabs(tabs, width, padding, gap, minWidth)
    for _, mode in ipairs(TAB_MODES) do
        if BottomTabsWidth(tabs, mode, padding, gap, minWidth) <= width then
            return { counts = mode.counts, short = mode.short, fits = true }
        end
    end
    return { counts = false, short = true, fits = false }
end

-- The window width the pads and the gap between the main column and the inspector take.
function Layout.ColumnsChrome()
    return 2 * Layout.PAD + Layout.GAP
end

function Layout.InspectorWidth(wanted, windowWidth)
    local most = windowWidth - Layout.ColumnsChrome() - Layout.MAIN_MIN
    return math.max(Layout.INSPECTOR_MIN, math.min(most, wanted or Layout.INSPECTOR_DEFAULT))
end

function Layout.StepInspector(width, delta, windowWidth)
    return Layout.InspectorWidth(width + delta * Layout.INSPECTOR_STEP, windowWidth)
end

function Layout.GridRows(height, chrome, rowHeight, maxRows)
    return math.max(1, math.min(maxRows, math.floor((height - chrome) / rowHeight)))
end

-- The Filters panel's cells (their widths, in order) in rows of width, gap between them: each cell's x and row, and
-- the rows used. A cell wider than a row still gets one to itself.
function Layout.FlowCells(widths, width, gap)
    local places, row, x = {}, 0, 0
    for i, cellWidth in ipairs(widths) do
        if row == 0 or (x > 0 and x + gap + cellWidth > width) then
            row, x = row + 1, 0
        elseif x > 0 then
            x = x + gap
        end
        places[i] = { x = x, row = row }
        x = x + cellWidth
    end
    return { places = places, rows = row }
end

-- The inspector's tabs on one row: full labels at the widest padding, else short labels, else tighter padding.
-- tabs: { { full = label width, short = short label width or nil, extra = count bubble width } }.
-- Returns { short, padding, fits } (the tightest setting when nothing fits).
Layout.TAB_PADDINGS = { 16, 10, 6 }

local function TabsWidth(tabs, short, padding, gap)
    local width = 0
    for i, tab in ipairs(tabs) do
        width = width + (short and tab.short or tab.full) + tab.extra + padding + (i > 1 and gap or 0)
    end
    return width
end

function Layout.FitTabs(tabs, width, gap)
    local paddings = Layout.TAB_PADDINGS
    if TabsWidth(tabs, false, paddings[1], gap) <= width then
        return { short = false, padding = paddings[1], fits = true }
    end
    for _, padding in ipairs(paddings) do
        if TabsWidth(tabs, true, padding, gap) <= width then
            return { short = true, padding = padding, fits = true }
        end
    end
    return { short = true, padding = paddings[#paddings], fits = false }
end

-- Clear filters' label: it counts the filters when some of their chips are hidden.
function Layout.ClearFiltersLabel(count, shown)
    if shown >= count then
        return "Clear filters"
    end
    return "Clear " .. count .. (count == 1 and " filter" or " filters")
end

-- How many of the chips (their widths, in order, gap between them) fit in room: the rest stay hidden.
function Layout.FitChips(widths, room, gap)
    local used = 0
    for i, width in ipairs(widths) do
        used = used + (i > 1 and gap or 0) + width
        if used > room then
            return i - 1
        end
    end
    return #widths
end

-- How the player wearing an item is framed: x is the distance (more negative is further back), z the height (more
-- negative frames higher on the body), facing the turn (positive brings the right hand toward you). Measured in game
-- in the player model's fixed box (Layout.ModelBox, PLAYER_ASPECT): the whole body at 0 fills about four fifths of its height; the
-- player model has a camera about 2.5 in front, so distance zooms.
Layout.WHOLE_VIEW = { x = 0, z = -0.05, facing = 0 }
local NEAR = 1
local HEAD_VIEW = { x = NEAR, z = -0.5, facing = 0 }
local CHEST_VIEW = { x = NEAR, z = -0.2, facing = 0 }
local WAIST_VIEW = { x = NEAR, z = 0, facing = 0 }
local RIGHT_HAND_VIEW = { x = NEAR, z = 0, facing = 0.9 }
local LEFT_HAND_VIEW = { x = NEAR, z = 0, facing = -0.9 }
local TWO_HAND_VIEW = { x = Layout.WHOLE_VIEW.x, z = Layout.WHOLE_VIEW.z, facing = 0.6 }

-- By InventoryType. Rings, trinkets, bags, ammo, quivers and relics draw nothing on the body: the whole view.
local ITEM_VIEWS = {
    [1] = HEAD_VIEW, [2] = HEAD_VIEW, [3] = HEAD_VIEW,
    [4] = CHEST_VIEW, [5] = CHEST_VIEW, [19] = CHEST_VIEW, [20] = CHEST_VIEW,
    [6] = WAIST_VIEW, [9] = WAIST_VIEW, [10] = WAIST_VIEW,
    [7] = { x = NEAR, z = 0.25, facing = 0 },
    [8] = { x = NEAR, z = 0.55, facing = 0 },
    [16] = { x = 0.5, z = -0.15, facing = math.pi },
    [13] = RIGHT_HAND_VIEW, [21] = RIGHT_HAND_VIEW, [25] = RIGHT_HAND_VIEW, [26] = RIGHT_HAND_VIEW,
    [14] = LEFT_HAND_VIEW, [22] = LEFT_HAND_VIEW, [23] = LEFT_HAND_VIEW,
    [17] = TWO_HAND_VIEW,
    [15] = { x = Layout.WHOLE_VIEW.x, z = Layout.WHOLE_VIEW.z, facing = -0.6 },
}

function Layout.ItemView(inventoryType)
    return ITEM_VIEWS[inventoryType or 0] or Layout.WHOLE_VIEW
end

-- A creature or mount display has no camera, so distance does nothing and its size is set by scale instead. A
-- humanoid fits whole, with head room, at 0.58 in the default box (262 px of model height; the model stands on the
-- box's bottom, so a bigger scale loses the head first); the scale follows the box's height, and big creature types
-- (their fit value) and big display scales shrink it further.
local DISPLAY_FULL_HEIGHT = 262 / 0.58
local DISPLAY_TYPE_SHRINK = 0.2

function Layout.DisplayScale(boxHeight, typeFit, displayScale)
    if not boxHeight or boxHeight <= 0 then
        return 1
    end
    local scale = math.min(1, boxHeight / DISPLAY_FULL_HEIGHT)
    return scale / (1 + (typeFit or 0) * DISPLAY_TYPE_SHRINK) / math.max(1, displayScale or 1)
end

-- The SQL box's width: the visible width when it wraps, else wide enough for the longest line (it scrolls sideways).
function Layout.SqlBoxWidth(wrap, visible, longest, padding)
    if wrap then
        return visible
    end
    return math.max(visible, longest + padding)
end

-- What a click on a grid row does: "menu" (right-click: check, open and copy), "range" (Shift, checkbox included),
-- "toggle" (the checkbox or Ctrl) or "focus".
function Layout.RowClickAction(mouse, onBox, shift, ctrl)
    if mouse == "RightButton" then
        return "menu"
    elseif shift then
        return "range"
    elseif onBox or ctrl then
        return "toggle"
    end
    return "focus"
end

-- The checkbox strip at a list row's left edge (the box and its margin): a press there checks the row.
Layout.ROW_CHECK_WIDTH = 26

function Layout.OnRowCheck(cursorX, rowLeft)
    return cursorX - rowLeft < Layout.ROW_CHECK_WIDTH
end

-- The grid row under the cursor while dragging over the checkboxes, clamped to the visible rows: gridTop and cursorY
-- in the same units, rowsTop the rows' distance below the grid's top, offset the scrolled-past rows.
function Layout.RowUnderCursor(gridTop, cursorY, rowsTop, rowHeight, offset, visible)
    local row = math.floor((gridTop - rowsTop - cursorY) / rowHeight) + 1
    return offset + math.max(1, math.min(visible, row))
end

-- The Overview's fact grid: label/value pairs in two columns side by side, filled row by row, or one column when two
-- would be narrower than minColumn. Returns { columns, width (a column's), places = { { x, row } }, rows }.
function Layout.FactGrid(count, width, gap, minColumn)
    local columns = (width - gap) / 2 >= minColumn and 2 or 1
    local columnWidth = columns == 2 and (width - gap) / 2 or width
    local places = {}
    for i = 1, count do
        local column = (i - 1) % columns
        places[i] = { x = column * (columnWidth + gap), row = math.floor((i - 1) / columns) + 1 }
    end
    return { columns = columns, width = columnWidth, places = places, rows = math.ceil(count / columns) }
end

-- The row-hover preview shows once the mouse has rested on a row this long, every time: a model load costs the main
-- thread (an item worn, a display built), so sweeping the list must load none of the rows it passes.
Layout.HOVER_DELAY = 0.2

-- A preview loads a creature display only once the prefetch (RetailPrefetchState: "ready", "pending" or "idle") has
-- prepared it, so the main thread reads it from the caches instead of converting it: "load", "wait", or "request" it
-- again (another selection replaced it). After PREFETCH_WAIT_MAX seconds it loads anyway; without a prefetch (nil
-- state) at once.
Layout.PREFETCH_WAIT_MAX = 5

function Layout.ModelGate(state, waited)
    if state == nil or state == "ready" or waited >= Layout.PREFETCH_WAIT_MAX then
        return "load"
    end
    return state == "pending" and "wait" or "request"
end

-- A preview model's box: a fixed shape (width over height), as tall as the preview allows. A model with a camera (the
-- player, humanoid displays) takes its field of view as a diagonal (wowdecomp Gxu.cpp GxuXformCreateProjection_SG), so
-- the vertical view narrows as the box widens; one shape keeps each view framing the body the same in any box. The
-- player's box is a portrait; a display's is square, for mounts and long creatures.
Layout.PLAYER_ASPECT = 0.8
Layout.DISPLAY_ASPECT = 1

function Layout.ModelBox(width, height, aspect)
    if width >= height * aspect then
        return height * aspect, height
    end
    return width, width / aspect
end

-- The inspector's primary action button: its label and key hint (textWidth) with padding each side, within
-- ACTION_MIN..ACTION_MAX, so it does not stretch across the action bar.
Layout.ACTION_PADDING = 12
Layout.ACTION_MIN = 120
Layout.ACTION_MAX = 200

function Layout.ActionButtonWidth(textWidth)
    return math.max(Layout.ACTION_MIN, math.min(Layout.ACTION_MAX, textWidth + 2 * Layout.ACTION_PADDING))
end

-- Whether the key owner hands the keys back to the game: the grid and the Build page do once the mouse is off the
-- window, unless a box is being typed in; the boxes keep them until they lose focus.
local RELEASED_ON_LEAVE = { grid = true, build = true }

function Layout.ReleasesKeys(owner, mouseOver, typing)
    return RELEASED_ON_LEAVE[owner] == true and not mouseOver and not typing
end

-- The status bar's hint key for the key owner (a key of hints): the owner's own, else the game's, which on the Build
-- page points at the page ("gameBuild") rather than the list.
function Layout.KeyHint(owner, page, hints)
    if owner ~= "game" and hints[owner] then
        return owner
    end
    return page == "build" and "gameBuild" or "game"
end
