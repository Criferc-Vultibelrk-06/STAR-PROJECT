param([string]$Game=(Join-Path $PSScriptRoot '../Build/MeridianIntegrated/Windows/StarProject.exe'))
$ErrorActionPreference='Stop'
$gamePath=(Resolve-Path $Game).Path
$logDir=(Resolve-Path "$PSScriptRoot/../Build").Path
$run=[Guid]::NewGuid().ToString('N').Substring(0,10)
foreach($site in 'Port','Field','Orbit'){
    foreach($phase in 'Write','Read'){
        $log=Join-Path $logDir "Restart-$run-$site-$phase.log"
        # The writing process exits via the in-game Save and quit action.
        $exitMode=if($phase -eq 'Read'){'-TestExit="Automation Test Queue Empty"'}else{''}
        $options="-windowed -RenderOffscreen -nosound -unattended -SurveyTestProfile=$run$site -SurveyCheckpointCase=$site -SurveyCheckpointPhase=$phase -ExecCmds=`"Automation RunTests StarProject.Journal.ProcessRestart`" $exitMode -abslog=`"$log`""
        $proc=Start-Process $gamePath -PassThru -WindowStyle Hidden -ArgumentList $options
        if(!$proc.WaitForExit(90000)){throw "Game did not exit in time. See $log"}
        if($proc.ExitCode -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'Result={Success} Name={ProcessRestart}')){throw "Verification failed. See $log"}
        Write-Output "$site $phase passed ($log)"
    }
}
