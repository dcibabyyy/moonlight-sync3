# Puts an app of your own in Stremio's place on syncmedia's home screen. Steam and YouTube stay.
#   .\tools\use-app.ps1 -Name Kodi -Path "C:\Program Files\Kodi\kodi.exe" -NoF11
#   .\tools\use-app.ps1 -Stremio          back to Stremio
# -Process  the program its window belongs to, when that is not the .exe itself (a shortcut, a launcher)
# -Icon     a .png or .jpg for the tile; without it, the program's own icon, which is copied
# -NoF11    the app fills the screen by itself, or has no F11
param([string]$Name, [string]$Path, [string]$Process, [string]$Icon, [switch]$NoF11, [switch]$Stremio, [string]$Data = "$env:APPDATA\Salon")
$ErrorActionPreference = 'Stop'
if (-not $Stremio -and (-not $Name -or -not $Path)) { Write-Host 'Give -Name and -Path, or -Stremio.'; exit 1 }
foreach ($file in $Path, $Icon) { if ($file -and -not (Test-Path -LiteralPath $file -PathType Leaf)) { Write-Host "Not found: $file"; exit 2 } }
if ($Path -and [IO.Path]::GetExtension($Path) -notin '.exe', '.lnk') { Write-Host '-Path must be an .exe or a shortcut (.lnk).'; exit 2 }
if ($Path -like '*.lnk' -and -not $Process) { Write-Host 'A shortcut needs -Process too: the name of the .exe whose window opens.'; exit 2 }
# syncmedia writes this file when it closes, and would undo the change.
if ($Data -eq "$env:APPDATA\Salon" -and (Get-Process Salon -ErrorAction SilentlyContinue)) { Write-Host 'Close syncmedia first (its settings, Close syncmedia), then run this again.'; exit 3 }
$file = Join-Path $Data 'settings.json'
$settings = if (Test-Path -LiteralPath $file) { [IO.File]::ReadAllText($file) | ConvertFrom-Json } else { New-Object PSObject }
$app = $null
if (-not $Stremio) {
  $app = [ordered]@{ name = $Name; path = (Resolve-Path -LiteralPath $Path).ProviderPath }
  if ($Process) { $app.process = $(if ($Process -like '*.exe') { $Process } else { "$Process.exe" }) }
  if ($Icon) { $app.icon = (Resolve-Path -LiteralPath $Icon).ProviderPath }
  elseif ($Path -like '*.exe') {
    # The program's icon at 256 pixels: what Windows hands out by itself is too small for the tile.
    try {
      Add-Type -AssemblyName System.Drawing
      Add-Type -Namespace Win -Name Icons -MemberDefinition '[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint PrivateExtractIcons(string file, int index, int w, int h, IntPtr[] icons, uint[] ids, uint count, uint flags);'
      $found = New-Object IntPtr[] 1
      if ([Win.Icons]::PrivateExtractIcons($app.path, 0, 256, 256, $found, (New-Object uint32[] 1), 1, 0) -eq 1 -and $found[0] -ne [IntPtr]::Zero) {
        New-Item -ItemType Directory -Force $Data | Out-Null
        $picture = Join-Path $Data 'app-icon.png'
        [Drawing.Icon]::FromHandle($found[0]).ToBitmap().Save($picture, [Drawing.Imaging.ImageFormat]::Png)
        $app.icon = $picture
      }
    } catch { Write-Host 'Its icon could not be read: give one with -Icon.' }
  }
  if ($NoF11) { $app.fullscreen = $false }
}
$settings | Add-Member -NotePropertyName app -NotePropertyValue $app -Force
New-Item -ItemType Directory -Force $Data | Out-Null
[IO.File]::WriteAllText("$file.new", ($settings | ConvertTo-Json -Depth 20), (New-Object Text.UTF8Encoding $false))
Move-Item -Force -LiteralPath "$file.new" $file
Write-Host $(if ($Stremio) { 'The first tile is Stremio again.' } else { "The first tile is now $Name. Open syncmedia to see it." })
