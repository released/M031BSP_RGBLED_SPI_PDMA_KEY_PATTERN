param([switch]$DryRun, [switch]$CheckLocal, [switch]$Yes, [string]$ScopeFile,
      [string]$RulesRoot, [string]$Message = 'Update RGB LED pattern firmware and documentation')

$ErrorActionPreference = 'Stop'
try {
    if (($DryRun -and $CheckLocal) -or ($Yes -and ($DryRun -or $CheckLocal))) {
        throw 'Select preview, local check, or publication separately.'
    }
    . (Join-Path $PSScriptRoot 'first_publication_review.ps1')
    . (Join-Path $PSScriptRoot 'github_publish_core.ps1')

    $root = [IO.Path]::GetFullPath($PSScriptRoot).TrimEnd('\')
    $target = @{
        Root = $root
        Repository = 'released/M031BSP_RGBLED_SPI_PDMA_KEY_PATTERN'
        Remote = 'https://github.com/released/M031BSP_RGBLED_SPI_PDMA_KEY_PATTERN.git'
        Visibility = 'PUBLIC'
        Branch = 'main'
        Title = 'M032 RGB LED UART KEY Pattern'
        IdentityFiles = @('README.md','README.en.md','SampleCode/Template/Keil/Template.uvprojx','SampleCode/Template/main.c')
        DeliveryFiles = @()
        RulesHash = ''
    }
    if ($RulesRoot) {
        $rulesRootPath = (Resolve-Path -LiteralPath $RulesRoot).Path
        $ruleNames = @('AGENTS.md','rules/agent-workflow.md','rules/mcu-device.md','rules/public-docs-publication.md',
                       'skills/github-publication/SKILL.md','skills/github-publication/references/first-publication.md')
        $evidence = foreach ($name in $ruleNames) {
            $rule = Assert-PublishPath $rulesRootPath $name
            $name+':'+(Get-FileHash -LiteralPath $rule -Algorithm SHA256).Hash.ToLowerInvariant()
        }
        $target.RulesHash = Get-FirstPublicationTextHash ($evidence -join "`n")
    }
    if ($ScopeFile) {
        $scope = Get-Content -LiteralPath (Assert-PublishPath $root $ScopeFile) -Raw -Encoding UTF8 | ConvertFrom-Json
        if (!$scope.Count) { throw 'Exact publication scope cannot be empty.' }
        foreach ($relative in $scope) {
            if ($relative -isnot [string]) { throw 'Scope entries must be relative paths.' }
            [void](Assert-PublishPath $root $relative)
        }
        $target.ScopePaths = @($scope | ForEach-Object { $_.Replace('\','/') })
    }
    $plan = New-PublishPlan $target -LocalOnly:$CheckLocal
    Show-PublishPlan $plan
    if ($CheckLocal -or $DryRun) { exit 0 }
    if ($Yes -and $plan.Remote.Sha -and !$ScopeFile) { throw 'Automatic updates require a reviewed -ScopeFile.' }
    if (!$Yes -and !(Test-PublishConfirmation (Read-Host 'Type PUSH to commit and push the reviewed scope'))) {
        Write-Output 'CANCELED: no index, commit, or remote change.'
        exit 0
    }
    Invoke-PublishPlan $plan $Message
    exit 0
} catch {
    Write-Error $_.Exception.Message -ErrorAction Continue
    exit 1
}
