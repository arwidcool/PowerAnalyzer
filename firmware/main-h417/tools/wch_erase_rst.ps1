# Clear all code flash through the RST pin, as WCH-LinkUtility "Clear All Code Flash-By Pin NRST".
# Run with 32-bit PowerShell: WCHLinkDLL.DLL (installed with the WCH-Link driver) is 32-bit.
# Bytes from ch32-rs/wlink: SetSpeed 81 0c 02 <chip> 01, EraseCodeFlash ByPinRST 81 0d 02 08 <chip>.
# -Index: the link's number from ../../tools/wlink.sh (wlink_use_serial <board>). Required, never a guess.
param([Parameter(Mandatory = $true)][uint32]$Index, [byte]$Chip = 0xC6)   # 0xC6 = CH32H41X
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
function Send([byte[]]$tx, [uint32]$rxLen) {
  $n = [uint32]$tx.Length
  if (-not [WL]::CH375WriteEndP($Index, 1, $tx, [ref]$n)) { throw "write failed" }
  $rx = New-Object byte[] 64; $m = $rxLen
  if (-not [WL]::CH375ReadEndP($Index, 1, $rx, [ref]$m)) { throw "read failed" }
  $hex = ($rx[0..([int]$m - 1)] | ForEach-Object { $_.ToString('x2') }) -join ' '
  "  tx " + (($tx | ForEach-Object { $_.ToString('x2') }) -join ' ') + "  rx " + $hex
}
if ([WL]::CH375OpenDevice($Index) -eq [IntPtr](-1)) { throw "WCH-Link open failed (OpenOCD running?)" }
[void][WL]::CH375SetTimeout($Index, 5000, 5000)
try {
  "probe info:";   Send ([byte[]](0x81,0x0d,0x01,0x01)) 7
  "set chip:";     Send ([byte[]](0x81,0x0c,0x02,$Chip,0x01)) 4
  "erase by RST:"; Send ([byte[]](0x81,0x0d,0x02,0x08,$Chip)) 4
} finally { [WL]::CH375CloseDevice($Index) }
"done"
