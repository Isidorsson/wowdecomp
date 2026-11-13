-- Build SQL's apply: Apply to world DB asks in the page's confirm bar, then writes the build's rows one at a time
-- (RB.applyJob, BuildModel.lua), each answer sending the next, until the last is written or one fails; Retry sends the
-- rows not written yet. Loaded after Build.lua, whose RB.ApplyRunning and RB.RefreshBuildView it uses.

local RB = RetailBrowser
local T = RB.THEME

-- The Apply button: "Writing..." while rows go out, "Retry N rows" after a failed row.
function RB.RefreshApplyButton()
    local job = RB.applyJob
    if RB.ApplyRunning() then
        RB.SetApplyButton("Writing...", false)
    elseif job and job.failed then
        RB.SetApplyButton("Retry " .. RB.ApplyJobRemaining(job) .. " rows", true)
    else
        RB.SetApplyButton("Apply to world DB", RB.buildResult ~= nil)
    end
end

-- Writes to the live world DB, so Apply first asks in the page's confirm bar: the whole build, or after a failed
-- row the rows not written yet.
local pendingRows

function RB.AskApply()
    local job, result = RB.applyJob, RB.buildResult
    if job and job.failed then
        local remaining = RB.ApplyJobRemaining(job)
        RB.ShowApplyConfirm(string.format("Retry the %d rows not written, from row %d / %d? Rows already written are not sent again.",
            remaining, job.index, #job.rows), remaining)
        return
    end
    if not result or RB.ApplyRunning() then
        return
    end
    pendingRows = RB.ApplyRows(RB.BuildFullSql())
    if #pendingRows == 0 then
        return
    end
    RB.ShowApplyConfirm(RB.ApplyConfirmText(RB.BuildTables(RB.buildQueue or {}), result.firstEntry, result.nextEntry),
        result.nextEntry - result.firstEntry)
end

local function ApplyDone(job)
    local text = string.format("%d %s written.", #job.rows, #job.rows == 1 and "row" or "rows")
    RB.SetBuildStatus(RB.Colored("Applied: ", T.good) .. text)
    RB.Print("applied: " .. text)
end

local function ApplyStopped(job, row, text)
    RB.SetBuildStatus(RB.Colored(string.format("Row %d (entry %d) not written: ", job.index, row.entry), T.bad) .. text
        .. RB.Colored(string.format("  %d rows not written: Retry sends them.", RB.ApplyJobRemaining(job)), T.label))
    RB.Print(string.format("row %d / %d (entry %d) failed: %s", job.index, #job.rows, row.entry, text))
end

-- Sends the job's next row; the server's answer sends the one after, until the last is written or one fails.
local function SendNextRow()
    local job = RB.applyJob
    local row = RB.ApplyJobNext(job)
    if not row then
        if job.done then ApplyDone(job) end
        RB.RefreshBuildView()
        return
    end
    RB.SetBuildStatus(RB.ApplyProgressText(job.index, #job.rows, row.entry))
    local started = RB.ApplySql(row.entry, row.entry, row.sql, function(ok, text)
        RB.ApplyJobFinished(job, ok, text)
        if ok then
            return SendNextRow()
        end
        ApplyStopped(job, row, text)
        RB.RefreshBuildView()
    end)
    if not started then
        RB.ApplyJobFinished(job, false, "another apply is still running")
    end
    RB.RefreshBuildView()
end

function RB.ApplyBuildSql()
    RB.HideApplyConfirm()
    local job = RB.applyJob
    if job and job.failed then
        RB.ApplyJobRetry(job)
    elseif pendingRows and #pendingRows > 0 and not RB.ApplyRunning() then
        RB.applyJob, pendingRows = RB.ApplyJob(pendingRows), nil
    else
        return
    end
    SendNextRow()
end
