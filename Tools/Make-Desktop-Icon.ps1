# Puts a "Heroes vs Villains" icon on the desktop that opens straight into the game, without the editor.
# Run it from anywhere: powershell -ExecutionPolicy Bypass -File Tools\Make-Desktop-Icon.ps1 -Engine "C:\path\to\UE_5.9"
param([Parameter(Mandatory = $true)][string]$Engine)

$Project = (Resolve-Path (Join-Path $PSScriptRoot "..\RumbleBorough.uproject")).Path
$Icon = (Resolve-Path (Join-Path $PSScriptRoot "..\Art\Icon\HeroesVsVillains.ico")).Path
$Editor = Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor.exe"
if (-not (Test-Path $Editor)) { throw "Unreal Engine was not found at $Engine" }

# The desktop may live in OneDrive, so ask Windows where it is.
$Path = Join-Path ([Environment]::GetFolderPath("Desktop")) "Heroes vs Villains.lnk"
$Link = (New-Object -ComObject WScript.Shell).CreateShortcut($Path)
$Link.TargetPath = $Editor
$Link.Arguments = "`"$Project`" -game -windowed -ResX=1600 -ResY=900"
$Link.WorkingDirectory = Split-Path $Project
$Link.IconLocation = "$Icon,0"
$Link.Description = "Play Heroes vs Villains"
$Link.Save()
Write-Output "Made $Path"
