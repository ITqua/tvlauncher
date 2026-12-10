# TV Launcher quick-add helper: embedded in the exe, written to %TEMP% and run by it.
# Usage: install.ps1 -Dir <exe dir>\icons [-Adblock] [-Moonlight] [-Id <winget id>]
#   1) makes missing tile pictures in -Dir (logos from the official sites, Ex-Fs drawn here)
#   1b) -Adblock (run elevated by the launcher): Chrome policy force-installs uBlock Origin Lite in "complete" mode
#       (all profiles), AdAway hosts block, Edge/Chrome background mode off (else a reused browser ignores --start-fullscreen)
#   1c) -Moonlight: Moonlight UI starts fullscreen (QSettings uidisplaymode = UI_FULLSCREEN; streams are fullscreen by default)
#   1d) -Update <ver> -Owner <launcher pid>: newer GitHub release -> close launcher, replace exe, start it
#   2) with -Id: winget install; gets winget from Microsoft's GitHub release when it is missing (Win10 without Store)
[CmdletBinding()]
param([string]$Dir, [string]$Id, [switch]$Adblock, [switch]$Moonlight, [string]$Update, [int]$Owner)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'          # Invoke-WebRequest is 10x slower with the progress bar
[Net.ServicePointManager]::SecurityProtocol = 'Tls12'
Add-Type -AssemblyName System.Drawing

# hosts-format list -> "0.0.0.0 domain" lines. Trust boundary: only "<loopback> domain" lines pass, so a bad
# download can never redirect a name elsewhere (tested by tools\test-install.ps1)
function Get-HostsBlock($lines) {
    $lines | ForEach-Object {
        if ($_ -match '^\s*(?:127\.0\.0\.1|0\.0\.0\.0)\s+([A-Za-z0-9][A-Za-z0-9.-]*\.[A-Za-z]{2,})\s*(?:#.*)?$' -and $Matches[1] -ne 'localhost') { "0.0.0.0 $($Matches[1])" }
    }
}

# 256 px tile in the launcher's look: vertical gradient, logo in the top 72 % (48 % of the side), name below
function New-Tile($file, $name, $top, $bottom, $logoUrl, $glyph) {
    $path = Join-Path $Dir $file
    if (Test-Path $path) { return }
    $S = 256                                       # tiles are <= ~250 px on screen; 512 costs 1 MB RAM each
    $logo = $null
    if ($logoUrl) {
        $tmp = Join-Path $env:TEMP "tvl-$file"
        # curl.exe (Win10 1803+): netflix.com never answers Invoke-WebRequest
        curl.exe -sfL -m 30 -o $tmp $logoUrl
        if ($LASTEXITCODE) { throw "curl $LASTEXITCODE" }
        $logo = [Drawing.Image]::FromFile($tmp)
    }
    $bmp = New-Object Drawing.Bitmap $S, $S
    $g = [Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.InterpolationMode = 'HighQualityBicubic'; $g.TextRenderingHint = 'AntiAliasGridFit'
    $bg = New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.Point 0, 0), (New-Object Drawing.Point 0, $S),
        ([Drawing.ColorTranslator]::FromHtml($top)), ([Drawing.ColorTranslator]::FromHtml($bottom))
    $g.FillRectangle($bg, 0, 0, $S, $S)
    $area = [int]($S * 0.72); $L = [int]($S * 0.48)
    $x = [int](($S - $L) / 2); $y = [int](($area - $L) / 2 + $S * 0.04)
    $center = New-Object Drawing.StringFormat
    $center.Alignment = 'Center'; $center.LineAlignment = 'Center'
    if ($logo) {
        $k = [Math]::Min($L / $logo.Width, $L / $logo.Height)
        $w = [int]($logo.Width * $k); $h = [int]($logo.Height * $k)
        $g.DrawImage($logo, [int]($x + ($L - $w) / 2), [int]($y + ($L - $h) / 2), $w, $h)
        $logo.Dispose()
    } elseif ($glyph) {
        $f = New-Object Drawing.Font 'Segoe MDL2 Assets', ($L * 0.85), ([Drawing.GraphicsUnit]::Pixel)
        $g.DrawString($glyph, $f, [Drawing.Brushes]::White, (New-Object Drawing.RectangleF $x, $y, $L, $L), $center)
    }
    $nf = New-Object Drawing.Font 'Segoe UI Semibold', ($S * 0.12), ([Drawing.GraphicsUnit]::Pixel)
    $g.DrawString($name, $nf, [Drawing.Brushes]::White, (New-Object Drawing.RectangleF 0, $area, $S, ($S * 0.20)), $center)
    $g.Dispose()
    $bmp.Save($path, [Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

if ($Dir) {
    New-Item $Dir -ItemType Directory -Force | Out-Null
    $tiles = @(
        @('netflix.png', 'Netflix', '#262626', '#000000', 'https://www.netflix.com/nficon_512.png', $null),
        @('youtube.png', 'YouTube', '#FF1A40', '#C4001F', 'https://www.gstatic.com/youtube/img/web/monochrome/logo_512x512.png', $null),
        @('chrome.png',  'Chrome',  '#3C4043', '#202124', 'https://www.google.com/chrome/static/images/favicons/apple-icon-180x180.png', $null),
        @('exfs.png',    'Ex-Fs',   '#F97316', '#B4300C', $null, [string][char]0xE8B2)   # Segoe MDL2 "Movies"
    )
    foreach ($t in $tiles) {
        try { New-Tile @t } catch { Write-Host "Іконка $($t[0]): $($_.Exception.Message)" }
    }
}

if ($Adblock) {
    # already elevated (the launcher's own UAC prompt): plain HKLM writes. HKLM\SOFTWARE\Policies is shared by 32/64-bit views
    $failed = $false
    function Set-Policy($key, $name, $value, $type) {
        # New-Item -Force on an existing key recreates it, wiping its values and subkeys
        if (-not (Test-Path "HKLM:\SOFTWARE\Policies\$key")) { New-Item "HKLM:\SOFTWARE\Policies\$key" -Force | Out-Null }
        Set-ItemProperty "HKLM:\SOFTWARE\Policies\$key" -Name $name -Value $value -Type $type
    }
    try {
        Write-Host 'uBlock Origin Lite для Chrome ...'
        $k = 'HKLM:\SOFTWARE\Policies\Google\Chrome\ExtensionInstallForcelist'
        $ubol = 'ddkjiahejlhfcafbddmgiahcphecmpfh;https://clients2.google.com/service/update2/crx'
        $cur = Get-Item $k -ErrorAction SilentlyContinue
        $names = @(); if ($cur) { $names = $cur.Property }
        if (-not ($names | Where-Object { $cur.GetValue($_) -eq $ubol })) {
            $n = 1; while ($names -contains "$n") { $n++ }     # Chrome reads list policies as values 1, 2, ...
            Set-Policy 'Google\Chrome\ExtensionInstallForcelist' "$n" $ubol String
        }
        # uBOL managed storage (its managed_storage.json): strongest mode, pop-up blocking, Ukrainian + Russian lists
        $p = 'Google\Chrome\3rdparty\extensions\ddkjiahejlhfcafbddmgiahcphecmpfh\policy'
        Set-Policy $p defaultFiltering 'complete' String
        Set-Policy $p popupBlockMode 1 DWord
        Set-Policy $p disableFirstRunPage 1 DWord
        Set-Policy "$p\rulesets" '1' '+ukr-0' String
        Set-Policy "$p\rulesets" '2' '+rus-0' String
        # a browser left running in the background reuses its process: the next --app window ignores --start-fullscreen
        Set-Policy 'Google\Chrome' BackgroundModeEnabled 0 DWord
        Set-Policy 'Google\Chrome' TranslateEnabled 0 DWord          # --disable-features=Translate no longer hides the bubble
        Set-Policy 'Microsoft\Edge' BackgroundModeEnabled 0 DWord
        Set-Policy 'Microsoft\Edge' StartupBoostEnabled 0 DWord
    } catch { $failed = $true; Write-Host "Політики браузерів: $($_.Exception.Message)" -ForegroundColor Red }
    try {
        Write-Host 'Список AdAway у hosts ...'
        $hosts = "$env:SystemRoot\Sysnative\drivers\etc\hosts"      # we run as 32-bit: System32 would be redirected
        if (-not (Test-Path $hosts)) { $hosts = "$env:SystemRoot\System32\drivers\etc\hosts" }
        $src = curl.exe -sfL -m 60 https://adaway.org/hosts.txt     # into memory: no file in %TEMP% to swap while we are elevated
        if ($LASTEXITCODE) { throw "curl $LASTEXITCODE" }
        $block = Get-HostsBlock $src
        if (@($block).Count -lt 1000) { throw "підозріло короткий список ($(@($block).Count))" }
        $begin = '# tvlauncher adaway begin'; $end = '# tvlauncher adaway end'
        $old = @(Get-Content $hosts)
        Copy-Item $hosts "$hosts.tvl-bak" -Force
        $both = ($old -contains $begin) -and ($old -contains $end)   # end marker deleted by hand: strip nothing
        $keep = @(); $skip = $false
        foreach ($l in $old) {                               # drop our previous block, keep the user's own lines
            if ($both -and $l -eq $begin) { $skip = $true; continue }
            if ($both -and $l -eq $end) { $skip = $false; continue }
            if (-not $skip) { $keep += $l }
        }
        Set-Content $hosts -Value ($keep + $begin + $block + $end) -Encoding ASCII
        ipconfig /flushdns | Out-Null
        Write-Host "  заблоковано доменів: $(@($block).Count)"
    } catch { $failed = $true; Write-Host "hosts: $($_.Exception.Message)" -ForegroundColor Red }
    if ($failed) { Read-Host 'Enter - закрити'; exit 1 }
    Write-Host 'Готово. Перезапустіть Chrome/Edge (закрийте плитку), щоб політики застосувались.' -ForegroundColor Green
    Start-Sleep 5
    exit 0
}

if ($Update) {
    try {
        Write-Host "Встановлена версія: $Update. Перевіряю github.com/ITqua/tvlauncher ..."
        $rel = Invoke-RestMethod 'https://api.github.com/repos/ITqua/tvlauncher/releases/latest' -UseBasicParsing -Headers @{ 'User-Agent' = 'tvlauncher' }
        $tag = $rel.tag_name.TrimStart('v')
        if ([version]$tag -le [version]$Update) { Write-Host 'У вас остання версія.' -ForegroundColor Green; Start-Sleep 4; exit 0 }
        $asset = $rel.assets | Where-Object { $_.name -eq 'tvlauncher.exe' } | Select-Object -First 1
        if (-not $asset) { throw "у релізі $tag немає tvlauncher.exe" }
        $proc = Get-Process -Id $Owner
        $exe = $proc.Path
        $new = "$exe.new"
        Write-Host "Завантажую $tag ..."
        curl.exe -sfL -m 120 -o $new $asset.browser_download_url
        if ($LASTEXITCODE) { throw "curl $LASTEXITCODE" }
        $b = [IO.File]::ReadAllBytes($new)
        if ($b.Length -ne $asset.size -or $b[0] -ne 0x4D -or $b[1] -ne 0x5A) { Remove-Item $new; throw 'завантажений файл пошкоджений' }
        Write-Host 'Перезапускаю лаунчер ...'
        $proc.CloseMainWindow() | Out-Null                    # WM_CLOSE: the launcher gives the taskbar back and exits
        if (-not $proc.WaitForExit(10000)) { $proc.Kill(); $proc.WaitForExit() }
        $old = "$exe.old"
        try { [IO.File]::Replace($new, $exe, $old) } catch { Start-Process $exe; throw }   # atomic swap, old kept as .old
        $p = Start-Process $exe -PassThru
        if ($p.WaitForExit(15000)) {                          # the new build died at start: roll back
            Move-Item $old $exe -Force
            Start-Process $exe
            throw "нова версія $tag не запускається, повернуто попередню"
        }
        Remove-Item $old -ErrorAction SilentlyContinue
        exit 0
    } catch {
        Write-Host "Помилка оновлення: $($_.Exception.Message)" -ForegroundColor Red
        Read-Host 'Enter - закрити'
        exit 1
    }
}

if ($Moonlight) {
    try {
        $k = 'HKCU:\Software\Moonlight Game Streaming Project\Moonlight'
        if (-not (Test-Path $k)) { New-Item $k -Force | Out-Null }   # -Force on an existing key wipes Moonlight's paired PCs
        Set-ItemProperty $k -Name uidisplaymode -Value 2 -Type DWord
    } catch { Write-Host "Moonlight: $($_.Exception.Message)" }
}

if (-not $Id) { exit 0 }
$wa = "$env:LOCALAPPDATA\Microsoft\WindowsApps"
try {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Write-Host 'winget немає: встановлюю App Installer з github.com/microsoft/winget-cli ...'
        $t = Join-Path $env:TEMP 'tvl-winget'
        New-Item $t -ItemType Directory -Force | Out-Null
        $rel = 'https://github.com/microsoft/winget-cli/releases/latest/download'
        $a = if ($env:PROCESSOR_ARCHITEW6432) { $env:PROCESSOR_ARCHITEW6432 } else { $env:PROCESSOR_ARCHITECTURE }   # we run as 32-bit: the OS arch is in ...W6432
        $arch = @{ AMD64 = 'x64'; ARM64 = 'arm64'; x86 = 'x86' }[$a]
        Invoke-WebRequest "$rel/DesktopAppInstaller_Dependencies.zip" -OutFile "$t\deps.zip" -UseBasicParsing
        Expand-Archive "$t\deps.zip" "$t\deps" -Force
        Get-ChildItem "$t\deps" -Recurse -Filter *.appx | Where-Object { $_.FullName -match "\\$arch\\" } |
            ForEach-Object { try { Add-AppxPackage $_.FullName } catch { Write-Host "  $($_.Exception.Message)" } }
        Invoke-WebRequest "$rel/Microsoft.DesktopAppInstaller_8wekyb3d8bbwe.msixbundle" -OutFile "$t\winget.msixbundle" -UseBasicParsing
        Add-AppxPackage "$t\winget.msixbundle"
        if ($env:Path -notlike "*$wa*") { $env:Path += ";$wa" }
    }
    Write-Host "Встановлюю $Id ..."
    winget install -e --accept-package-agreements --accept-source-agreements --id $Id
    if ($LASTEXITCODE) { throw "winget: код $LASTEXITCODE" }
} catch {
    Write-Host "Помилка: $($_.Exception.Message)" -ForegroundColor Red
    Read-Host 'Enter - закрити'
    exit 1
}
