# Classifies git diff changes for GitHub Actions path filtering and diff-based fast-tiering.
# pull_request diffs against the PR base, push diffs against github.event.before, and everything
# else (schedule, workflow_dispatch, tag pushes) is the full suite by design.
param(
    [string]$EventName = '',
    [string]$BaseRef = '',
    [string]$RefType = '',
    [string]$Before = '',
    [switch]$ForceFull,
    [string]$RepoRoot = (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)),
    [string[]]$ChangedFiles = $null,
    [string]$GitHubOutput = ''
)
$ErrorActionPreference = 'Stop'

function Get-ChangeClassification {
    param(
        [string]$EventName = '',
        [bool]$ForceFull = $false,
        [string[]]$ChangedFiles = @(),
        [bool]$BaseUnavailable = $false
    )

    if ($ForceFull -or $BaseUnavailable) {
        return [ordered]@{
            full      = $true
            lint      = $true
            native    = $true
            settings  = $true
            locales   = $true
            tools     = $true
            packaging = $true
        }
    }

    $norm = @($ChangedFiles | ForEach-Object { ([string]$_).Trim().Replace('\', '/') -replace '^\./', '' } | Where-Object { $_ })
    $matchAny = {
        param([string]$pattern)
        [bool]($norm | Where-Object { $_ -match $pattern } | Select-Object -First 1)
    }

    $pureDocsRx = '^(?:docs/(?!SETTINGS-PROTOCOL\.md$)|[^/]+\.md$|NOTICE$|\.github/ISSUE_TEMPLATE/|\.github/pull_request_template\.md$)'
    $full = & $matchAny '^(\.github/workflows/(build|release)\.yml|global\.json|Directory\.[^/]+|native/CMakeLists\.txt|native/CMakePresets\.json|tools/ci/.*)$'
    $lint = $full -or [bool]($norm | Where-Object { $_ -notmatch $pureDocsRx } | Select-Object -First 1)

    $pkgPatterns = @(
        'tools/build\.ps1$',
        'tools/Uninstall\.ps1$',
        'tools/verify-package\.ps1$',
        'tools/[Uu]pdate',
        'tools/tests/(update|uninstall|verify-package)\.tests\.ps1$',
        'tools/tests/package-ownership\.fixtures\.ps1$',
        'settings/Atrium\.Settings/(Atrium\.Settings\.csproj|app\.manifest|Properties/.*)$',
        'native/core/(core\.manifest|core\.rc)$',
        'native/indexer/service/indexer\.rc\.in$',
        'native/indexer/index_protocol\.h$',
        'assets/',
        'LICENSE$'
    )
    $pkgRx = '^(' + ($pkgPatterns -join '|') + ')'

    return [ordered]@{
        full      = $full
        lint      = $lint
        native    = (& $matchAny '^native/')
        settings  = (& $matchAny '^(settings/|tests/|docs/SETTINGS-PROTOCOL\.md$)')
        locales   = (& $matchAny '^(locales/|tests/fixtures/locales/)')
        tools     = (& $matchAny '^(tools/|\.clang-tidy$|\.clang-format$|\.editorconfig$|\.gitattributes$)')
        packaging = (& $matchAny $pkgRx)
    }
}

function Resolve-CiChanges {
    param(
        [string]$EventName = '',
        [string]$BaseRef = '',
        [string]$RefType = '',
        [string]$Before = '',
        [switch]$ForceFull,
        [string]$RepoRoot = (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)),
        [string[]]$ChangedFiles = $null
    )

    $full = { Get-ChangeClassification -EventName $EventName -BaseUnavailable $true }

    if ($ForceFull) { return & $full }
    # Only the two events that carry a trusted base diff; the rest keep the whole suite.
    if ($EventName -ne 'pull_request' -and $EventName -ne 'push') { return & $full }
    # A tag is always cut from a commit main already built: release asks build.yml for packaging only.
    if ($EventName -eq 'push' -and $RefType -eq 'tag') { return & $full }

    if ($null -ne $ChangedFiles) {
        return Get-ChangeClassification -EventName $EventName -ChangedFiles $ChangedFiles
    }

    $base = ''
    $threeDot = $false
    if ($EventName -eq 'pull_request') {
        if (-not $BaseRef) {
            Write-Host 'Missing pull_request base ref; falling back to full CI.'
            return & $full
        }
        $base = "origin/$BaseRef"
        $threeDot = $true
    } else {
        # A new branch, a deleted ref or a force-push past the recorded tip all arrive as zeros or a stranger.
        if (-not $Before -or $Before -match '^0+$') {
            Write-Host 'No usable push base (github.event.before); falling back to full CI.'
            return & $full
        }
        $base = $Before
    }

    & git -C $RepoRoot rev-parse --verify --quiet "$base^{commit}" *> $null
    if ($LASTEXITCODE -ne 0) {
        $global:LASTEXITCODE = 0
        Write-Host "Base ref $base unavailable; falling back to full CI."
        return & $full
    }
    # A PR base only has to share history (main may have moved on); a push base must be the real parent,
    # since anything else turns the range below into a whole-tree patch.
    if ($threeDot) {
        & git -C $RepoRoot merge-base $base HEAD *> $null
        if ($LASTEXITCODE -ne 0) {
            $global:LASTEXITCODE = 0
            Write-Host "No common ancestor with $base; falling back to full CI."
            return & $full
        }
    } else {
        & git -C $RepoRoot merge-base --is-ancestor $base HEAD *> $null
        if ($LASTEXITCODE -ne 0) {
            $global:LASTEXITCODE = 0
            Write-Host "$base is not an ancestor of HEAD; falling back to full CI."
            return & $full
        }
    }

    # --no-renames emits both old and new paths so moving a file out of native/ or settings/ still triggers its checks.
    $range = if ($threeDot) { "$base...HEAD" } else { "$base..HEAD" }
    $rawChanged = @(& git -C $RepoRoot -c core.quotepath=false diff --no-renames --name-only $range)
    if ($LASTEXITCODE -ne 0) {
        $global:LASTEXITCODE = 0
        Write-Host "git diff failed for $range; falling back to full CI."
        return & $full
    }
    return Get-ChangeClassification -EventName $EventName -ChangedFiles $rawChanged
}

if ($MyInvocation.InvocationName -ne '.') {
    $result = Resolve-CiChanges -EventName $EventName -BaseRef $BaseRef -RefType $RefType -Before $Before `
        -ForceFull:$ForceFull -RepoRoot $RepoRoot -ChangedFiles $ChangedFiles
    if ($GitHubOutput) {
        $lines = foreach ($k in $result.Keys) { "$k=$($result[$k].ToString().ToLowerInvariant())" }
        $lines | Out-File -FilePath $GitHubOutput -Append -Encoding utf8
    } else {
        $result | ConvertTo-Json -Compress
    }
    exit 0
}
