$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\')
$relativeRoots = @('build', 'SampleCode\Template\Project\KEIL\Output', 'SampleCode\Template\Project\KEIL\LST')
$files = @()
foreach ($relativeRoot in $relativeRoots) {
    $build = [IO.Path]::GetFullPath((Join-Path $projectRoot $relativeRoot))
    if (-not $build.StartsWith($projectRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Invalid intermediate root.'
    }
    $ancestor = $build
    while ($ancestor) {
        if ((Test-Path -LiteralPath $ancestor) -and
            ((Get-Item -LiteralPath $ancestor -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Refusing to traverse a reparse point: $ancestor"
        }
        $ancestor = [IO.Path]::GetDirectoryName($ancestor)
    }
    if (-not (Test-Path -LiteralPath $build)) { continue }
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($build)
    while ($pending.Count) {
        $item = Get-Item -LiteralPath $pending.Pop() -Force
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Refusing to traverse a reparse point: $($item.FullName)"
        }
        if ($item.PSIsContainer) {
            foreach ($child in Get-ChildItem -LiteralPath $item.FullName -Force) {
                $pending.Push($child.FullName)
            }
        } else { $files += $item }
    }
}
# Preflight all roots before deleting only compiler intermediates.
$extensions = @('.obj', '.pch', '.idb', '.pdb', '.ilk', '.res', '.iobj', '.ipdb',
    '.tlog', '.lastbuildstate', '.lst', '.ls1', '.src', '.crf', '.dep', '.d', '.lnp')
$removed = 0
foreach ($file in $files) {
    $inObjects = $file.FullName.StartsWith((Join-Path $projectRoot 'build\obj') + '\',
        [StringComparison]::OrdinalIgnoreCase)
    $known = $file.Extension.ToLowerInvariant() -in $extensions
    if ($inObjects -and ($file.Extension.ToLowerInvariant() -in @('.lib', '.exp', '.recipe', '.rsp', '.manifest') -or
        $file.Name -like '*.vcxproj.FileListAbsolute.txt')) { $known = $true }
    if ($known) {
        Remove-Item -LiteralPath $file.FullName -Force
        $removed++
    }
}
Write-Host "Clean complete: $removed allowlisted compiler files removed."
Write-Host 'Preserved HEX/BIN/M51/debug images, EXE/INI/DLL, logs and unknown files.'
