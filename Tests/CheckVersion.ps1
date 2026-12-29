# Fails if a binary does not declare the expected version in its Windows resources.
# Usage: CheckVersion.ps1 <expected version> <file> [<file> ...]

$expected = $args[0]
$failed   = $false

foreach ($file in $args[1..($args.Count - 1)]) {
    $info = (Get-Item $file -ErrorAction Stop).VersionInfo
    $ok   = $info.FileVersion -eq $expected -and $info.ProductVersion -eq $expected
    Write-Host "$(if ($ok) { 'PASS' } else { 'FAIL' }): $file declares $($info.FileVersion), expected $expected"
    if (-not $ok) { $failed = $true }
}

exit [int]$failed
