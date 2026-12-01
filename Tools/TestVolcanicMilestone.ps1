param(
    [Parameter(Mandatory)][ValidateSet('Fixture','Pilot','Fixed','Motion','Streaming','V2Cost')][string]$Check,
    [Parameter(Mandatory)][string]$Editor,
    [Parameter(Mandatory)][string]$Output
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$app = (Resolve-Path -LiteralPath $Editor).Path
if (Test-Path -LiteralPath $Output) { throw "Use a new evidence directory: $Output" }
$dest = (New-Item -ItemType Directory -Path $Output).FullName
$project = Join-Path $root 'StarProject.uproject'
$filters = @{
    Fixture = 'StarProject.Prototype.TerrainGroups'
    Pilot = 'TerrainLab.Meridian.PilotViews'
    Fixed = 'TerrainLab.Meridian.FixedViews'
    Motion = 'TerrainLab.Meridian.MovingField'
    Streaming = 'TerrainLab.Meridian.StreamingFlight'
    V2Cost = 'TerrainLab.Meridian.V2SurfaceCost'
}
$map = '/Engine/Maps/Entry?game=/Script/Engine.GameModeBase'
if ($Check -eq 'Pilot') { $map = '/Engine/Maps/Entry?game=/Script/StarProject.VolcanicFieldMode' }
$mode = @($map,'-game','-RenderOffscreen','-d3d11','-windowed','-ResX=1280','-ResY=720','-ForceRes','-NoVSync')
if ($Check -eq 'Pilot') { $mode = $mode -replace 'ResX=1280','ResX=1920' -replace 'ResY=720','ResY=1080' }
if ($Check -eq 'Fixture') { $mode = @('/Engine/Maps/Entry','-nullrhi') }
# This gate polls the automation controller on the empty Entry map, before
# the experiment starts. Each performance test applies its own warmup.
if ($Check -in 'Motion','Fixed','Streaming','V2Cost') {
    $mode += '-ini:Engine:[/Script/Engine.AutomationTestSettings]:DefaultInteractiveFramerate=5.0'
}
$filter = $filters[$Check]
$log = Join-Path $dest 'Native.log'
$argsForUE = @($project) + $mode + @('-unattended','-nosound','-nosplash','-NoLiveCoding',
    '-ddc=InstalledNoZenLocalFallback',"-UserDir=$dest/Profile","-SurveyTestProfile=Volcanic$Check",
    "-ExecCmds=Automation RunTests $filter",'-TestExit=Automation Test Queue Empty',
    "-AbsLog=$log","-ReportExportPath=$dest/Report")
$manifest = [ordered]@{
    revision = (git -C $root rev-parse HEAD)
    status = @(git -C $root status --short)
    binarySHA256 = (Get-FileHash (Join-Path $root 'Binaries/Win64/UnrealEditor-StarProject.dll')).Hash
    editor = $app
    args = $argsForUE
}
$manifest | ConvertTo-Json | Set-Content -Encoding UTF8 "$dest/invocation.json"
& $app @argsForUE *> $null
$result = $LASTEXITCODE
if (!(Test-Path "$dest/Report/index.json")) { throw "Missing automation report, editor exit $result. See $log" }
$report = Get-Content -Raw "$dest/Report/index.json" | ConvertFrom-Json
$report.tests | Select-Object fullTestPath,state,warnings,errors
$required = @($filter)
if ($Check -eq 'Fixture') {
    $required = @('Sampling','LandingContact','AdaptiveSeams','FieldContinuity','FieldMaterials','FullScaleTraversal','RockContact') |
        ForEach-Object { "$filter.$_" }
}
foreach ($test in $required) {
    if ($test -notin $report.tests.fullTestPath) { throw "Missing requested test $test" }
}
if ($result -ne 0 -or $report.failed -or $report.notRun -or $report.inProcess -or
    $report.tests.Count -lt 1 -or ($report.succeeded + $report.succeededWithWarnings) -ne $report.tests.Count) {
    throw "Incomplete automation run. See $log"
}

