param([string]$HubRoot = $env:ML51_TEST_HUB_ROOT)
$ErrorActionPreference = 'Stop'
if (-not $HubRoot) { throw 'Pass -HubRoot for the optional lifecycle wrapper, or run python scripts/tests/run_host_tests.py --work <empty-directory>.' }
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
. (Join-Path $HubRoot 'scripts\invoke_hub_test.ps1')
$python = (Get-Command python.exe -CommandType Application | Select-Object -First 1).Source
$script:worker = $null
$result = Invoke-HubOwnedTest -ProjectRoot $projectRoot -Purpose 'Feature-specific actual-source register and console model' -MaxBytes 12MB -Action {
    param($run)
    $stdout = Join-Path $run.Work 'stdout.log'
    $stderr = Join-Path $run.Work 'stderr.log'
    $arguments = @('-B',('"' + (Join-Path $PSScriptRoot 'tests\run_host_tests.py') + '"'),'--work',('"' + $run.Work + '"'))
    $script:worker = Start-Process $python -ArgumentList $arguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $null = $script:worker.Handle
    Register-HubTestProcess -Run $run -ProcessId $script:worker.Id
    $script:worker.WaitForExit()
    if ($script:worker.ExitCode -ne 0) { throw ('Host model failed: ' + [IO.File]::ReadAllText($stderr)) }
} -Teardown {
    param($run)
    if ($script:worker -and -not $script:worker.HasExited) { throw 'Test worker still active; preserve work.' }
} -CollectArtifacts {
    param($run)
    # The fresh work contains only copied fixtures and compiler-owned outputs.
    Register-HubArtifactTree -Run $run -Producer 'Feature-specific MSVC register-model runner'
} -Evidence {
    param($run,$outcome,$output)
    $captured = foreach ($name in @('stdout.log','stderr.log')) {
        $path = Join-Path $run.Work $name
        if (Test-Path -LiteralPath $path) { [IO.File]::ReadAllText($path) }
    }
    $hashes = Get-ChildItem -LiteralPath (Join-Path $projectRoot 'SampleCode\Template\Project') -File | Where-Object Extension -In '.c','.h' | Get-FileHash
    $record = "Outcome: $outcome`r`n" + ($captured -join "`r`n") + ($hashes | Format-Table -AutoSize | Out-String -Width 250)
    [IO.File]::WriteAllText((Join-Path $projectRoot 'docs\internal\host-tests.txt'),$record)
    $captured | Write-Output
}
$result | Select-Object Success,Outcome,CleanupRemoved
if (-not $result.Success) { $result | ConvertTo-Json -Depth 8; exit 1 }
