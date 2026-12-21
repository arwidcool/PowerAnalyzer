# wlink_list.ps1 - every WCH-Link the WCH driver sees: its index (the number OpenOCD's wlink_set_index and
# CH375OpenDevice use) and its USB serial. Opens nothing, so it is safe while OpenOCD runs.
# Run with 32-bit PowerShell (WCHLinkDLL.DLL is 32-bit):
#   C:/Windows/SysWOW64/WindowsPowerShell/v1.0/powershell.exe -NoProfile -ExecutionPolicy Bypass -File wlink_list.ps1
# Output: one line per link, "<index> <serial> <device path>".
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class WLN {
  [DllImport("WCHLinkDLL.DLL")] public static extern IntPtr CH375GetDeviceName(uint i);
}
'@
for ($i = 0; $i -lt 16; $i++) {
  $p = [WLN]::CH375GetDeviceName([uint32]$i)
  if ($p -eq [IntPtr]::Zero) { continue }
  $path = [Runtime.InteropServices.Marshal]::PtrToStringAnsi($p)
  if (-not $path) { continue }
  # \\?\usb#vid_1a86&pid_8010&mi_00#c&1aaa0606&0&0000#{guid} -> instance USB\VID_1A86&PID_8010&MI_00\C&1AAA0606&0&0000
  $parts = $path.TrimStart('\', '?').Split('#')
  $serial = '?'
  if ($parts.Length -ge 3) {
    $inst = ($parts[0] + '\' + $parts[1] + '\' + $parts[2]).ToUpper()
    $dev  = Get-PnpDevice -InstanceId $inst -ErrorAction SilentlyContinue
    if ($dev) {
      $id = $inst
      if ($inst -match '&MI_') { $id = (Get-PnpDeviceProperty -InstanceId $inst -KeyName 'DEVPKEY_Device_Parent').Data }
      $serial = ($id -split '\\')[-1]
    }
  }
  "$i $serial $path"
}
