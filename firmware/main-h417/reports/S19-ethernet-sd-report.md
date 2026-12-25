# S19: Ethernet and SD card clips (12-16)

Written, both cores build, PC tests PASS. **Flashed 12-17, Ethernet works on the bench (RESULTS.md S16-S19).** Everything marked [HW] needs the board.

## Ethernet

Built-in 100 Mbit PHY, our own stack (`src/net`), zero waits, frames by DMA (`src/board/Eth`).

| Port | What | From the PC |
|---|---|---|
| 4880 | SCPI over HiSLIP, 2 sessions | `TCPIP::<address>::hislip0::INSTR` |
| 5025 | SCPI over a plain socket, 3 clients | `TCPIP::<address>::5025::SOCKET` |
| 5026 | sample stream, same frames as USB | `tools/eth_test.py stream` |
| 5024 | console | `tools/eth_test.py cmd` |

Address: DHCP, or link-local when plugged straight into a PC. Fixed: `eth ip <address> [mask]`. Name:
`poweranalyzer-xxxx.local`. The ports have no password, as on other lab instruments: use a trusted network.

Main SCPI commands: `*IDN?`, `*RST`, `VOLT`, `CURR`, `VOLT:PROT`, `OUTP`, `OUTP:DISC`, `SENS:CURR:RANG`, `SENS:CURR:ZERO` (12-21: output off zeroes every range, on sets the shown current to 0; `ZERO?` 1 runs, 0 done, 2,"why" stopped), `SENS:APER`,
`MEAS:VOLT?`, `MEAS:CURR?`, `MEAS:POW?`, `MEAS?`, `SYST:RSEN`, `SYST:FAUL?`, `SYST:ERR?`, `ACQ`. Full list:
`src/net/Scpi.cpp`.

| Check on the PC (real Linux TCP and PyVISA against the same source) | Result |
|---|---|
| SCPI, HiSLIP, console, DHCP, name lookup, ping | PASS |
| one query | 0.2 ms raw, 0.4 ms HiSLIP, without the cable and the MAC |
| stream at 800 kSPS | 2.43 MB/s, 0 lost |
| 1 % and 5 % packet loss, 30,000 broken frames | PASS |
| `tools/eth_test.py` find, scpi, cmd, stream | PASS |

Run: `test/net/run.sh` in WSL.

## Pictures and clips from the SD card

`lcd play NAME` repeats, `lcd play NAME once` stops on the last picture, `lcd screen home` ends it, `lcd` shows fps, late
and torn frames and the SD clock. Make a file with `python tools/lcd_clip.py make DEMO.PAV video.mp4` (video, picture or a
folder of pictures) and copy it to the card root.

Full screen, 480 x 320, 16-bit colour: 307,200 bytes a frame, 9.2 MB/s at 30 fps. SD to RAM to panel, both by DMA.
The card runs at 50 MHz when it can, else 25 MHz. 4 GB file limit = 7.7 minutes at 30 fps.

| Timed model, real player code (`test/play_test.cpp`) | Result |
|---|---|
| card at 50 and 25 MHz, panel at 60 Hz, 34 Hz and no TE, file in 1 and 40 pieces | 30.00 fps, 0 late, 0 torn, 0 wrong bytes |
| card pauses 15 ms twice a second | 28.5 fps, not torn |
| card pauses 150 ms | short hold, then goes on |
| read errors, card gone, wrong, cut or scattered file | message, back to the home screen |

The card's waiting times in the model are assumptions [I]: a slow card can drop below 30 fps.

## Bench checks, in order

1. `BOOT  PASS` with the new `eth` rung.
2. Cable in: `eth` shows link 100 and an address. `tools/eth_test.py find`, then `scpi "*IDN?" "MEAS?"`.
3. `tools/eth_test.py stream 60 --acq`: 0 lost. Pull the cable and put it back: it recovers.
4. NI or Keysight VISA: open the HiSLIP address, `*IDN?`.
5. Output by SCPI with a meter on it: `VOLT 1`, `CURR 0.02`, `OUTP ON`, `MEAS:VOLT?`, `OUTP OFF`.
6. Panel and card in: `lcd play DEMO`, `lcd` shows about 30.00 fps, 0 torn, SD 50 MHz.

Not verified [HW]: PHY link, MAC checksums (`CFG_ETH_HW_CSUM` 0 turns them off), DMA from DTCM, SD timing at 50 MHz.
