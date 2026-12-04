[CmdletBinding()]
param(
    [Parameter(Position = 0)]
    [string]$Name
)

$ErrorActionPreference = 'Stop'

function Write-Status {
    param(
        [string]$Label,
        [string]$Message
    )

    Write-Host "[$Label] $Message"
}

function Assert-ValidName {
    param([string]$Value)

    if ([string]::IsNullOrWhiteSpace($Value)) {
        throw 'Example name cannot be empty.'
    }

    if ($Value -notmatch '^[A-Za-z0-9_]+$') {
        throw 'Example name must contain only letters, digits, and underscores.'
    }
}

if ([string]::IsNullOrWhiteSpace($Name)) {
    $Name = Read-Host 'Enter new example name'
}

Assert-ValidName $Name

# Support both script file execution and interactive/selection execution
$scriptDir = if ($PSScriptRoot) { $PSScriptRoot } else { (Get-Location).Path }
$repoRoot = Split-Path $scriptDir -Parent
$templateRoot = Join-Path $repoRoot 'Example\LH32M0G3x\Template_Minimal'
$targetRoot = Join-Path $repoRoot "Example\LH32M0G3x\$Name"
$targetKeilRoot = Join-Path $targetRoot 'KEIL'
$copyMap = [ordered]@{
    'main.c'                        = 'main.c'
    'lh32m0xx_it.c'                 = 'lh32m0xx_it.c'
    'lh32m0xx_lhl.h'                = 'lh32m0xx_lhl.h'
    'KEIL\TEMPLATE_MINIMAL.uvprojx' = "KEIL\$Name.uvprojx"
    'KEIL\TEMPLATE_MINIMAL.uvoptx'  = "KEIL\$Name.uvoptx"
}

if (-not (Test-Path $templateRoot -PathType Container)) {
    throw "Template directory not found: $templateRoot"
}

foreach ($relativePath in $copyMap.Keys) {
    $sourcePath = Join-Path $templateRoot $relativePath
    if (-not (Test-Path $sourcePath -PathType Leaf)) {
        throw "Required template file is missing: $sourcePath"
    }
}

if (Test-Path $targetRoot) {
    throw "Target example already exists: $targetRoot"
}

try {
    New-Item -ItemType Directory -Path $targetRoot | Out-Null
    New-Item -ItemType Directory -Path $targetKeilRoot | Out-Null

    Write-Status 'OK' "Template found: $templateRoot"
    Write-Status 'OK' "Project name: $Name"
    Write-Status 'OK' "Created: $targetRoot"

    foreach ($entry in $copyMap.GetEnumerator()) {
        $sourcePath = Join-Path $templateRoot $entry.Key
        $destinationPath = Join-Path $targetRoot $entry.Value

        Copy-Item $sourcePath $destinationPath -Force

        if ($destinationPath -like '*.uvprojx' -or $destinationPath -like '*.uvoptx') {
            Write-Status 'OK' "Generated: $($entry.Value)"
        }
        else {
            Write-Status 'OK' "Copied: $($entry.Value)"
        }
    }

    $uvprojxPath = Join-Path $targetKeilRoot "$Name.uvprojx"
    $uvprojxContent = Get-Content $uvprojxPath -Raw

    if ($uvprojxContent -notmatch '<OutputName>.*?</OutputName>') {
        throw "Could not find <OutputName> tag in $uvprojxPath"
    }

    $updatedUvprojxContent = $uvprojxContent -replace '<OutputName>.*?</OutputName>', "<OutputName>$Name</OutputName>"

    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($uvprojxPath, $updatedUvprojxContent, $utf8NoBom)

    Write-Status 'OK' "Updated OutputName to $Name"
    Write-Status 'DONE' 'Project created successfully.'
    Write-Host "Project directory: $targetRoot"
    Write-Host "Keil project: $uvprojxPath"
}
catch {
    # Rollback and clean up target directory on failure
    if (Test-Path $targetRoot) {
        Remove-Item -Path $targetRoot -Recurse -Force -ErrorAction SilentlyContinue
    }
    throw $_
}