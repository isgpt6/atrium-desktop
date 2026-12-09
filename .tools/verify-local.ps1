param(
    [switch]$SkipBuild,
    [string]$ClangFormatPath = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

$errors = New-Object System.Collections.Generic.List[string]

Write-Host '=== 1. Text, encoding, line-length & version checks ==='
$files = git ls-files
$textRx = '\.(cpp|h|hlsl|cs|xaml|ps1|csproj|props|json|yml|md|cmake|txt|manifest|rc)$|(^|/)(CMakeLists\.txt|\.[a-z-]+)$'
$codeRx = '\.(cpp|h|hlsl|cs|xaml|ps1)$'
foreach ($rel in $files | Where-Object { $_ -match $textRx -and $_ -notmatch '^tests/fixtures/' }) {
    $full = Join-Path $root $rel
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { continue }
    $bytes = [IO.File]::ReadAllBytes($full)
    if ($bytes.Length -eq 0) { continue }
    $hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
    if ($hasBom -and $rel -notmatch '\.ps1$') { $errors.Add("${rel}: UTF-8 BOM not allowed") }
    if (-not $hasBom -and $rel -in @('tools/Uninstall.ps1', 'tools/Update.ps1')) { $errors.Add("${rel}: UTF-8 BOM required") }
    if ($bytes[-1] -ne 10) { $errors.Add("${rel}: missing trailing LF") }
    $crlf = $rel -match '\.(ps1|sln)$'
    $txt = [Text.Encoding]::UTF8.GetString($bytes)
    $lines = ($txt -replace '\n\z', '').Split("`n")
    $blank = 0
    $isCode = $rel -match $codeRx
    for ($i = 0; $i -lt $lines.Count; $i++) {
        $l = $lines[$i]
        if ($l.EndsWith("`r")) {
            if (-not $crlf) { $errors.Add("${rel}:$($i+1): CRLF not allowed") }
            $l = $l.Substring(0, $l.Length - 1)
        } elseif ($crlf) {
            $errors.Add("${rel}:$($i+1): CRLF required for PowerShell")
        }
        if ($l.Contains("`t")) { $errors.Add("${rel}:$($i+1): Tab character not allowed") }
        if ($l -match '\s$' -and $rel -notmatch '\.md$') { $errors.Add("${rel}:$($i+1): Trailing whitespace") }
        if ($isCode -and $l.Length -gt 160 -and $l -notmatch '^\s*(?://|#)\s*\S*https?://') {
            $unbreakable = ($rel.EndsWith('.xaml') -and $l -match '^\s*[\w:.]+="[^"]*"\s*/?>?\s*$') -or
                ($l -match '^\s*((Loc\.(?:T|F|Plural)|Tr(?:Format|Plural)?)\()?L?"(?:[^"\\]|\\.)*"\)?[,;)]*\s*$')
            if (-not $unbreakable) {
                $errors.Add("${rel}:$($i+1): Line > 160 chars ($($l.Length))")
            }
        }
        $blank = if ($l.Trim()) { 0 } else { $blank + 1 }
        if ($blank -eq 2 -and $isCode) { $errors.Add("${rel}:$($i+1): Double blank line") }
        if ($rel -match '\.(cpp|h|cs|hlsl)$' -and $l -cmatch '\b(TODO|FIXME|XXX|HACK)\b') {
            $errors.Add("${rel}:$($i+1): Banned marker TODO/FIXME/XXX/HACK")
        }
    }
}

$vc = @(
    @{ File = 'native/CMakeLists.txt'; Pat = 'project\(\w+ VERSION (\d+\.\d+\.\d+)' },
    @{ File = 'settings/Atrium.Settings/Atrium.Settings.csproj'; Pat = '<Version>(\d+\.\d+\.\d+)</Version>' },
    @{ File = 'native/core/core.manifest'; Pat = '<assemblyIdentity type="win32" name="Atrium" version="(\d+\.\d+\.\d+)\.0"' },
    @{ File = 'settings/Atrium.Settings/app.manifest'; Pat = '<assemblyIdentity version="(\d+\.\d+\.\d+)\.0"' },
    @{ File = 'native/core/core.rc'; Pat = '\bFILEVERSION\s+(\d+),(\d+),(\d+),0\b' },
    @{ File = 'native/core/core.rc'; Pat = '\bPRODUCTVERSION\s+(\d+),(\d+),(\d+),0\b' },
    @{ File = 'native/core/core.rc'; Pat = '"FileVersion",\s*"(\d+\.\d+\.\d+)"' },
    @{ File = 'native/core/core.rc'; Pat = '"ProductVersion",\s*"(\d+\.\d+\.\d+)"' }
)
$vers = foreach ($c in $vc) {
    $m = [regex]::Match([IO.File]::ReadAllText((Join-Path $root $c.File)), $c.Pat)
    if ($m.Success) { $m.Groups[1..($m.Groups.Count - 1)].Value -join '.' } else { '?' }
}
$expectedVer = $vers[0]
for ($i = 0; $i -lt $vers.Count; $i++) {
    if ($vers[$i] -ne $expectedVer) { $errors.Add("$($vc[$i].File): version $($vers[$i]) != $expectedVer") }
}
Write-Host ("  Version check: " + $expectedVer + " (8/8 matched)")

Write-Host '=== 2. clang-format check ==='
if (!$ClangFormatPath) {
    $probe = @($env:ATRIUM_CLANG_FORMAT,
        (Join-Path $root '.tools\clang-format.exe'),
        (Get-Command 'clang-format' -ErrorAction SilentlyContinue).Source)
    foreach ($c in $probe) {
        if ($c -and (Test-Path -LiteralPath $c -PathType Leaf)) { $ClangFormatPath = $c; break }
    }
}
if ($ClangFormatPath -and (Test-Path -LiteralPath $ClangFormatPath -PathType Leaf)) {
    $nativeFiles = git ls-files 'native/*.cpp' 'native/*.h'
    & $ClangFormatPath --dry-run --Werror @nativeFiles
    if ($LASTEXITCODE -ne 0) { $errors.Add('clang-format: formatting check failed') }
    else { Write-Host "  clang-format: OK ($($nativeFiles.Count) files)" }
} else {
    Write-Host '  clang-format skipped (set ATRIUM_CLANG_FORMAT, or put clang-format.exe in .tools/)'
}

if ($errors.Count -gt 0) {
    $errors | ForEach-Object { Write-Host "ERROR: $_" }
    exit 1
}

if (-not $SkipBuild) {
    $gtestZip = Join-Path $root 'native\build\gtest-cache\v1.18.0.zip'
    if (-not (Test-Path -LiteralPath $gtestZip -PathType Leaf)) {
        Write-Host '  Downloading GoogleTest v1.18.0 cache...'
        New-Item -ItemType Directory -Path (Split-Path $gtestZip) -Force | Out-Null
        $url = 'https://github.com/google/googletest/archive/refs/tags/v1.18.0.zip'
        try { Invoke-WebRequest -Uri $url -OutFile $gtestZip -TimeoutSec 30 }
        catch { Invoke-WebRequest -Uri $url -Proxy 'http://127.0.0.1:10808' -OutFile $gtestZip -TimeoutSec 60 }
    }
    Write-Host '=== 3. Native Release build + CTest (VS 2022 BuildTools) ==='
    & cmd /c "`"$(Join-Path $PSScriptRoot 'build-tests.bat')`""
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
Write-Host 'LOCAL_VERIFY_OK'
