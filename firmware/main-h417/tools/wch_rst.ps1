# Pulse the board's RST pin from the WCH-LinkE (works on a frozen chip that OpenOCD cannot attach to).
# Run with 32-bit PowerShell (WCHLinkDLL.DLL is 32-bit). Bytes from WCH OpenOCD wlink_rstout: 81 0d 01 13 (low), 15 (release).
# -Count N pulses, -PeriodS seconds apart (default one pulse).
# -Index: the link's number from ../../tools/wlink.sh (wlink_use h417). Required, never a guess.
param([Parameter(Mandatory = $true)][uint32]$Index, [int]$Count = 1, [double]$PeriodS = 5)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class WL {
  [DllImport("WCHLinkDLL.DLL")] public static extern IntPtr CH375OpenDevice(uint i);
  [DllImport("WCHLinkDLL.DLL")] public static extern void CH375CloseDevice(uint i);
  [DllImport("WCHLinkDLL.DLL")] public static extern bool CH375SetTimeout(uint i, uint w, uint r);
  [DllImport("WCHLinkDLL.DLL")] public static extern bool CH375WriteEndP(uint i, uint pipe, byte[] b, ref uint len);
  [DllImport("WCHLinkDLL.DLL")] public static extern bool CH375ReadEndP(uint i, uint pipe, byte[] b, ref uint len);
}
'@
function Send([byte[]]$tx) {
  $n = [uint32]$tx.Length
  if (-not [WL]::CH375WriteEndP($Index, 1, $tx, [ref]$n)) { throw "write failed" }
  $rx = New-Object byte[] 64; $m = [uint32]4
  [void][WL]::CH375ReadEndP($Index, 1, $rx, [ref]$m)
}
if ([WL]::CH375OpenDevice($Index) -eq [IntPtr](-1)) { throw "WCH-Link open failed (OpenOCD running?)" }
[void][WL]::CH375SetTimeout($Index, 2000, 2000)
try {
  for ($i = 1; $i -le $Count; $i++) {
    Send ([byte[]](0x81,0x0d,0x01,0x13)); Start-Sleep -Milliseconds 20
    Send ([byte[]](0x81,0x0d,0x01,0x15))
    "reset $i/$Count $(Get-Date -Format HH:mm:ss.fff)"
    if ($i -lt $Count) { Start-Sleep -Milliseconds ([int]($PeriodS * 1000)) }
  }
} finally { [WL]::CH375CloseDevice($Index) }
