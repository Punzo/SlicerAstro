# The environment of the x64 compiler of Visual Studio (vcvars64.bat) for the
# next steps of the job (GITHUB_ENV), as ilammy/msvc-dev-cmd did (no action
# on the Node.js 20 runtime): the variables that vcvars64.bat adds or changes.
$ErrorActionPreference = 'Stop'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio with the x64 compiler not found (vswhere)' }
$vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
$lines = & cmd.exe /d /c "`"$vcvars`" > nul && set"
if ($LASTEXITCODE -ne 0) { throw "$vcvars failed ($LASTEXITCODE)" }
$count = 0
foreach ($line in $lines) {
  if ($line -notmatch '^([^=]+)=(.*)$') { continue }
  $name = $Matches[1]; $value = $Matches[2]
  if ([Environment]::GetEnvironmentVariable($name) -ceq $value) { continue }
  Add-Content -Path $env:GITHUB_ENV -Encoding utf8 -Value "$name=$value"
  $count++
}
if (-not (($lines -match '^VCToolsVersion=') -and ($lines -match '^INCLUDE='))) { throw 'vcvars64.bat set no compiler' }
Write-Host "Visual Studio: $vs ($count variables)"
Write-Host ($lines -match '^VCToolsVersion=')
