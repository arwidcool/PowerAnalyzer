# Shared firmware tools

| File | What |
|---|---|
| `wlink.sh`, `wlink_list.ps1` | Pick a WCH-LinkE programmer by board |
| `wlink_serials.txt` | USB serial of each board's programmer. Put your own here |
| `wlink_shim/` | Lets OpenOCD use a programmer other than the first. Run `build.bat` |
| `version_gate.py` | Refuses a new firmware with a version already used |
