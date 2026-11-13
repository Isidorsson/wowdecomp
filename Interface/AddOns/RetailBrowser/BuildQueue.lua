-- The Build SQL page's 1 Queue pane: a row per entry the build writes (BuildModel.lua's RB.BuildQueue) on the list-row
-- art, with its name and new entry, "from <source id> · display <id>" (or why it could not be built) and a status
-- tag (RB.QueueTag: Ready, Stock row wins, Failed, or where its write is while Apply runs). A click shows that row in
-- Review; right-click opens its copy menu (entry, source id, display), Shift+click and Ctrl+C over it copy its entry. The pane head counts the rows or says where an apply is, over a strip that fills row by row; the row being
-- written pulses and the list follows it. The footer names the next free entry and has Clear written.

local RB = RetailBrowser
local T = RB.THEME

local PAD = 6
local ROW_HEIGHT = 36
local ROW_GAP = 2
local FOOTER_HEIGHT = 30
local SCROLLBAR_SPACE = 20
local STRIP_HEIGHT = 3
local LIST_TOP = STRIP_HEIGHT + 6
local CLEAR_WIDTH = 116
local PULSE_SPEED = 5

local col = RB.buildQueueCol
local countText = RB.CreateText(RB.buildPanes.queue, "RetailBrowserLabelFont", "RIGHT")
countText:SetPoint("TOPRIGHT", -10, -9)

-- The apply's progress: written rows over the job's rows, red once it stops at a failed row.
local strip = RB.CreateFill(col, "ARTWORK", T.borderDim)
strip:ClearAllPoints()
strip:SetPoint("TOPLEFT", PAD, 0)
strip:SetPoint("TOPRIGHT", -PAD, 0)
strip:SetHeight(STRIP_HEIGHT)
local stripFill = RB.CreateFill(col, "OVERLAY", T.accent)
stripFill:ClearAllPoints()
stripFill:SetPoint("TOPLEFT", strip, "TOPLEFT")
stripFill:SetHeight(STRIP_HEIGHT)

local clear = RB.CreateButton(col, "Clear written", CLEAR_WIDTH, 20, function() RB.ClearWrittenRows() end)
clear:SetPoint("BOTTOMRIGHT", -PAD, 6)
RB.AttachTip(clear, "build_clearWritten")
local footer = RB.CreateText(col, "RetailBrowserLabelFont")
footer:SetPoint("BOTTOMLEFT", PAD + 4, 11)
footer:SetPoint("RIGHT", clear, "LEFT", -6, 0)

local scroll = CreateFrame("ScrollFrame", "RetailBrowserBuildQueue", col, "UIPanelScrollFrameTemplate")
scroll:SetPoint("TOPLEFT", PAD, -LIST_TOP)
scroll:SetPoint("BOTTOMRIGHT", -PAD - SCROLLBAR_SPACE, FOOTER_HEIGHT + 4)
local scrollBar = RetailBrowserBuildQueueScrollBar
local content = CreateFrame("Frame", nil, scroll)
content:SetSize(1, 1)
scroll:SetScrollChild(content)
scroll:HookScript("OnScrollRangeChanged", function(_, _, yRange) RB.Shown(scrollBar, (yRange or 0) > 0.5) end)
scroll:SetScript("OnSizeChanged", function(_, width) content:SetWidth(width) end)

local rows = {}

local function QueueRowClicked(self, mouse)
    RB.FocusPage()
    if mouse == "RightButton" then
        RB.ShowCopyMenu(RB.QueueRowCopy(self.item), nil, "Ctrl+C")
    elseif not (IsShiftKeyDown() and RB.CopyMain(RB.QueueRowCopy(self.item))) then
        RB.SelectBuildRow(self.index)
    end
end

local function CreateRow(i)
    local row = CreateFrame("Button", nil, content)
    row:SetHeight(ROW_HEIGHT)
    row:SetPoint("TOPLEFT", 0, -(i - 1) * (ROW_HEIGHT + ROW_GAP))
    row:SetPoint("RIGHT", content, "RIGHT", 0, 0)
    row.select = RB.PaintListRow(row, ROW_HEIGHT)
    row.entry = RB.CreateText(row, "RetailBrowserValueFont", "RIGHT")
    row.entry:SetPoint("TOPRIGHT", -10, -6)
    row.name = RB.CreateText(row, "RetailBrowserButtonFont")
    row.name:SetPoint("TOPLEFT", 10, -5)
    row.name:SetPoint("RIGHT", row.entry, "LEFT", -6, 0)
    row.tag = RB.CreateText(row, "RetailBrowserSmallFont", "RIGHT")
    row.tag:SetPoint("TOPRIGHT", -10, -20)
    row.line = RB.CreateText(row, "RetailBrowserLabelFont")
    row.line:SetPoint("TOPLEFT", 10, -20)
    row.line:SetPoint("RIGHT", row.tag, "LEFT", -6, 0)
    row:RegisterForClicks("LeftButtonUp", "RightButtonUp")
    row:SetScript("OnClick", QueueRowClicked)
    RB.AttachTip(row, "build_queueRow")
    RB.TrackCopyHover(row, function(self) return RB.QueueRowCopy(self.item) end)
    rows[i] = row
    return row
end

-- The second line: where the row comes from, why it could not be built, or why its write failed.
local function SecondLine(item, state, job)
    if state == "failed" then
        return "not written: " .. tostring(job.failed), T.bad
    elseif item.skipped then
        return item.note, T.bad
    end
    return item.from, T.label
end

local function PaintRow(row, item, selected)
    local job = RB.applyJob
    local state = job and item.entry and job.state[item.entry]
    for _, slice in ipairs(row.select) do
        RB.Shown(slice, selected)
    end
    local tag, tagColor = RB.QueueTag(item, state)
    row.tag:SetText(tag)
    RB.SetColor(row.tag, tagColor)
    row.tag:SetAlpha(1)
    local line, lineColor = SecondLine(item, state, job)
    row.line:SetText(line)
    RB.SetColor(row.line, lineColor)
    row.name:SetText(item.name)
    row.entry:SetText(item.entry or "")
    return state
end

-- The row being written pulses until its answer comes.
local writingRow
col:SetScript("OnUpdate", function()
    if writingRow then
        writingRow.tag:SetAlpha(0.35 + 0.65 * math.abs(math.sin(GetTime() * PULSE_SPEED)))
    end
end)

-- Keeps the row being written in the middle of the list.
local function Follow(index)
    scroll:UpdateScrollChildRect()
    local top = (index - 1) * (ROW_HEIGHT + ROW_GAP) - (scroll:GetHeight() - ROW_HEIGHT) / 2
    scroll:SetVerticalScroll(math.max(0, math.min(top, scroll:GetVerticalScrollRange())))
end

local function ShowProgress(job, queue)
    local written = job and RB.ApplyJobWritten(job) or 0
    RB.Shown(strip, job ~= nil)
    RB.Shown(stripFill, written > 0)
    if written > 0 then
        -- The pane is a fixed width; the strip (a texture between two anchors) can report a stale one.
        local stripWidth = RB.buildPanes.queue:GetWidth() - 2 * PAD
        stripFill:SetWidth(math.max(1, stripWidth * written / #job.rows))
        RB.SetVertex(stripFill, job.failed and T.bad or T.accent)
    end
    local running = job and not job.done and not job.failed
    local shown = #queue - #RB.WithoutWritten(queue, job)
    clear:SetLabel("Clear written " .. shown)
    RB.Shown(clear, shown > 0)
    clear:SetEnabled(not running)
end

-- queue: RB.BuildQueue's rows; selected: the index shown in Review; nextFree: the entry after the build.
function RB.ShowBuildQueue(queue, selected, nextFree)
    countText:SetText(RB.QueueCountText(#queue, RB.applyJob))
    content:SetSize(scroll:GetWidth() > 0 and scroll:GetWidth() or 230, math.max(1, #queue * (ROW_HEIGHT + ROW_GAP)))
    writingRow = nil
    local writingIndex
    for i, item in ipairs(queue) do
        local row = rows[i] or CreateRow(i)
        row.index, row.item = i, item
        if PaintRow(row, item, i == selected) == "writing" then
            writingRow, writingIndex = row, i
        end
        row:Show()
    end
    for i = #queue + 1, #rows do
        rows[i]:Hide()
    end
    footer:SetText(nextFree and ("Next free " .. RB.Colored(nextFree, T.text)) or "")
    -- The bar only when the rows do not fit (the range-changed hook misses a range that stays 0).
    RB.Shown(scrollBar, content:GetHeight() > scroll:GetHeight() + 0.5)
    ShowProgress(RB.applyJob, queue)
    if writingIndex then Follow(writingIndex) end
end
