# Runs the engine's browser-login conformance suite (tests/browserlogin/blsuite.c) on the
# test build of WhttBrowserLogin.dll. Needs Visual Studio and Python on PATH.
param(
  [Parameter(Mandatory = $true)][string]$Dll,
  [Parameter(Mandatory = $true)][string]$Engine,
  [Parameter(Mandatory = $true)][string]$Work,
  [switch]$AbsentLeg,
  [int]$TimeoutSeconds = 1500
)
$ErrorActionPreference = 'Stop'

$suite = Join-Path $Engine 'tests\browserlogin'
$Dll = (Resolve-Path $Dll).Path
New-Item -ItemType Directory -Force -Path $Work | Out-Null
$Work = (Resolve-Path $Work).Path
$exe = Join-Path $Work 'blsuite.exe'

if (-not (Test-Path $exe)) {
  $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
  $vs = & $vswhere -latest -products * -property installationPath
  if (-not $vs) { throw 'vswhere found no Visual Studio installation' }
  $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
  $cl = "cl /nologo /W3 /O2 /I`"$Engine\src`" /I`"$suite`" /Fo`"$Work\\`" /Fe`"$exe`" " +
        "`"$suite\blsuite.c`" `"$suite\blsuite_main.c`" user32.lib ws2_32.lib"
  cmd /c "call `"$vcvars`" >nul && $cl"
  if ($LASTEXITCODE -ne 0) { throw "blsuite did not compile ($LASTEXITCODE)" }
}

$leg = if ($AbsentLeg) { 'absent' } else { 'main' }
$scratch = Join-Path $Work "scratch-$leg"
Remove-Item -Recurse -Force $scratch -ErrorAction SilentlyContinue
# The DLL takes its profile root from CSIDL_LOCAL_APPDATA, which follows USERPROFILE.
foreach ($d in 'home', 'home\AppData\Local', 'home\AppData\Roaming', 'tmp') {
  New-Item -ItemType Directory -Force -Path (Join-Path $scratch $d) | Out-Null
}
$ready = Join-Path $Work "ready-$leg.json"
Remove-Item -Force $ready -ErrorAction SilentlyContinue

$server = Start-Process -PassThru -NoNewWindow -FilePath python `
  -ArgumentList @("`"$suite\blserver.py`"", '--ready-file', "`"$ready`"") `
  -RedirectStandardOutput (Join-Path $Work "server-$leg.out") `
  -RedirectStandardError (Join-Path $Work "server-$leg.err")
try {
  for ($i = 0; $i -lt 300 -and -not (Test-Path $ready); $i++) { Start-Sleep -Milliseconds 100 }
  if (-not (Test-Path $ready)) { throw 'blserver.py never wrote its ready file' }

  # Test mode pins the server's certificate rather than trusting it.
  $spki = (Get-Content $ready -Raw | ConvertFrom-Json).spki_sha256
  $env:WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS = "--ignore-certificate-errors-spki-list=$spki"
  $home_ = Join-Path $scratch 'home'
  $tmp = Join-Path $scratch 'tmp'
  $env:HOME = $home_
  $env:USERPROFILE = $home_
  $env:LOCALAPPDATA = Join-Path $home_ 'AppData\Local'
  $env:APPDATA = Join-Path $home_ 'AppData\Roaming'
  $env:TMP = $tmp
  $env:TEMP = $tmp
  $env:TMPDIR = $tmp

  $args_ = @('--ready', "`"$ready`"", '--scratch', "`"$scratch`"", '--backend', "`"$Dll`"",
             '--engine', 'webview2')
  if ($AbsentLeg) { $args_ += '--absent-leg' }
  $log = Join-Path $Work "blsuite-$leg.log"
  $run = Start-Process -PassThru -NoNewWindow -FilePath $exe -ArgumentList $args_ `
    -WorkingDirectory $scratch -RedirectStandardOutput $log `
    -RedirectStandardError (Join-Path $Work "blsuite-$leg.err")
  $null = $run.Handle  # without it, ExitCode reads empty after the wait
  $start = Get-Date
  # Which browser folders stay alive, sampled while the suite runs.
  $seen = @{}
  $done = $false
  while (-not $done -and ((Get-Date) - $start).TotalSeconds -lt $TimeoutSeconds) {
    $done = $run.WaitForExit(5000)
    $dirs = Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" |
      ForEach-Object { if ($_.CommandLine -match '--user-data-dir="?([^"]+?)"?( --|$)') { $Matches[1] } } |
      Sort-Object -Unique
    $now = [int]((Get-Date) - $start).TotalSeconds
    $key = ($dirs -join ' | ')
    if (-not $seen.ContainsKey('last') -or $seen['last'] -ne $key) {
      Write-Host "[$now s] browsers: $key"
      $seen['last'] = $key
    }
  }
  $elapsed = [int]((Get-Date) - $start).TotalSeconds
  if (-not $done) {
    Stop-Process -Id $run.Id -Force -ErrorAction SilentlyContinue
    $run.WaitForExit()
  }
  Get-Content $log, (Join-Path $Work "blsuite-$leg.err") -ErrorAction SilentlyContinue
  if (-not $done) { throw "blsuite ($leg) hung: killed after $TimeoutSeconds s" }
  Write-Host "blsuite ($leg) exited $($run.ExitCode) after $elapsed s"
  if ($run.ExitCode -ne 0) { throw "blsuite ($leg) failed with $($run.ExitCode)" }
} finally {
  Stop-Process -Id $server.Id -Force -ErrorAction SilentlyContinue
}
