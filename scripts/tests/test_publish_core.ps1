param([Parameter(Mandatory=$true)][string]$Work)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\first_publication_review.ps1')
. (Join-Path $PSScriptRoot '..\github_publish_core.ps1')
$script:checks = 0
function Check([bool]$Condition,[string]$Name) {
    $script:checks++
    if (!$Condition) { throw ('FAIL: ' + $Name) }
}
function ExpectFailure([scriptblock]$Action,[string]$Name) {
    $failed = $false
    try { & $Action | Out-Null } catch { $failed = $true }
    Check $failed $Name
}
function Put([string]$Path,[string]$Text) {
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path))
    [IO.File]::WriteAllText($Path,$Text,[Text.UTF8Encoding]::new($false))
}
$root = Join-Path $Work 'source'
$bare = Join-Path $Work 'remote.git'
[void](New-Item -ItemType Directory -Path $root,$bare)
[void](Invoke-PublishProcess git @('init','-b','main',$root))
[void](Invoke-PublishProcess git @('init','--bare','-b','main',$bare))
[void](Invoke-PublishGit $root @('config','user.name','Publisher fixture'))
[void](Invoke-PublishGit $root @('config','user.email','fixture@example.invalid'))
[void](Invoke-PublishGit $root @('remote','add','origin',$bare))
Put (Join-Path $root 'README.md') "# Fixture`n"
Put (Join-Path $root '.gitignore') "docs/internal/`n*.hex`ngithub_push.bat`n"
Put (Join-Path $root 'SampleCode/Template/Project/main.c') 'void main(void) {}'
Put (Join-Path $root 'SampleCode/Template/Project/KEIL/Project_temp.uvproj') '<Project />'
[void][IO.Directory]::CreateDirectory((Join-Path $root 'Library'))
Put (Join-Path $root 'firmware.hex') 'synthetic fixture bytes, never a board image'
Put (Join-Path $root 'private.log') 'Synthetic excluded raw record'
Put (Join-Path $root 'github_push.bat') 'Synthetic local entry'
$target = @{Root=$root;Repository='fixture/test';Remote=$bare;Branch='main';Title='Fixture';IdentityFiles=@('README.md');DeliveryFiles=@();Visibility='PUBLIC';HostOnly=$false;RulesSha256=('0'*64);Image='firmware.hex'}
$probe = {
    param($t)
    $refs = (Invoke-PublishGit $t.Root @('ls-remote','--heads','origin','main')).Text
    $sha = if ($refs) { ($refs -split '\s+')[0] } else { '' }
    return @{Repository='fixture/test';Visibility='PUBLIC';Private=$false;Sha=$sha}
}
function Board([string]$Status='PASS',[string]$Source='') {
    if (!$Source) { $Source = Get-FirmwareSourceHash $root }
    $hash = (Get-FileHash (Join-Path $root 'firmware.hex')).Hash.ToLowerInvariant()
    Put (Join-Path $root 'docs/internal/BOARD_ACCEPTANCE.psd1') "@{status='$Status';source_sha256='$Source';image_sha256='$hash';evidence='Synthetic gate fixture only; not board acceptance.'}"
}
function Review($Plan) {
    $hash = Get-PublishReviewHash $Plan.Snapshot
    $checks = @('project_rules','structure_behavior','public_docs','privacy','artifacts_cleanup','verification','history_scope','publisher_scope','firmware_public_gate') | ForEach-Object { "$_=@{status='PASS';evidence='Synthetic gate fixture only.'}" }
    Put (Join-Path $root 'docs/internal/FIRST_PUBLISH_REVIEW.psd1') ("@{schema=1;project_root='$root';domain='mcu';repository='fixture/test';visibility='public';branch='main';snapshot_sha256='$hash';rules_sha256='"+('0'*64)+"';firmware_related=`$true;checks=@{"+($checks -join ';')+"}}")
}
$plan = New-PublishPlan $target -Probe $probe
Check (!$plan.Snapshot.Head) 'Unborn repository supported'
Check (!$plan.Remote.Sha) 'Independently probed empty bare remote'
Check (!$plan.Snapshot.Entries.ContainsKey('private.log')) 'Raw logs excluded'
Check (!$plan.Snapshot.Entries.ContainsKey('github_push.bat')) 'Local batch excluded'
Check (!$plan.Snapshot.Entries.ContainsKey('firmware.hex')) 'Compiled images excluded'
ExpectFailure { Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe } 'Missing board record blocks before staging'
Check ((Get-PublishIndex $root).Count -eq 0) 'Index preserved after missing board evidence'
Board -Status PENDING
ExpectFailure { Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe } 'Pending board gate blocks'
Board -Source ('1'*64)
ExpectFailure { Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe } 'Stale source binding blocks'
Board
ExpectFailure { Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe } 'Missing first review blocks'
Review $plan
Put (Join-Path $root 'README.md') "# Fixture`nChanged after preview`n"
ExpectFailure { Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe } 'Changed preview blocks'
Put (Join-Path $root 'README.md') "# Fixture`n"
$plan = New-PublishPlan $target -Probe $probe
Review $plan
Invoke-PublishPlan $plan 'Initial fixture' -Probe $probe
$first = (Invoke-PublishGit $root @('rev-parse','HEAD')).Text
Check ((& $probe $target).Sha -ceq $first) 'Initial exact SHA pushed to fixture bare remote'
Check (((Invoke-PublishGit $root @('rev-list','--parents','-n','1','HEAD')).Text -split ' ').Count -eq 1) 'Initial commit has no parent'
Check ((Invoke-PublishGit $root @('ls-files','--','private.log','firmware.hex','github_push.bat','docs/internal')).Text -eq '') 'Excluded bytes never staged'
$plan = New-PublishPlan $target -Probe $probe
Invoke-PublishPlan $plan 'No changes' -Probe $probe
Check ((Invoke-PublishGit $root @('rev-parse','HEAD')).Text -ceq $first) 'No-change update makes no commit'
Put (Join-Path $root 'README.md') "# Fixture`nA documented update`n"
$plan = New-PublishPlan $target -Probe $probe
Invoke-PublishPlan $plan 'Document fixture update' -Probe $probe
Check ((& $probe $target).Sha -cne $first) 'Repeat update supported'
$target.Visibility = 'PRIVATE'
ExpectFailure { New-PublishPlan $target -Probe $probe } 'Visibility mismatch blocks'
$target.Visibility = 'PUBLIC'
[void](Invoke-PublishGit $root @('remote','remove','origin'))
$local = New-PublishPlan $target -LocalOnly
Check $local.LocalOnly 'Local preview works before one-time creation'
ExpectFailure { New-PublishPlan $target -Probe $probe } 'Upload requires configured origin'
[void](Invoke-PublishGit $root @('remote','add','origin',$bare))
[void](Invoke-PublishGit $root @('remote','set-url','origin',(Join-Path $Work 'wrong.git')))
ExpectFailure { New-PublishPlan $target -LocalOnly } 'Wrong pinned origin blocks'
Check (Test-PublishConfirmation 'PUSH') 'Exact PUSH accepted'
Check (!(Test-PublishConfirmation 'push')) 'Lowercase confirmation rejected'
Check (!(Test-PublishConfirmation '')) 'Empty confirmation cancels'
Write-Output "PASS publisher core: $script:checks checks; local bare fixture only, no GitHub writes."
