# Run the atmosphere visual tests in a standalone game process and collect the frames.
#
#   .\Tools\CaptureAtmosphereViews.ps1 -EngineRoot 'C:\Program Files\Epic Games\UE_5.8' -Tag After
#
# Uses the editor binaries in -game mode (no cook needed) unless -Game points at a packaged
# StarProject.exe. Frames go to Saved/AtmosphereViews/<Tag>/, the benchmark CSV to
# Saved/CloudTraverse/timings.csv and the log to Saved/AtmosphereViews/<Tag>.log.
# -Tests selects the automation filter; -Preset applies a visual preset at startup;
# -ExtraExec adds comma-separated console commands before the tests (diagnostics).
param(
    [string]$EngineRoot,
    [string]$Game,
    [string]$Tag = 'Current',
    [string]$Tests = 'StarProject.Atmosphere.Visual',
    [string]$Preset = '',
    [string]$ExtraExec = '',
    [int]$ResX = 1280,
    [int]$ResY = 720,
    [switch]$Film
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$out = Join-Path $root "Saved/AtmosphereViews"
New-Item -ItemType Directory -Force $out | Out-Null
$log = Join-Path $out "$Tag.log"
$exec = "r.ScreenPercentage 100,r.DynamicRes.OperationMode 0,t.MaxFPS 0,"
if ($ExtraExec) { $exec += "$ExtraExec," }
$exec += "Automation RunTests $Tests"
$common = @('-RenderOffscreen', '-unattended', '-nosound', '-windowed', '-ForceRes', "-ResX=$ResX", "-ResY=$ResY",
    '-NoVSync', '-NoScreenMessages', "`"-ExecCmds=$exec`"", '"-TestExit=Automation Test Queue Empty"',
    "-AtmosphereViewTag=$Tag", "`"-abslog=$log`"")
if ($Preset) { $common += "-AtmospherePreset=$Preset" }
if ($Film) { $common += '-CloudFilm' }
if ($Game) {
    $exe = (Resolve-Path $Game).Path
    $argsList = $common
} else {
    if (!$EngineRoot) { throw 'Pass -EngineRoot (editor -game mode) or -Game (packaged build).' }
    $exe = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe'
    $argsList = @("`"$(Join-Path $root 'StarProject.uproject')`"", '-game') + $common
}
$proc = Start-Process -FilePath $exe -ArgumentList $argsList -WindowStyle Hidden -Wait -PassThru
$results = Select-String -LiteralPath $log -Pattern 'Test Completed\. Result=\{(\w+)\} Name=\{([^}]+)\}' |
    ForEach-Object { '{0,-8} {1}' -f $_.Matches[0].Groups[1].Value, $_.Matches[0].Groups[2].Value }
$results
if ($proc.ExitCode -ne 0) { throw "Game exited with $($proc.ExitCode); see $log" }
if (!$results) { throw "No automation results in $log" }
if ($results -match '^Fail') { throw "Failures; see $log" }
Write-Output "Frames in $(Join-Path $out $Tag); log $log"
