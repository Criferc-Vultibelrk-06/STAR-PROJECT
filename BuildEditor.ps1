param([string]$EngineRoot)
$ErrorActionPreference = 'Stop'
if (!$EngineRoot) {
    $version = (Get-Content -Raw (Join-Path $PSScriptRoot 'StarProject.uproject') | ConvertFrom-Json).EngineAssociation
    $localEngine = Join-Path $PSScriptRoot "UNREAL ENGINE/UE_$version"
    if (!(Test-Path $localEngine)) { $localEngine = Join-Path (Split-Path -Parent $PSScriptRoot) "UNREAL ENGINE/UE_$version" }
    if (Test-Path (Join-Path $localEngine 'Engine/Build/BatchFiles/Build.bat')) {
        $EngineRoot = $localEngine
    }
}
if (!$EngineRoot) {
    $manifest = Join-Path $env:ProgramData 'Epic/UnrealEngineLauncher/LauncherInstalled.dat'
    if (Test-Path $manifest) {
        $engines = (Get-Content -Raw $manifest | ConvertFrom-Json).InstallationList |
            Where-Object AppName -match '^UE_5\.' |
            Sort-Object { [version]($_.AppName.Substring(3)) } -Descending
        $EngineRoot = ($engines | Select-Object -First 1).InstallLocation
    }
}
if (!$EngineRoot) { throw 'Specify -EngineRoot pointing to an installed UE5 directory.' }
$build = Join-Path $EngineRoot 'Engine/Build/BatchFiles/Build.bat'
if (!(Test-Path -LiteralPath $build)) { throw "Build.bat missing under $EngineRoot" }
$project = Join-Path $PSScriptRoot 'StarProject.uproject'
& $build StarProjectEditor Win64 Development "-Project=$project" -WaitMutex
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Output "Editor module built for $project"
