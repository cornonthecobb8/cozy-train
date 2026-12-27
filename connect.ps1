# Connects the cozy train to the AI agents installed on this PC, or disconnects it with -Remove.
# It only adds or removes the train's own hooks, and backs up any settings file before changing it.
param([switch]$Remove, [string]$Only, [string]$HomeDir = $env:USERPROFILE)
$ErrorActionPreference = 'Stop'
# Agents call a copy in ~\.cozy-train, so the train's own folder can be moved or deleted without breaking them.
$exe = Join-Path $HomeDir '.cozy-train\cozy-train.exe'
if (-not $Remove) {
    $new = Join-Path $PSScriptRoot 'cozy-train.exe'
    if (-not (Test-Path $new)) { throw "cozy-train.exe is missing. Run build.bat first." }
    New-Item -ItemType Directory -Force (Split-Path $exe) | Out-Null
    for ($i = 0; ; $i++) { try { Copy-Item $new $exe -Force; break } catch { if ($i -ge 10) { throw }; Start-Sleep -Milliseconds 100 } }   # an agent may be using it right now
}
$plain = $exe      # some agents take one command line, where quotes are not reliable, so use the short name if there is a space
if ($plain -match ' ' -and (Test-Path $exe)) { $plain = (New-Object -ComObject Scripting.FileSystemObject).GetFolder((Split-Path $exe)).ShortPath + '\cozy-train.exe' }

function Save-Json($path, $data) {
    $dir = Split-Path $path; if (-not (Test-Path $dir)) { New-Item -ItemType Directory $dir | Out-Null }
    if ((Test-Path $path) -and -not (Test-Path "$path.before-cozy-train")) { Copy-Item $path "$path.before-cozy-train" }
    [IO.File]::WriteAllText($path, ($data | ConvertTo-Json -Depth 50), (New-Object Text.UTF8Encoding $false))
}
function Test-Ours($entry) { ($entry | ConvertTo-Json -Depth 20 -Compress) -match 'cozy-train\.exe' }

# Each agent: folder that shows it is installed, file that holds its hooks, and event -> mood
$agents = @(
    @{ Name = 'Claude Code'; Folder = '.claude'; File = '.claude\settings.json'; Style = 'claude'; Events = @(
        @('UserPromptSubmit','work'), @('PostToolUse','work'), @('PostToolUseFailure','work'), @('PermissionRequest','need'),
        @('Notification','need','permission_prompt|elicitation_dialog'), @('PreToolUse','need','AskUserQuestion'),
        @('Stop','done'), @('StopFailure','done'), @('Interrupt','done'), @('SessionEnd','end')) }
    @{ Name = 'Codex'; Folder = '.codex'; File = '.codex\hooks.json'; Style = 'codex'; Note = 'Codex will ask you to review these hooks before it runs them.'; Events = @(
        @('UserPromptSubmit','work'), @('PostToolUse','work'), @('PermissionRequest','need'), @('Stop','done'), @('Interrupt','done'), @('SessionEnd','end')) }
    @{ Name = 'Cursor'; Folder = '.cursor'; File = '.cursor\hooks.json'; Style = 'cursor'; Note = 'Cursor has no "needs approval" event, so the lantern will not light for it.'; Events = @(
        @('beforeSubmitPrompt','work'), @('postToolUse','work'), @('postToolUseFailure','work'), @('stop','done'), @('sessionEnd','end')) }
    @{ Name = 'Copilot CLI'; Folder = '.copilot'; File = '.copilot\hooks\cozy-train.json'; Style = 'copilot'; Events = @(
        @('userPromptSubmitted','work'), @('postToolUse','work'), @('postToolUseFailure','work'), @('permissionRequest','need'), @('agentStop','done'), @('sessionEnd','end')) }
    @{ Name = 'Gemini CLI'; Folder = '.gemini'; File = '.gemini\settings.json'; Style = 'gemini'; Events = @(
        @('BeforeAgent','work'), @('AfterTool','work'), @('Notification','need'), @('AfterAgent','done'), @('SessionEnd','end')) }
)

foreach ($a in $agents) {
    if ($Only -and $a.Style -ne $Only) { continue }
    if (-not (Test-Path (Join-Path $HomeDir $a.Folder))) { continue }
    $path = Join-Path $HomeDir $a.File
    try {
        $text = if (Test-Path $path) { [IO.File]::ReadAllText($path) } else { '' }
        $had = $text -match 'cozy-train\.exe'
        if ($Remove -and -not $had) { continue }
        if ($a.Style -eq 'copilot' -and $Remove) { Remove-Item $path; "$($a.Name): disconnected"; continue }
        if (-not $Remove -and $had -and ($text.Replace('\\','\').Replace('/','\')).Contains($(if ($a.Style -in 'claude','copilot') { $exe } else { $plain }))) { "$($a.Name): already connected"; continue }

        $data = if ($text.Trim()) { $text | ConvertFrom-Json } else { [pscustomobject]@{} }
        if ($a.Style -in 'cursor','copilot' -and -not $data.PSObject.Properties['version']) { $data | Add-Member version 1 }
        if (-not $data.PSObject.Properties['hooks']) { $data | Add-Member hooks ([pscustomobject]@{}) }
        foreach ($p in @($data.hooks.PSObject.Properties)) {                      # take out any older train hooks
            if (-not (Test-Ours $p.Value)) { continue }
            $keep = @($p.Value | Where-Object { -not (Test-Ours $_) })
            if ($keep.Count) { $p.Value = $keep } else { $data.hooks.PSObject.Properties.Remove($p.Name) }
        }
        if (-not $Remove) {
            if ($plain -match ' ' -and $a.Style -notin 'claude','copilot') { throw 'your user folder has a space in its name, which this agent cannot handle' }
            foreach ($e in $a.Events) {
                $event, $mood, $matcher = $e
                $line = "$plain --hook $mood --as $($a.Style)"
                $entry = switch ($a.Style) {
                    'claude'  { [ordered]@{ hooks = @([ordered]@{ type = 'command'; command = $exe.Replace('\','/'); args = @('--hook', $mood); timeout = 5 }) } }
                    'codex'   { if ($event -eq 'Stop') { $line += ' --json' }; [ordered]@{ hooks = @([ordered]@{ type = 'command'; command = $line; timeout = 3 }) } }
                    'cursor'  { [ordered]@{ command = $line; timeout = 5 } }
                    'copilot' { [ordered]@{ type = 'command'; exec = $exe; args = @('--hook', $mood, '--as', 'copilot'); timeoutSec = 5 } }
                    'gemini'  { [ordered]@{ hooks = @([ordered]@{ name = 'cozy-train'; type = 'command'; command = $line; timeout = 5000 }) } }
                }
                if ($matcher) { $entry.Insert(0, 'matcher', $matcher) }
                $old = $data.hooks.PSObject.Properties[$event]
                if ($old) { $old.Value = @($old.Value) + $entry } else { $data.hooks | Add-Member $event @($entry) }
            }
        }
        Save-Json $path $data
        if ($Remove) { "$($a.Name): disconnected" } else { "$($a.Name): connected"; if ($a.Note) { "   $($a.Note)" } }
    } catch { "$($a.Name): skipped, nothing changed ($($_.Exception.Message))" }
}
if ($Remove -and -not $Only) { 'Your settings and miles are still in ' + (Split-Path $exe) + '. Delete that folder to remove everything.' }
if (-not $Remove) { ''; 'For anything else, put with-train in front of a command, for example:  with-train aider' }
