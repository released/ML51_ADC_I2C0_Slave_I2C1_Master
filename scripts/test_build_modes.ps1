param([string]$UV4 = 'C:\Keil_v5\UV4\UV4.exe', [string]$HubRoot = $env:ML51_TEST_HUB_ROOT)
$ErrorActionPreference = 'Stop'
if (-not $HubRoot) { throw 'Pass -HubRoot for the optional isolated build lifecycle wrapper.' }
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$projectFile = Join-Path $projectRoot 'SampleCode\Template\Project\KEIL\Project_temp.uvproj'
$projectDirectory = Split-Path -Parent $projectFile
$sourceDirectory = Split-Path -Parent $projectDirectory
$hasAdc = Test-Path -LiteralPath (Join-Path $sourceDirectory 'adc_monitor.c')
$hasI2c = Test-Path -LiteralPath (Join-Path $sourceDirectory 'i2c1_master.c')
if (-not (Test-Path -LiteralPath $UV4 -PathType Leaf)) { throw "Keil not found: $UV4" }
[xml]$baseline = Get-Content -Raw -LiteralPath $projectFile
if (@($baseline.Project.Targets.Target).Count -ne 1) { throw 'Exactly one production target is required.' }
. (Join-Path $HubRoot 'scripts\invoke_hub_test.ps1')
$script:modeResults = [Collections.Generic.List[object]]::new()
$script:worker = $null
$result = Invoke-HubOwnedTest -ProjectRoot $projectRoot -Purpose 'Isolated Keil source membership and UART/ADC8 configuration builds' -MaxBytes 72MB -Action {
    param($run)
    $modes = @(0)
    if ($hasAdc) { $modes = @(0,1) }
    foreach ($mode in $modes) {
        $modeDirectory = Join-Path $run.Work ('define-' + $mode)
        New-Item -ItemType Directory -Path $modeDirectory | Out-Null
        [xml]$copy = $baseline.OuterXml
        $target = $copy.Project.Targets.Target
        $targetName = $target.TargetName
        $common = $target.TargetOption.TargetCommonOption
        $common.OutputDirectory = (Join-Path $modeDirectory 'Output') + '\'
        $common.ListingPath = (Join-Path $modeDirectory 'lst') + '\'
        foreach ($hook in @($common.BeforeCompile,$common.BeforeMake,$common.AfterMake)) {
            $hook.RunUserProg1 = '0'; $hook.RunUserProg2 = '0'
        }
        $controls = $target.TargetOption.Target51.C51.VariousControls
        if ($hasAdc) { $controls.Define = 'DEMO_ADC8_ENABLE=' + $mode }
        $controls.IncludePath = (($controls.IncludePath -split ';' | ForEach-Object {
            if ([IO.Path]::IsPathRooted($_)) { $_ } else { [IO.Path]::GetFullPath((Join-Path $projectDirectory $_)) }
        }) -join ';')
        foreach ($file in $target.Groups.Group.Files.File) {
            if ($null -ne $file -and $file.FilePath) { $file.FilePath = [IO.Path]::GetFullPath((Join-Path $projectDirectory $file.FilePath)) }
        }
        $copyFile = Join-Path $modeDirectory 'single-target.uvproj'
        $settings = [Xml.XmlWriterSettings]::new(); $settings.Encoding = [Text.UTF8Encoding]::new($false); $settings.Indent = $true
        $writer = [Xml.XmlWriter]::Create($copyFile,$settings)
        try { $copy.Save($writer) } finally { $writer.Dispose() }
        $log = Join-Path $modeDirectory 'build.log'
        $arguments = @('-b',('"' + $copyFile + '"'),'-t',$targetName,'-o',('"' + $log + '"'))
        $script:worker = Start-Process $UV4 -ArgumentList $arguments -WindowStyle Hidden -PassThru
        $null = $script:worker.Handle
        Register-HubTestProcess -Run $run -ProcessId $script:worker.Id
        $script:worker.WaitForExit()
        $logText = [IO.File]::ReadAllText($log)
        if ($script:worker.ExitCode -ne 0 -or $logText -notmatch '0 Error\(s\), 0 Warning\(s\)') { throw "Build failed. $logText" }
        $mapPath = Join-Path $common.ListingPath ($common.OutputName + '.map')
        $mapText = [IO.File]::ReadAllText($mapPath)
        $active = (($mapText -split "`n" | Where-Object { $_ -notmatch '\*DEL\*' }) -join "`n")
        $hasPrintf = $active -match '\b_PRINTF(?:517)?\b'
        $hasUart = $active.Contains('UART0_Init')
        if ($mode -eq 0 -and -not ($hasPrintf -and $hasUart)) { throw 'UART-enabled link check failed.' }
        if ($mode -eq 1 -and ($hasPrintf -or $hasUart -or $active -match '\b_PUTCHAR\b')) { throw 'UART/printf linked in ADC8 mode.' }
        $dmaBase = $null
        if ($hasAdc) {
            $match = [regex]::Match($mapText,'(?i)\b([0-9A-F]{8})H\s+SYMBOL\s+XDATA\s+---\s+dma_buffer\b')
            if (-not $match.Success) { throw 'DMA storage missing.' }
            $dmaBase = [Convert]::ToUInt32($match.Groups[1].Value,16) -band 0xFFFF
            if ($dmaBase + 9 -gt 0x800) { throw 'DMA exceeds XRAM.' }
        } elseif ($active -match 'ADC_Monitor_|ADC_ISR|dma_buffer') { throw 'ADC application linked into I2C-only image.' }
        if (-not $hasI2c -and $active -match 'I2C[01]_ISR|I2C_Master_|I2C0_Slave_|I2C1_Master_') { throw 'I2C application linked into ADC-only image.' }
        $image = Join-Path $common.OutputDirectory ($common.OutputName + '.hex')
        $script:modeResults.Add([pscustomobject]@{Define=$mode;Target=$targetName;Errors=0;Warnings=0;Printf=$hasPrintf;UartInit=$hasUart;DmaBase=$dmaBase;ImageSha256=(Get-FileHash $image).Hash})
        Write-Output "PASS $targetName mode=${mode}: 0 errors / 0 warnings; feature membership checked."
    }
} -Teardown {
    param($run)
    if ($script:worker -and -not $script:worker.HasExited) { throw 'Test-owned Keil still running; preserve work.' }
} -CollectArtifacts {
    param($run)
    Register-HubArtifactTree -Run $run -Producer 'Isolated Keil builds and compiler outputs'
} -Evidence {
    param($run,$outcome,$output)
    $record = [ordered]@{Outcome=$outcome;Modes=$script:modeResults.ToArray();ProjectSha256=(Get-FileHash $projectFile).Hash}
    $record | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 (Join-Path $projectRoot 'docs\internal\build-modes.json')
    $logs = foreach ($mode in @(0,1)) {
        $path = Join-Path $run.Work ('define-' + $mode + '\build.log')
        if (Test-Path -LiteralPath $path) { [IO.File]::ReadAllText($path) }
    }
    [IO.File]::WriteAllText((Join-Path $projectRoot 'docs\internal\build-modes.txt'),($logs -join "`r`n"))
}
$result.Output | Write-Output
$result | Select-Object Success,Outcome,CleanupRemoved
if (-not $result.Success) { $result | ConvertTo-Json -Depth 8; exit 1 }
