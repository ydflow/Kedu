param(
  [Parameter(Mandatory=$true)][string]$Electron,
  [string[]]$Cases = @('regular','lazy-flat','single','many','repeat','unknown','empty','flat-many','zoom')
)
$ErrorActionPreference='Stop'
$runtime=(Resolve-Path -LiteralPath $Electron).Path
if ([IO.Path]::GetFileName($runtime) -ine 'electron.exe') { throw 'Pass the path of the Electron runtime.' }
$project=Split-Path -Parent $PSScriptRoot
$entry=Join-Path $PSScriptRoot 'window.js'
& (Join-Path $project 'build.cmd') integration
if ($LASTEXITCODE -ne 0) { throw 'Test build failed.' }
$runner=Join-Path $project 'build\integration.exe'
foreach($scenario in $Cases) {
    if ($scenario -notmatch '^[a-z-]+$') { throw 'Unexpected test name' }
    $scratch=Join-Path $project ('build\cases\'+$scenario+'-'+[Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $scratch -Force | Out-Null
    Write-Output ("Testing " + $scenario)
    $p=Start-Process -FilePath $runtime -ArgumentList @('"' + $entry + '"','"' + $scratch + '"',$scenario) -PassThru -WindowStyle Hidden -RedirectStandardError (Join-Path $scratch 'stderr.log')
    $signal=Join-Path $scratch 'state.txt'
    try {
        for ($i=0; $i -lt 100 -and !$p.HasExited -and !(Test-Path -LiteralPath $signal); $i++) { Start-Sleep -Milliseconds 120 }
        if (!(Test-Path -LiteralPath $signal)) { throw 'Fixture startup failed.' }
        & $runner $scratch
        if ($LASTEXITCODE -ne 0) { throw "Failed in $scenario" }
    }
    finally {
        [IO.File]::WriteAllText((Join-Path $scratch 'cmd.txt'),'quit')
        if (!$p.WaitForExit(3000)) { Write-Warning 'The local sample uses a four-minute automatic timeout.' }
    }
}
Write-Output 'Passed all scenarios.'
