# Puts syncmedia (once called Salon) in the list Moonlight shows, by adding it to Sunshine's apps. Windows asks for
# permission once, because Sunshine keeps its list where only an administrator may write.
# Sunshine restarts at the end: do not run this while something is streaming.
# Run it again to repair the entry; "-Remove" takes it out. The old list stays beside it.
param([switch]$Remove, [string]$Salon = "$env:LOCALAPPDATA\Programs\Salon", [string]$List = "$env:ProgramFiles\Sunshine\config\apps.json", [switch]$Elevated)
$ErrorActionPreference = 'Stop'
$admin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $admin -and -not $Elevated -and $List -like "$env:ProgramFiles*") {
  $more = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', "`"$PSCommandPath`"", '-Salon', "`"$Salon`"", '-Elevated')
  if ($Remove) { $more += '-Remove' }
  try { $p = Start-Process powershell -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ArgumentList $more } catch { Write-Host 'Not changed: Windows was not given permission.'; exit 1 }
  if ($p.ExitCode -eq 0) { Write-Host $(if ($Remove) { 'syncmedia is out of the list.' } else { 'Done, and Sunshine was restarted. In Moonlight, pick your PC again: syncmedia is in the list.' }) } else { Write-Host 'Not changed: something went wrong. The old list is untouched.' }
  exit $p.ExitCode
}
if (-not $Remove -and -not (Test-Path "$Salon\Salon.exe")) { Write-Host "syncmedia is not installed in $Salon"; exit 2 }
$text = [IO.File]::ReadAllText($List)
$data = $text | ConvertFrom-Json
if ($null -eq $data.apps) { Write-Host 'This is not a list Sunshine made. Not changed.'; exit 3 }
$apps = @($data.apps | Where-Object { $_.name -notin 'Salon', 'syncmedia' })
if (-not $Remove) {
  $apps += [pscustomobject]@{
    name = 'syncmedia'; cmd = "`"$Salon\Salon.exe`""; 'working-dir' = $Salon
    'image-path' = "$Salon\resources\app.asar.unpacked\build\cover.png"; 'auto-detach' = $true; 'wait-all' = $true
  }
}
$data.apps = $apps
$new = $data | ConvertTo-Json -Depth 20
if (@(($new | ConvertFrom-Json).apps).Count -ne $apps.Count) { Write-Host 'The new list did not read back. Not changed.'; exit 4 }
if (-not (Test-Path "$List.before-salon")) { [IO.File]::WriteAllText("$List.before-salon", $text) }
[IO.File]::WriteAllText("$List.new", $new, (New-Object Text.UTF8Encoding $false))
Move-Item -Force "$List.new" $List
# Sunshine up to 2026.914 reads its list only when it starts. This ends a stream that is running.
if ($List -like "$env:ProgramFiles*") { Restart-Service SunshineService -Force }
exit 0
