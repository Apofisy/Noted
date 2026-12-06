# Noted password help: a small window for when you cannot remember the Noted password.
# Open it with "Noted password help.vbs" (double-click). It looks for your Noted data by itself
# (the installed one, and portable copies) and lets you pick or browse. Checking a password or a
# recovery code changes nothing; "Start over" makes a backup first.
param([string]$Settings, [switch]$NoUi)

$ErrorActionPreference = 'Stop'

# ---- finding Noted's data ---------------------------------------------------------------------
# The installed Noted keeps its settings in %APPDATA%\Noted; the portable one in a "Noted-Data"
# folder next to Noted-Portable.exe. Look in the usual places (and next to a running Noted).
function Find-NotedData {
    $found = New-Object System.Collections.ArrayList
    $seen = @{}
    $add = {
        param($file, $label)
        if (-not (Test-Path -LiteralPath $file)) { return }
        $full = (Resolve-Path -LiteralPath $file).Path
        if ($seen.ContainsKey($full.ToLower())) { return }
        $seen[$full.ToLower()] = $true
        [void]$found.Add([pscustomobject]@{ Path = $full; Label = $label })
    }
    & $add "$env:APPDATA\Noted\settings.ini" 'Installed Noted'
    $here = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
    & $add "$here\Noted-Data\settings.ini" 'Portable Noted'
    & $add "$here\..\Noted-Data\settings.ini" 'Portable Noted'
    foreach ($proc in Get-Process -Name 'Noted*' -ErrorAction SilentlyContinue) {
        try { $dir = Split-Path -Parent $proc.Path } catch { continue }
        & $add "$dir\Noted-Data\settings.ini" 'Portable Noted (running now)'
    }
    $roots = @([Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('MyDocuments'),
               (Join-Path ([Environment]::GetFolderPath('UserProfile')) 'Downloads'))
    foreach ($root in $roots) {
        if (-not $root -or -not (Test-Path -LiteralPath $root)) { continue }
        $dirs = @($root) + @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue |
                             Select-Object -First 100 | ForEach-Object { $_.FullName })
        foreach ($dir in $dirs) { & $add "$dir\Noted-Data\settings.ini" 'Portable Noted' }
    }
    , $found
}

# ---- the checks -------------------------------------------------------------------------------
function Value($key) {
    $line = Get-Content -LiteralPath $Settings | Where-Object { $_ -match "^$key=" } | Select-Object -First 1
    if ($line) { ($line -split '=', 2)[1].Trim() }
}
function FromHex($t) { $b = New-Object byte[] ($t.Length / 2); for ($i = 0; $i -lt $b.Length; $i++) { $b[$i] = [Convert]::ToByte($t.Substring(2 * $i, 2), 16) }; $b }
function Matches-Stored($text, $saltKey, $verifierKey, $iterKey) {
    $salt = Value $saltKey; $ver = Value $verifierKey
    $rounds = [int](Value $iterKey); if ($rounds -le 0) { $rounds = 200000 }   # accounts from before the count was stored
    if (-not $salt -or -not $ver) { return $false }
    $wanted = FromHex $ver
    $kdf = New-Object System.Security.Cryptography.Rfc2898DeriveBytes($text, (FromHex $salt), $rounds, [System.Security.Cryptography.HashAlgorithmName]::SHA256)
    $out = $kdf.GetBytes(64)
    for ($i = 0; $i -lt 32; $i++) { if ($out[32 + $i] -ne $wanted[$i]) { return $false } }
    $true
}
function Flip-Case($s) { -join ($s.ToCharArray() | ForEach-Object { if ([char]::IsUpper($_)) { [char]::ToLower($_) } elseif ([char]::IsLower($_)) { [char]::ToUpper($_) } else { $_ } }) }

# Returns how the guess matched ("exactly as typed", ...) or $null.
function Test-Password([string]$g) {
    if (-not $g) { return $null }
    $first = $g.Substring(0, 1)
    $flip = if ([char]::IsUpper($first[0])) { $first.ToLower() } else { $first.ToUpper() }
    $tries = [ordered]@{
        'exactly as you typed it'                        = $g
        'without the space at the end'                   = $g.TrimEnd()
        'with a space at the end'                        = ($g + ' ')
        'with the first letter in the other case'        = ($flip + $g.Substring(1))
        'with every letter in the other case (Caps Lock)' = (Flip-Case $g)
    }
    foreach ($k in $tries.Keys) { if (Matches-Stored $tries[$k] 'Salt' 'Verifier' 'Iter') { return $k } }
    $null
}
function Test-Code([string]$c) {
    $n = ($c.ToUpper() -replace '[-\s]', '')
    if (-not $n) { return $false }
    Matches-Stored $n 'RecoverySalt' 'RecoveryVerifier' 'RecoveryIter'
}
function Reset-Password {
    $dir = Split-Path -Parent $Settings
    $bk = Join-Path $dir ("before-password-reset-" + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    New-Item -ItemType Directory $bk | Out-Null
    Copy-Item -LiteralPath $Settings $bk
    if (Test-Path -LiteralPath "$dir\notes.dat") { Copy-Item -LiteralPath "$dir\notes.dat" $bk }
    # The old password's check data is not thrown away: it moves to [LockOldN]. Notes locked with it stay
    # locked, and Noted asks for that old password if you ever try to open them.
    $pattern = '^(Iter|Salt|Verifier|RecoveryIter|RecoverySalt|RecoveryVerifier|RecoveryKey)='
    $lines = @(Get-Content -LiteralPath $Settings)
    $old = @($lines | Where-Object { $_ -match $pattern })
    $kept = @($lines | Where-Object { $_ -notmatch $pattern })
    $n = 1
    while ($lines -contains "[LockOld$n]") { $n++ }
    $kept += ''
    $kept += "[LockOld$n]"
    $kept += $old
    Set-Content -LiteralPath $Settings $kept -Encoding ascii
    $bk
}
# ---- checking the backups (changes nothing) -------------------------------------------------------------
# Reads the saved notes file and each backup (the layout Noted writes: a header, then per note a fixed
# record, extra fields, the text, and its links) and says, for every locked note, whether any backup still
# holds a readable copy of it.
function Read-NoteList([byte[]]$b) {
    $notes = @()
    if ($b.Length -lt 12 -or [BitConverter]::ToUInt32($b, 0) -ne 0x4445544E) { return $null }
    $version = [BitConverter]::ToUInt32($b, 4); $count = [BitConverter]::ToUInt32($b, 8)
    if ($version -lt 5 -or $version -gt 8) { return $null }
    $pos = 12
    for ($i = 0; $i -lt $count; $i++) {
        if ($pos + 304 + 212 -gt $b.Length) { return $null }
        $contentLength = [BitConverter]::ToUInt32($b, $pos + 24)
        $createdLow = [BitConverter]::ToUInt32($b, $pos + 284); $createdHigh = [BitConverter]::ToUInt32($b, $pos + 288)
        $links = [BitConverter]::ToUInt32($b, $pos + 300)
        $flags = [BitConverter]::ToUInt32($b, $pos + 304 + 16)
        $pos += 304 + 212
        if ($version -ge 7) { $pos += 256 }
        if ($version -ge 8) { $pos += 16 }
        if ($contentLength -eq 0 -or $pos + $contentLength -gt $b.Length) { return $null }
        $sealed = $contentLength -ge 4 -and $b[$pos] -eq 0x4E -and $b[$pos + 1] -eq 0x4C -and $b[$pos + 2] -eq 0x4B -and $b[$pos + 3] -eq 0x31
        $pos += $contentLength
        for ($l = 0; $l -lt $links; $l++) {
            if ($pos + 12 -gt $b.Length) { return $null }
            $pos += 12 + 2 * [BitConverter]::ToUInt32($b, $pos + 8)
        }
        $notes += [pscustomobject]@{ Created = ('{0:X8}{1:X8}' -f $createdHigh, $createdLow); Locked = (($flags -band 1) -eq 1); Sealed = $sealed }
    }
    , $notes
}
function Check-Backups {
    $dir = Split-Path -Parent $Settings
    $out = New-Object System.Collections.ArrayList
    $current = Read-NoteList ([IO.File]::ReadAllBytes("$dir\notes.dat"))
    if ($null -eq $current) { [void]$out.Add('Could not read the saved notes file.'); return $out }
    $locked = @($current | Where-Object { $_.Locked } | ForEach-Object { $_.Created })
    if ($locked.Count -eq 0) { [void]$out.Add('No note is locked right now, so there is nothing to protect in the backups.'); return $out }
    [void]$out.Add("$($locked.Count) locked note(s). Looking in the backups for readable copies of them...")
    $bad = 0; $skipped = 0; $checked = 0
    $files = @(Get-ChildItem "$dir\Backups" -Filter 'notes-*.dat' -ErrorAction SilentlyContinue | Sort-Object Name)
    foreach ($f in $files) {
        $list = Read-NoteList ([IO.File]::ReadAllBytes($f.FullName))
        if ($null -eq $list) { $skipped++; [void]$out.Add("  $($f.Name): too old or not readable by this check (skipped)"); continue }
        $checked++
        $leaks = @($list | Where-Object { $locked -contains $_.Created -and -not $_.Sealed }).Count
        $shp = [IO.Path]::ChangeExtension($f.FullName, '.shp')
        if (Test-Path $shp) {
            $text = [IO.File]::ReadAllText($shp)
            foreach ($tag in $locked) { if ($text.Contains("S|$tag|")) { $leaks++ } }
        }
        if ($leaks -gt 0) { $bad++; [void]$out.Add("  $($f.Name): $leaks readable copy(ies) of a locked note") }
    }
    if ($files.Count -eq 0) { [void]$out.Add('There are no backups.') }
    elseif ($bad -eq 0) { [void]$out.Add("All clear: $checked backup(s) checked, none holds a readable copy of a locked note.$(if ($skipped) { " $skipped could not be checked." })") }
    else { [void]$out.Add("$bad of $checked backup(s) still hold a readable copy. Start the new Noted and enter your password once: it cleans them (or lock the note again).") }
    $out
}
if ($NoUi) { return }

# Which Noted: the one given, else whatever is found (the first with a password in it).
$script:Locations = if ($Settings) { @([pscustomobject]@{ Path = $Settings; Label = 'Chosen' }) } else { Find-NotedData }
if (-not $Settings -and $script:Locations.Count -gt 0) {
    $pick = $script:Locations | Where-Object { (Get-Content -LiteralPath $_.Path -ErrorAction SilentlyContinue) -match '^Salt=' } | Select-Object -First 1
    if (-not $pick) { $pick = $script:Locations[0] }
    $Settings = $pick.Path
}

# ---- the window ------------------------------------------------------------------------------
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Namespace Win -Name Dpi -MemberDefinition '[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool SetProcessDPIAware();'
[void][Win.Dpi]::SetProcessDPIAware()
[System.Windows.Forms.Application]::EnableVisualStyles()

$blue = [System.Drawing.Color]::FromArgb(16, 94, 181)
$green = [System.Drawing.Color]::FromArgb(22, 128, 60)
$red = [System.Drawing.Color]::FromArgb(190, 30, 30)
$grey = [System.Drawing.Color]::FromArgb(90, 94, 100)
$font = New-Object System.Drawing.Font('Segoe UI', 10)
$bold = New-Object System.Drawing.Font('Segoe UI Semibold', 10)

function New-Label($text, $x, $y, $w, $h, $f = $font, $color = [System.Drawing.Color]::Black) {
    $l = New-Object System.Windows.Forms.Label
    $l.Text = $text; $l.Location = "$x,$y"; $l.Size = "$w,$h"; $l.Font = $f; $l.ForeColor = $color
    $l
}
function New-Button($text, $x, $y, $w, $primary) {
    $b = New-Object System.Windows.Forms.Button
    $b.Text = $text; $b.Location = "$x,$y"; $b.Size = "$w,34"; $b.Font = $font; $b.FlatStyle = 'Flat'
    if ($primary) { $b.BackColor = $blue; $b.ForeColor = [System.Drawing.Color]::White; $b.FlatAppearance.BorderSize = 0 }
    else { $b.BackColor = [System.Drawing.Color]::White; $b.FlatAppearance.BorderColor = [System.Drawing.Color]::FromArgb(190, 192, 196) }
    $b.Cursor = 'Hand'
    $b
}
function Show-Result($label, $ok, $text) {
    $label.ForeColor = if ($ok) { $green } else { $red }
    $mark = if ($ok) { [string][char]0x2714 } else { [string][char]0x2716 }
    $label.Text = $mark + '  ' + $text
}
function Get-Status {
    $script:hasPassword = $false; $script:hasCode = $false
    if (-not $Settings -or -not (Test-Path -LiteralPath $Settings)) { return 'Noted was not found. Use Browse to point to its folder.' }
    $script:hasPassword = [bool](Value 'Salt')
    $script:hasCode = [bool](Value 'RecoverySalt')
    if (-not $script:hasPassword) { 'No password is set in this Noted.' }
    elseif ($script:hasCode) { 'A password is set, and it has a recovery code.' }
    else { 'A password is set. It has no recovery code (it was set before codes existed).' }
}

$form = New-Object System.Windows.Forms.Form
$form.Text = 'Noted password help'
$form.ClientSize = '560,510'
$form.StartPosition = 'CenterScreen'
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.Font = $font
$form.BackColor = [System.Drawing.Color]::White

$header = New-Object System.Windows.Forms.Panel
$header.Dock = 'Top'; $header.Height = 74; $header.BackColor = $blue
$header.Controls.Add((New-Label 'Noted password help' 22 12 500 30 (New-Object System.Drawing.Font('Segoe UI Semibold', 15)) ([System.Drawing.Color]::White)))
$statusLabel = New-Label (Get-Status) 24 44 520 22 $font ([System.Drawing.Color]::FromArgb(220, 232, 247))
$header.Controls.Add($statusLabel)

# Which Noted? (found automatically; Browse for any other place)
$whereLabel = New-Label 'Notes in:' 16 90 90 24 $font $grey
$where = New-Object System.Windows.Forms.ComboBox
$where.DropDownStyle = 'DropDownList'; $where.Location = '100,86'; $where.Size = '354,28'; $where.Font = $font
$browse = New-Button 'Browse...' 462 84 84 $false
function Refresh-Where {
    $where.Items.Clear()
    foreach ($l in $script:Locations) {
        $text = $l.Label
        if ($l.Label -ne 'Installed Noted') { $text += ': ' + (Split-Path -Leaf (Split-Path -Parent (Split-Path -Parent $l.Path))) }
        [void]$where.Items.Add($text)
    }
    $i = 0
    for ($k = 0; $k -lt $script:Locations.Count; $k++) { if ($script:Locations[$k].Path -eq $Settings) { $i = $k } }
    if ($where.Items.Count -gt 0) { $where.SelectedIndex = $i }
}

$tabs = New-Object System.Windows.Forms.TabControl
$tabs.Location = '14,126'; $tabs.Size = '532,372'; $tabs.Font = $font
$tabs.Padding = '14,6'
$t1 = New-Object System.Windows.Forms.TabPage; $t1.Text = 'Check my password'; $t1.BackColor = [System.Drawing.Color]::White
$t2 = New-Object System.Windows.Forms.TabPage; $t2.Text = 'Check my recovery code'; $t2.BackColor = [System.Drawing.Color]::White
$t3 = New-Object System.Windows.Forms.TabPage; $t3.Text = 'Start over'; $t3.BackColor = [System.Drawing.Color]::White
$t4 = New-Object System.Windows.Forms.TabPage; $t4.Text = 'Check backups'; $t4.BackColor = [System.Drawing.Color]::White
$tabs.TabPages.AddRange(@($t1, $t2, $t3, $t4))

# -- tab 1: password
$t1.Controls.Add((New-Label 'Type the password you think it is. Noted tells you if it is the right one, and also tries the usual slips: Caps Lock, a capital first letter, a space at the end. Nothing is changed.' 16 16 490 66 $font $grey))
$pw = New-Object System.Windows.Forms.TextBox
$pw.Location = '18,96'; $pw.Size = '380,30'; $pw.Font = New-Object System.Drawing.Font('Segoe UI', 12); $pw.UseSystemPasswordChar = $true
$show = New-Object System.Windows.Forms.CheckBox
$show.Text = 'Show'; $show.Location = '410,98'; $show.Size = '90,26'
$show.Add_CheckedChanged({ $pw.UseSystemPasswordChar = -not $show.Checked })
$go1 = New-Button 'Check password' 18 142 170 $true
$res1 = New-Label '' 18 196 490 90 $bold
$t1.Controls.AddRange(@($pw, $show, $go1, $res1))
$check1 = {
    if (-not $script:hasPassword) { Show-Result $res1 $false 'No password is set here, so there is nothing to check.'; return }
    if (-not $pw.Text) { Show-Result $res1 $false 'Type a password first.'; return }
    $form.Cursor = 'WaitCursor'; $res1.ForeColor = $grey; $res1.Text = 'Checking...'; $form.Refresh()
    $how = Test-Password $pw.Text
    $form.Cursor = 'Default'
    if ($how) { Show-Result $res1 $true ("That is the Noted password, $how. Type it that way in Noted (the eye button shows what you type).") }
    else { Show-Result $res1 $false 'That is not the Noted password.' }
}
$go1.Add_Click($check1)
$pw.Add_KeyDown({ if ($_.KeyCode -eq 'Return') { $_.SuppressKeyPress = $true; & $check1 } })

# -- tab 2: recovery code
$t2.Controls.Add((New-Label 'Type the recovery code Noted showed you (with or without the dashes). If it is right, use Review > Forgot password? in Noted: it opens your locked notes and lets you choose a new password.' 16 16 490 66 $font $grey))
$cd = New-Object System.Windows.Forms.TextBox
$cd.Location = '18,96'; $cd.Size = '480,30'; $cd.Font = New-Object System.Drawing.Font('Consolas', 12); $cd.CharacterCasing = 'Upper'
$go2 = New-Button 'Check recovery code' 18 142 190 $true
$res2 = New-Label '' 18 196 490 90 $bold
$t2.Controls.AddRange(@($cd, $go2, $res2))
$check2 = {
    if (-not $script:hasCode) { Show-Result $res2 $false 'There is no recovery code here, so there is nothing to check.'; return }
    if (-not $cd.Text.Trim()) { Show-Result $res2 $false 'Type the recovery code first.'; return }
    $form.Cursor = 'WaitCursor'; $res2.ForeColor = $grey; $res2.Text = 'Checking...'; $form.Refresh()
    $ok = Test-Code $cd.Text
    $form.Cursor = 'Default'
    if ($ok) { Show-Result $res2 $true 'That is the right recovery code. In Noted, open Review > Forgot password? and type it there.' }
    else { Show-Result $res2 $false 'That is not the recovery code. A newer code replaces older ones.' }
}
$go2.Add_Click($check2)
$cd.Add_KeyDown({ if ($_.KeyCode -eq 'Return') { $_.SuppressKeyPress = $true; & $check2 } })

# -- tab 3: start over
$t3.Controls.Add((New-Label 'Last resort' 16 14 490 24 $bold $red))
$t3.Controls.Add((New-Label ("This lets you choose a new password with Lock in Noted.`n`nNotes already locked stay locked and can still be deleted. If you remember the old password later, Noted asks for it when you try to open them.`n`nYour notes and settings are copied to a backup folder first.") 16 44 490 150 $font $grey))
$go3 = New-Button 'Back up and remove the password' 18 204 280 $false
$go3.ForeColor = $red
$res3 = New-Label '' 18 256 490 80 $bold
$t3.Controls.AddRange(@($go3, $res3))
$go3.Add_Click({
    if (-not $script:hasPassword) { Show-Result $res3 $false 'No password is set here, so there is nothing to remove.'; return }
    if (Get-Process Noted* -ErrorAction SilentlyContinue) {
        Show-Result $res3 $false 'Close Noted first (right-click its tray icon, then Exit), then try again.'; return
    }
    $answer = [System.Windows.Forms.MessageBox]::Show('Remove the Noted password?' + "`n`n" + 'Notes locked with it will stay locked for good. A backup is made first.', 'Noted password help', 'YesNo', 'Warning', 'Button2')
    if ($answer -ne 'Yes') { return }
    try {
        $bk = Reset-Password
        $statusLabel.Text = Get-Status
        Show-Result $res3 $true ("Done. The password is removed. Backup in: $bk`nStart Noted and click Lock to choose a new one.")
        $go3.Enabled = $false
    } catch { Show-Result $res3 $false ("Could not do it: " + $_.Exception.Message) }
})

# -- tab 4: are the backups safe? (looks only)
$t4.Controls.Add((New-Label 'Looks inside your backups and tells you if any still holds a readable copy of a note you locked. It only looks: nothing is changed.' 16 16 490 50 $font $grey))
$go4 = New-Button 'Check my backups' 18 72 190 $true
$res4 = New-Object System.Windows.Forms.TextBox
$res4.Location = '18,118'; $res4.Size = '490,200'; $res4.Multiline = $true; $res4.ReadOnly = $true; $res4.ScrollBars = 'Vertical'
$res4.Font = New-Object System.Drawing.Font('Segoe UI', 9.5); $res4.BackColor = [System.Drawing.Color]::White
$t4.Controls.AddRange(@($go4, $res4))
$go4.Add_Click({
    if (-not $Settings -or -not (Test-Path -LiteralPath $Settings)) { $res4.Text = 'Noted was not found. Use Browse first.'; return }
    $form.Cursor = 'WaitCursor'; $res4.Text = 'Checking...'; $form.Refresh()
    try { $res4.Text = (Check-Backups) -join "`r`n" } catch { $res4.Text = 'Could not check: ' + $_.Exception.Message }
    $form.Cursor = 'Default'
})

# -- choosing another Noted
$where.Add_SelectedIndexChanged({
    if ($where.SelectedIndex -lt 0) { return }
    $script:Settings = $script:Locations[$where.SelectedIndex].Path
    $statusLabel.Text = Get-Status
    foreach ($r in @($res1, $res2, $res3, $res4)) { $r.Text = '' }
    $go3.Enabled = $true
})
$browse.Add_Click({
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = "Choose the folder that holds Noted's settings.ini (for the portable version, its Noted-Data folder)."
    if ($dlg.ShowDialog() -ne 'OK') { return }
    $file = Join-Path $dlg.SelectedPath 'settings.ini'
    if (-not (Test-Path -LiteralPath $file)) { $file = Join-Path $dlg.SelectedPath 'Noted-Data\settings.ini' }
    if (-not (Test-Path -LiteralPath $file)) {
        [void][System.Windows.Forms.MessageBox]::Show('No Noted settings.ini was found in that folder.', 'Noted password help')
        return
    }
    $full = (Resolve-Path -LiteralPath $file).Path
    if (-not ($script:Locations | Where-Object { $_.Path -eq $full })) {
        $script:Locations = @($script:Locations) + [pscustomobject]@{ Path = $full; Label = 'Chosen by you' }
    }
    $script:Settings = $full
    Refresh-Where
})
Refresh-Where

$form.Controls.AddRange(@($whereLabel, $where, $browse, $tabs, $header))
$form.Add_Shown({
    if (-not $script:Locations -or $script:Locations.Count -eq 0) { $browse.PerformClick() } else { $pw.Focus() }
})
[void]$form.ShowDialog()
