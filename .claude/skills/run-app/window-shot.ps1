<#
  Captures the screen area of the main window of a running process: what the
  user sees there, the popups of the system included (native context menu,
  file dialogs), which APP_SHOT cannot capture (it reads Raven's own frame).
  Only the window's rectangle is read, never the rest of the desktop.

  usage: powershell -NoProfile -File window-shot.ps1 -Process raven_app -Out C:\temp\menu.png [-Margin 40]
  writes [ai_gen_ed]-<name of -Out> and prints its path.
#>
param(
	[Parameter(Mandatory = $true)][string]$Process,
	[Parameter(Mandatory = $true)][string]$Out,
	[int]$Margin = 0
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class ShotNative {
	[StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
	[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
	[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out RECT rect);
}
'@
[ShotNative]::SetProcessDPIAware() | Out-Null

$target = Get-Process -Name $Process -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $target) { throw "no window for process '$Process'" }
$rect = New-Object ShotNative+RECT
[ShotNative]::GetWindowRect($target.MainWindowHandle, [ref]$rect) | Out-Null
$left = $rect.Left - $Margin; $top = $rect.Top - $Margin
$width = ($rect.Right - $rect.Left) + 2 * $Margin; $height = ($rect.Bottom - $rect.Top) + 2 * $Margin

$bitmap = New-Object System.Drawing.Bitmap $width, $height
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.CopyFromScreen($left, $top, 0, 0, $bitmap.Size)
$folder = Split-Path -Parent $Out
if (-not $folder) { $folder = '.' }
$path = Join-Path $folder ('[ai_gen_ed]-' + (Split-Path -Leaf $Out))
$bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
$graphics.Dispose(); $bitmap.Dispose()
Write-Output $path
