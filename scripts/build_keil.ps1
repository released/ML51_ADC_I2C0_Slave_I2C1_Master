param([string]$UV4 = 'C:\Keil_v5\UV4\UV4.exe')
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$project = Join-Path $projectRoot 'SampleCode\Template\Project\KEIL\Project_temp.uvproj'
$recordRoot = Join-Path $projectRoot 'docs\internal'
$log = Join-Path $recordRoot 'ML51_ADC_I2C_Demo-build.log'
if (-not (Test-Path -LiteralPath $UV4 -PathType Leaf)) { throw "Keil uVision not found: $UV4" }
New-Item -ItemType Directory -Path $recordRoot -Force | Out-Null
$argsList = @('-b',('"' + $project + '"'),'-t','ML51_ADC_I2C_Demo','-o',('"' + $log + '"'))
$process = Start-Process -FilePath $UV4 -ArgumentList $argsList -WindowStyle Hidden -PassThru
$null = $process.Handle
$process.WaitForExit()
$buildExit = $process.ExitCode
if (Test-Path -LiteralPath $log) { Get-Content -LiteralPath $log }
if ($buildExit -ne 0) { exit $buildExit }
$relativeImage = 'SampleCode\Template\Project\KEIL\Output\ML51_ADC_I2C_Demo.hex'
$image = Join-Path $projectRoot $relativeImage
if (-not (Test-Path -LiteralPath $image -PathType Leaf)) { throw 'Keil returned success without the HEX image.' }
Write-Host "HEX: $image"
Get-FileHash -LiteralPath $image -Algorithm SHA256 | Format-List
exit 0
