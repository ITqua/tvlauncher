# Checks the hosts-list filter of src\install.ps1 without running the script. Exit code = failed checks.
# Usage: powershell -NoProfile -File tools\test-install.ps1
$src = Join-Path $PSScriptRoot '..\src\install.ps1'
$ast = [Management.Automation.Language.Parser]::ParseFile($src, [ref]$null, [ref]$null)
$fn = $ast.Find({ param($a) $a -is [Management.Automation.Language.FunctionDefinitionAst] -and $a.Name -eq 'Get-HostsBlock' }, $true)
Invoke-Expression $fn.Extent.Text

$in = @(
    '# comment', '', '127.0.0.1 localhost', '::1 localhost',
    '127.0.0.1 ads.example.com', '0.0.0.0   track.example.net  # trailing',
    '1.2.3.4 bank.example.com',          # must never pass: would redirect a real name
    '127.0.0.1 evil.com 1.2.3.4',        # extra field: rejected
    '127.0.0.1 no-tld'
)
$want = @('0.0.0.0 ads.example.com', '0.0.0.0 track.example.net')
$got = @(Get-HostsBlock $in)
$fails = 0
if ($got.Count -ne $want.Count) { $fails++ }
for ($i = 0; $i -lt $want.Count; $i++) { if ($got[$i] -ne $want[$i]) { $fails++ } }
if ($fails) { Write-Host "FAIL: $($got -join ' | ')" } else { Write-Host 'ok' }
exit $fails
