@echo off
rem host_tests.bat - the host tests of the firmware's portable code, MSVC. Run from firmware/main-h417.
rem   pinset_test   shared/PinSet.h = the SDK's pin setup, every pin, mode, speed and function
rem   fixmath_test  every 32-bit conversion = the 64-bit expression it replaced
rem   copy_test     memcpy by words (fastcopy.h) and the short way for plain samples (board/SamplePairs.h) = the plain ones
rem   order_test    which frames read OUT+: rates, gaps, over the ring end, a range change, a single read, a restart, 2^32 (board/SlotOrder.h)
rem   fat32_test    FONTS.BIN through v3f/Fat32 and display/FontPack on FAT32 images
rem   fmt_test      system/Fmt = C snprintf for every form the firmware uses
rem   watch_test    the watchdog: held loop, dead interrupt, readings gone, at every LSI speed, and the reset flags (board/WatchLogic.h)
rem   protect_test  F21 short guard and supply-drop logic, limit events
rem   keep_test     saved settings of the firmware before survive, factory reset, fault log
rem   ramp_test     setpoint ramp, shaping and short guard on a model of the output (S10.7, S11)
rem                 for the board as built (CFG_HW_NOISE_FIX=0) and with HW-26 (1, the default)
rem   softrange_test software auto-range, the way down: time, no bouncing, one range at a time
rem   fastgate_test the real board/RangeCmp with the old and the new gate resistors, and the wrong ones set (board/FastRange.h)
rem   lowlift_test  the wave on the set voltage at the change to LOW (board/LowLift.h)
rem   ccmode_test   CC mode while battery or sequence moves the set voltage (board/CcMark.h, CcTrim.h)
rem   ccdamp_test   CC mode: the term against the swing on a load that holds its voltage (board/CcDamp.h)
rem   softdiv_test division and strtoul without the divide instruction (V5F) = the PC's own
rem   panel_crc_test the panel loader's CRC32 (include/panel_crc.h) = the panel build's own
rem   trip_test     F20 which sample the trip DMA copies first, every count of the stream
rem   slotstart_test a DAC write and a range change of our own never meet, start by TIM4 (board/SlotLogic.h)
rem   frameturn_test DAC writes and Ethernet frames take turns, on a model of the frame DMA (board/FrameTurn.h)
rem   slotbus_test  what a DAC write in the slot does when DMA1 is held up at its RAM, on a model
rem   slot_test     a DAC write between two samples: no sample is read before its place is known (board/SlotLogic.h)
rem   rxring_test   network frames over several receive buffers (net/RxRing.h), commands take turns (net/CmdTurn.h)
rem   cal_test      S14 calibration arithmetic (board/CalMath.h)
rem   curcal_test   Calibrate current gives back what was set before it: no limit set stays no limit set
rem   panellink_test   new front panel firmware is kept after 10 s without a restart, not before
rem   fwpics_test   'fw pic' writes no flash while the output is on, something is saved or an update is stored
rem   acqirq_test   a range change between the end of a blank and its interrupt gets its whole blank
rem   calguide_test the guided calibration on the real board/Cal.cpp: the user's voltage and limit are back at its end
rem   calmeter_test the guided calibration with a meter on a unit with known errors: error before and after, every way out, every wrong value
rem   calcut_test   power lost or a write that fails while the seven records of the calibration are saved: the old one or the new one, never a mix
rem   creep_test    the capacitor's creep model in integers = in double (board/CreepLogic.h)
rem   overrange_test a fixed range over its end: which amplifier is read (board/OverRange.h)
rem   movewait_test when a move that starts in LOW takes MID (board/MoveWait.h)
rem   zeroline_test the level and slope fit of the start-up zero sweep (board/ZeroLine.h)
rem   disturb_test  the disturbed state of the board found, steps and moving loads not (board/DisturbLogic.h). On raw records:
rem                 test\disturbraw.cpp
rem   window_test   the front panel's 100 ms readings: the real CapModel.cpp on made-up samples, against MEAS
rem   capread_test  a reading is its own raw samples less the capacitor: no lag, no hold (board/CapRead.h)
rem   streamcorr_test the correction beside the raw codes in a stream frame (board/StreamCorr.h)
rem   logictap_test the logic lines beside the samples: every byte its own frame's, or none (board/LogicTap.h)
rem   digio_test    clocks, receive queue and I2C steps of the logic port against a model of the chip (board/DigMath.h)
rem   driftfit_test the set voltage's correction carried to the next voltage (board/DriftFit.h)
rem   volttrim_test the fast ADC's drift against the slow one, for MEAS, panel and stream (board/VoltTrim.h)
rem   gfx_test      display/Gfx blend without a divide, band canvas = frame buffer
rem   play_test     SD clips: card to panel at 30 fps on a timed model (v3f/Play)
rem   frame_test    display/Frame on a timed bus and panel scan: no refresh shows half a write, frames a second of the screens
rem   panel_test    front panel screens (display/PanelScreen) with a pretend main core: numbers, key flow, a partial redraw
rem                 = a full one, random keys. panel_test FONTS.BIN shots DIR writes the 25 screens as PNG
rem   knob_test     the same screens by the knob alone: everything reached, changed and left, the output rules, 200,000 random inputs
rem   carry_test    what the ADC input keeps of the channel before, taken off (board/ChannelCarry.h)
rem   port_test     the real board/Logic.cpp and board/DigIo.cpp on the chip header: pulses on D0 to D7, the trigger port
rem   rtc_test      the clock between two answers of the panel, over 49.7 days (board/RtcRun.h)
rem   httpfile_test a file of the web app that changes while it goes out, the real net/Http.cpp
rem   wsstall_test  a page whose WebSocket never opens lets the next one in, the real net/Http.cpp
rem   hislip_end_test a command that ends with an empty message runs, the real net/Hislip.cpp
rem   cardtail_test the end of the card: files and the sample stream never share a cluster, full cards of 4 to 128 MB
rem   panelloss_test the front panel's update with one frame lost or damaged, each kind in turn (board/PanelLink)
rem   uartread_test bytes of the logic port's UART asked for several times in one line: none is lost (net/ScpiDig)
rem   webtwo_test   two pages and one update: a refused request is told so (net/Http, net/WebUpdate)
rem   sensepulse_test remote sense and a pulsed load: the output never goes far over what the wires need (board/Sense)
rem   rst_trig_test *RST: a pulse on the trigger port and a running current calibration do nothing after it (board/ScpiBoard)
rem   shothold_test a screenshot the display core answers late does not freeze the display (v5f/DisplayLink)
rem   scpicut_test  an answer longer than one line holds leaves an error behind, the real net/Scpi.cpp
rem   guidekeep_test the set voltage kept for the next start while a guided calibration has the output (v5f/PanelUi)
rem   guidekeep2_test the limit mode and remote sense kept for the next start while the guided calibration has set its own
rem   isetkeep_test the learned correction of the current limit belongs to its limit (board/Setpoints, CcTrim.h)
rem   outseq_race_test a new set voltage while the output starts with "charge first": what the device gets as the relay closes (board/OutputSeq)
rem   sense_quick_test remote sense on, output on, new voltage: how soon the device has its voltage, never far over (board/Sense, TapEnd)
rem   clock_test    every HCLK-derived constant and its limit, at 100 and at 200 MHz (PA_HCLK_200)
rem   webguard_test HTTP request line or command line, on the raw command ports (net/WebGuard)
rem   web_test      web server: SHA-1/256, base64, HTTP and WebSocket parser, FatW on FAT32 images, the app
rem                 update with a power cut at every block write (net/Http, net/WebUpdate, v3f/FatW)
rem   sdwrite_test  uploads through v3f/SdIo and FatW: write-behind, power cuts, card errors, a clip, a time model
rem   sdio_test     when a card counts as new for the web server: once per card, not per transfer (v3f/SdIo)
rem   sdgone_test   the SD card taken out, put back, swapped, or one bad answer, at every step (v3f/SdCard)
rem   spillfile_test a file or a clip asked for while the stream waits on the card: neither holds the other up (v3f/SdFile, SdSpill)
rem   sdcard_test   SD block writes on a model of the controller: every block sent is the right buffer (v3f/SdCard)
rem   battcard_test BATT.TXT off a model card as V3F reads it: no card, no file, damaged, the panel file beside it
rem   batt_test     battery emulation: charge counting, and the resistance loop on a model of the output, every load
rem   seq_test      sequence run: every step, tick by tick
rem   limit_test    at the current limit: hold, fold back, turn off, on a model of the output with and without Q13 (board/LimitLogic.h)
rem   pd_test       USB-C PD sink (board/PdPolicy) against 82 kinds of chargers, lost messages, an hour of PPS
rem   pdrx_test     USB-C PD receiver in software (board/PdSoftRx) on made-up waveforms
rem   overcurr_test the over-current trip on the real board/Protect.cpp: our own capacitor is no load, a device is
rem   mode_test     the real board/SourceMode and board/OutputSeq on a modelled board: protections, output off, ceilings
setlocal
set VS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
set OUT=D:\pio-build\ag-cap2-ht-all
if not exist %OUT% mkdir %OUT%
set CF=/nologo /std:c++17 /EHsc /W4 /utf-8 /wd4819 /D_CRT_SECURE_NO_WARNINGS /I include /I src /Fo"%OUT%\\"
cl %CF% test\pinset_test.cpp /Fe:%OUT%\pinset_test.exe || exit /b 1
%OUT%\pinset_test.exe || exit /b 1
cl %CF% test\fixmath_test.cpp /Fe:%OUT%\fixmath_test.exe || exit /b 1
cl %CF% /O2 test\copy_test.cpp /Fe:%OUT%\copy_test.exe || exit /b 1
%OUT%\copy_test.exe || exit /b 1
cl %CF% /O2 test\order_test.cpp /Fe:%OUT%\order_test.exe || exit /b 1
%OUT%\order_test.exe || exit /b 1
cl %CF% test\fat32_test.cpp src\v3f\Fat32.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\fat32_test.exe || exit /b 1
cl %CF% test\fmt_test.cpp src\system\Fmt.cpp /Fe:%OUT%\fmt_test.exe || exit /b 1
cl %CF% /DPA_FMT_FOLDED test\fmt_test.cpp src\system\Fmt.cpp /Fe:%OUT%\fmt_fold_test.exe || exit /b 1
cl %CF% test\protect_test.cpp /Fe:%OUT%\protect_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /W1 /O2 test\selftest_test.cpp src\system\Fmt.cpp /Fe:%OUT%\selftest_test.exe || exit /b 1
%OUT%\selftest_test.exe || exit /b 1
cl %CF% /DCFG_HW_NOISE_FIX=0 test\ramp_test.cpp /Fe:%OUT%\ramp_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calguide_test.cpp src\board\OutputSeq.cpp /Fe:%OUT%\calguide_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calmeter_test.cpp src\board\OutputSeq.cpp src\board\CalGuide.cpp src\board\CurCal.cpp /Fe:%OUT%\calmeter_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\calcut_test.cpp src\board\Store.cpp src\board\OutputSeq.cpp src\board\CalGuide.cpp src\board\CurCal.cpp /Fe:%OUT%\calcut_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\curcal_test.cpp src\board\OutputSeq.cpp /Fe:%OUT%\curcal_test.exe || exit /b 1
%OUT%\curcal_test.exe || exit /b 1
%OUT%\calguide_test.exe || exit /b 1
%OUT%\calmeter_test.exe || exit /b 1
%OUT%\calcut_test.exe || exit /b 1
cl %CF% test\softrange_test.cpp /Fe:%OUT%\softrange_test.exe || exit /b 1
%OUT%\softrange_test.exe || exit /b 1
cl /wd4005 /wd4068 /I test\stub\range /I test\stub /FI gnu.h %CF% /W1 /O2 test\fastgate_test.cpp /Fe:%OUT%\fastgate_test.exe || exit /b 1
%OUT%\fastgate_test.exe || exit /b 1
%OUT%\fastgate_test.exe points || exit /b 1
cl %CF% /O2 test\lowlift_test.cpp /Fe:%OUT%\lowlift_test.exe || exit /b 1
%OUT%\lowlift_test.exe || exit /b 1
cl %CF% /O2 test\ccdamp_test.cpp /Fe:%OUT%\ccdamp_test.exe || exit /b 1
%OUT%\ccdamp_test.exe || exit /b 1
cl %CF% /O2 test\ccmode_test.cpp /Fe:%OUT%\ccmode_test.exe || exit /b 1
%OUT%\ccmode_test.exe || exit /b 1
cl %CF% /O2 test\softdiv_test.cpp /Fe:%OUT%\softdiv_test.exe || exit /b 1
%OUT%\softdiv_test.exe || exit /b 1
cl %CF% test\panel_crc_test.cpp /Fe:%OUT%\panel_crc_test.exe || exit /b 1
%OUT%\panel_crc_test.exe || exit /b 1
cl %CF% test\trip_test.cpp /Fe:%OUT%\trip_test.exe || exit /b 1
%OUT%\trip_test.exe || exit /b 1
cl %CF% test\cal_test.cpp /Fe:%OUT%\cal_test.exe || exit /b 1
cl %CF% /I src\display test\gfx_test.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\gfx_test.exe || exit /b 1
%OUT%\fixmath_test.exe || exit /b 1
%OUT%\fat32_test.exe sdcard\FONTS.BIN || exit /b 1
%OUT%\fmt_test.exe || exit /b 1
%OUT%\fmt_fold_test.exe || exit /b 1
python test\fmt_pack_test.py || exit /b 1
python test\outline_test.py || exit /b 1
python test\staging_sectors_test.py || exit /b 1
%OUT%\protect_test.exe || exit /b 1
%OUT%\ramp_test.exe || exit /b 1
cl %CF% /DCFG_HW_NOISE_FIX=1 test\ramp_test.cpp /Fe:%OUT%\ramp_test_hw26.exe || exit /b 1
%OUT%\ramp_test_hw26.exe || exit /b 1
%OUT%\cal_test.exe || exit /b 1
cl %CF% /O2 test\creep_test.cpp /Fe:%OUT%\creep_test.exe || exit /b 1
cl %CF% /O2 test\zeroline_test.cpp /Fe:%OUT%\zeroline_test.exe || exit /b 1
%OUT%\zeroline_test.exe || exit /b 1
%OUT%\creep_test.exe || exit /b 1
cl %CF% /O2 test\capread_test.cpp /Fe:%OUT%\capread_test.exe || exit /b 1
%OUT%\capread_test.exe || exit /b 1
cl %CF% /O2 test\streamcorr_test.cpp /Fe:%OUT%\streamcorr_test.exe || exit /b 1
%OUT%\streamcorr_test.exe || exit /b 1
cl %CF% /O2 test\recharge_test.cpp /Fe:%OUT%\recharge_test.exe || exit /b 1
%OUT%\recharge_test.exe || exit /b 1
cl %CF% /O2 test\disturb_test.cpp /Fe:%OUT%\disturb_test.exe || exit /b 1
%OUT%\disturb_test.exe || exit /b 1
cl %CF% /O2 test\logictap_test.cpp /Fe:%OUT%\logictap_test.exe || exit /b 1
%OUT%\logictap_test.exe || exit /b 1
cl %CF% /O2 test\digio_test.cpp /Fe:%OUT%\digio_test.exe || exit /b 1
%OUT%\digio_test.exe || exit /b 1
cl %CF% /O2 test\volttrim_test.cpp /Fe:%OUT%\volttrim_test.exe || exit /b 1
cl %CF% /O2 test\leadfix_test.cpp /Fe:%OUT%\leadfix_test.exe || exit /b 1
cl %CF% /O2 test\loadfix_test.cpp /Fe:%OUT%\loadfix_test.exe || exit /b 1
%OUT%\loadfix_test.exe || exit /b 1
%OUT%\volttrim_test.exe || exit /b 1
%OUT%\leadfix_test.exe || exit /b 1
cl %CF% /O2 test\driftfit_test.cpp /Fe:%OUT%\driftfit_test.exe || exit /b 1
%OUT%\driftfit_test.exe || exit /b 1
cl /I test\stub\window /I test\stub %CF% /O2 test\window_test.cpp /Fe:%OUT%\window_test.exe || exit /b 1
%OUT%\window_test.exe || exit /b 1
cl %CF% /O2 /I src\display test\play_test.cpp src\v3f\Play.cpp src\v3f\Fat32.cpp src\display\Ili9488.cpp /Fe:%OUT%\play_test.exe || exit /b 1
%OUT%\play_test.exe || exit /b 1
cl %CF% /O2 /I src\display test\frame_test.cpp src\display\Frame.cpp src\display\Ili9488.cpp src\display\PanelScreen.cpp src\display\PanelData.cpp src\display\PanelText.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp /Fe:%OUT%\frame_test.exe || exit /b 1
%OUT%\frame_test.exe sdcard\FONTS.BIN || exit /b 1
cl %CF% /O2 test\carry_test.cpp /Fe:%OUT%\carry_test.exe || exit /b 1
%OUT%\carry_test.exe || exit /b 1
cl %CF% test\clock_test.cpp /Fe:%OUT%\clock_test.exe || exit /b 1
cl %CF% /DPA_HCLK_200=0 test\clock_test.cpp /Fe:%OUT%\clock_test_100.exe || exit /b 1
%OUT%\gfx_test.exe || exit /b 1
%OUT%\clock_test.exe || exit /b 1
%OUT%\clock_test_100.exe || exit /b 1
cl %CF% /O2 test\rtc_test.cpp /Fe:%OUT%\rtc_test.exe || exit /b 1
%OUT%\rtc_test.exe || exit /b 1
cl /I test\stub\window /I test\stub %CF% /FI gnu.h /O2 test\sensepulse_test.cpp /Fe:%OUT%\sensepulse_test.exe || exit /b 1
%OUT%\sensepulse_test.exe || exit /b 1
cl /I test\stub\window /I test\stub %CF% /FI gnu.h /O2 test\sense_quick_test.cpp /Fe:%OUT%\sense_quick_test.exe || exit /b 1
%OUT%\sense_quick_test.exe || exit /b 1
cl /I test\stub\window /I test\stub %CF% /FI gnu.h /O2 test\outseq_race_test.cpp /Fe:%OUT%\outseq_race_test.exe || exit /b 1
%OUT%\outseq_race_test.exe || exit /b 1
rem only what this way through ScpiBoard calls is there
cl /I test\stub\scpiboard /I test\stub %CF% /FI gnu.h /Od test\rst_trig_test.cpp /Fe:%OUT%\rst_trig_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
%OUT%\rst_trig_test.exe || exit /b 1
cl /I test\stub\scpiboard /I test\stub %CF% /FI gnu.h /Od test\shothold_test.cpp /Fe:%OUT%\shothold_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
%OUT%\shothold_test.exe || exit /b 1
cl /I test\stub\scpiboard /I test\stub %CF% /FI gnu.h /Od test\scpicut_test.cpp src\system\Fmt.cpp /Fe:%OUT%\scpicut_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
%OUT%\scpicut_test.exe || exit /b 1
cl /I test\stub\scpiboard /I test\stub %CF% /FI gnu.h /Od test\guidekeep_test.cpp /Fe:%OUT%\guidekeep_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
cl /I test\stub\scpiboard /I test\stub %CF% /FI gnu.h /Od test\guidekeep2_test.cpp /Fe:%OUT%\guidekeep2_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
%OUT%\guidekeep_test.exe || exit /b 1
%OUT%\guidekeep2_test.exe || exit /b 1
cl %CF% /W0 /Od /DCH32H417 /I test\stub\chip /I "%USERPROFILE%\.platformio\packages\framework-wch-noneos-sdk\Peripheral\ch32h417\inc" /I test\stub /FI gnu.h test\isetkeep_test.cpp /Fe:%OUT%\isetkeep_test.exe /link /FORCE:UNRESOLVED >%OUT%\force.txt || exit /b 1
%OUT%\isetkeep_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\webtwo_test.cpp src\net\WebUpdate.cpp src\net\HttpParse.cpp src\net\WebStore.cpp src\net\Hash.cpp src\system\Fmt.cpp /Fe:%OUT%\webtwo_test.exe || exit /b 1
%OUT%\webtwo_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\uartread_test.cpp src\system\Fmt.cpp /Fe:%OUT%\uartread_test.exe || exit /b 1
%OUT%\uartread_test.exe || exit /b 1
cl /I test\stub\panelloss /I test\stub /FI gnu.h %CF% /O2 test\panelloss_test.cpp src\system\Fmt.cpp /Fe:%OUT%\panelloss_test.exe || exit /b 1
%OUT%\panelloss_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\cardtail_test.cpp src\v3f\FatW.cpp src\v3f\Fat32.cpp /Fe:%OUT%\cardtail_test.exe || exit /b 1
%OUT%\cardtail_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\httpfile_test.cpp src\net\HttpParse.cpp src\net\WebStore.cpp src\net\Hash.cpp src\system\Fmt.cpp /Fe:%OUT%\httpfile_test.exe || exit /b 1
%OUT%\httpfile_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\wsstall_test.cpp src\net\HttpParse.cpp src\net\WebStore.cpp src\net\Hash.cpp src\system\Fmt.cpp /Fe:%OUT%\wsstall_test.exe || exit /b 1
%OUT%\wsstall_test.exe || exit /b 1
cl /I test\stub /FI gnu.h %CF% /O2 test\hislip_end_test.cpp /Fe:%OUT%\hislip_end_test.exe || exit /b 1
%OUT%\hislip_end_test.exe || exit /b 1
cl %CF% /W0 /O2 /DCH32H417 /I test\stub\chip /I "%USERPROFILE%\.platformio\packages\framework-wch-noneos-sdk\Peripheral\ch32h417\inc" /I test\stub /FI gnu.h test\port_test.cpp src\board\DigIo.cpp src\shared\Gpio_h417.cpp src\system\Fmt.cpp /Fe:%OUT%\port_test.exe || exit /b 1
cl %CF% /W0 /O2 /DCH32H417 /I test\stub\chip /I "%USERPROFILE%\.platformio\packages\framework-wch-noneos-sdk\Peripheral\ch32h417\inc" /I test\stub /FI gnu.h test\acqirq_test.cpp /Fe:%OUT%\acqirq_test.exe || exit /b 1
cl %CF% /W0 /O2 /DCH32H417 /I test\stub\chip /I "%USERPROFILE%\.platformio\packages\framework-wch-noneos-sdk\Peripheral\ch32h417\inc" /I test\stub /FI gnu.h test\panellink_test.cpp /Fe:%OUT%\panellink_test.exe || exit /b 1
%OUT%\panellink_test.exe || exit /b 1
%OUT%\acqirq_test.exe || exit /b 1
cl %CF% /W0 /O2 /DCH32H417 /I test\stub\chip /I "%USERPROFILE%\.platformio\packages\framework-wch-noneos-sdk\Peripheral\ch32h417\inc" /I test\stub /FI gnu.h test\fwpics_test.cpp /Fe:%OUT%\fwpics_test.exe || exit /b 1
%OUT%\fwpics_test.exe || exit /b 1
%OUT%\port_test.exe || exit /b 1
cl %CF% /O2 test\web_test.cpp src\net\Hash.cpp src\net\WebStore.cpp src\net\WebUpdate.cpp src\net\CardOps.cpp src\net\FwUpdate.cpp src\net\HttpParse.cpp src\v3f\FatW.cpp src\v3f\Fat32.cpp src\system\Fmt.cpp /Fe:%OUT%\web_test.exe || exit /b 1
cl %CF% /O2 /I pc /I src\display test\updscreen_test.cpp src\display\UpdateScreen.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\updscreen_test.exe || exit /b 1
%OUT%\updscreen_test.exe sdcard\FONTS.BIN %OUT% || exit /b 1
cl %CF% /O2 test\fwupdate_test.cpp src\net\FwUpdate.cpp src\net\Hash.cpp src\net\WebStore.cpp src\system\Fmt.cpp /Fe:%OUT%\fwupdate_test.exe || exit /b 1
rem fwupdate_test needs a real update file: tools\loader_test.sh makes one and runs it
%OUT%\web_test.exe || exit /b 1
cl %CF% /O2 test\webguard_test.cpp /Fe:%OUT%\webguard_test.exe || exit /b 1
%OUT%\webguard_test.exe || exit /b 1
cl /I test\stub\sdio %CF% test\sdio_test.cpp /Fe:%OUT%\sdio_test.exe || exit /b 1
%OUT%\sdio_test.exe || exit /b 1
cl /I test\stub\sdio %CF% /O2 test\sdwrite_test.cpp src\net\Hash.cpp src\net\WebStore.cpp src\net\WebUpdate.cpp src\net\FwUpdate.cpp src\net\HttpParse.cpp src\v3f\FatW.cpp src\v3f\Fat32.cpp src\system\Fmt.cpp /Fe:%OUT%\sdwrite_test.exe || exit /b 1
%OUT%\sdwrite_test.exe || exit /b 1
cl /I test\stub\sdmmc %CF% test\sdcard_test.cpp /Fe:%OUT%\sdcard_test.exe || exit /b 1
%OUT%\sdcard_test.exe || exit /b 1
cl /I test\stub\sdmmc %CF% test\sdgone_test.cpp /Fe:%OUT%\sdgone_test.exe || exit /b 1
%OUT%\sdgone_test.exe || exit /b 1
cl /I test\stub\spill /DCH32H417 /DCore_V3F %CF% test\spillfile_test.cpp src\v3f\SdFile.cpp /Fe:%OUT%\spillfile_test.exe || exit /b 1
%OUT%\spillfile_test.exe || exit /b 1
cl /I test\stub\battcard %CF% test\battcard_test.cpp /Fe:%OUT%\battcard_test.exe || exit /b 1
%OUT%\battcard_test.exe || exit /b 1
cl %CF% /O2 /I src\display test\panel_test.cpp src\display\PanelScreen.cpp src\display\PanelData.cpp src\display\PanelText.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\panel_test.exe || exit /b 1
%OUT%\panel_test.exe sdcard\FONTS.BIN || exit /b 1
cl %CF% /O2 /I src\display test\knob_test.cpp src\display\PanelScreen.cpp src\display\PanelData.cpp src\display\PanelText.cpp src\display\Home.cpp src\display\Gfx.cpp src\display\FontPack.cpp src\display\Shot.cpp pc\png_write.cpp /Fe:%OUT%\knob_test.exe || exit /b 1
%OUT%\knob_test.exe sdcard\FONTS.BIN || exit /b 1
cl %CF% /O2 test\batt_test.cpp /Fe:%OUT%\batt_test.exe || exit /b 1
%OUT%\batt_test.exe || exit /b 1
cl %CF% /O2 test\seq_test.cpp /Fe:%OUT%\seq_test.exe || exit /b 1
%OUT%\seq_test.exe || exit /b 1
cl %CF% /O2 test\movewait_test.cpp /Fe:%OUT%\movewait_test.exe || exit /b 1
%OUT%\movewait_test.exe || exit /b 1
cl %CF% /O2 test\letdown_test.cpp /Fe:%OUT%\letdown_test.exe || exit /b 1
%OUT%\letdown_test.exe || exit /b 1
cl %CF% /O2 test\overrange_test.cpp /Fe:%OUT%\overrange_test.exe || exit /b 1
%OUT%\overrange_test.exe || exit /b 1
cl /wd4005 /wd4068 /wd4293 /I test\stub\range /I test\stub /FI gnu.h %CF% /O2 test\overcurr_test.cpp /Fe:%OUT%\overcurr_test.exe || exit /b 1
%OUT%\overcurr_test.exe || exit /b 1
cl /I test\stub %CF% /O2 test\mode_test.cpp /Fe:%OUT%\mode_test.exe || exit /b 1
%OUT%\mode_test.exe || exit /b 1
cl %CF% /I test\stub /FI gnu.h test\keep_test.cpp src\board\Settings.cpp src\board\Store.cpp src\system\Fault.cpp /Fe:%OUT%\keep_test.exe || exit /b 1
%OUT%\keep_test.exe || exit /b 1
cl %CF% /O2 test\slot_test.cpp /Fe:%OUT%\slot_test.exe || exit /b 1
%OUT%\slot_test.exe || exit /b 1
cl %CF% /O2 test\slotstart_test.cpp /Fe:%OUT%\slotstart_test.exe || exit /b 1
%OUT%\slotstart_test.exe || exit /b 1
cl %CF% /O2 test\slotbus_test.cpp /Fe:%OUT%\slotbus_test.exe || exit /b 1
%OUT%\slotbus_test.exe || exit /b 1
cl %CF% /O2 test\frameturn_test.cpp /Fe:%OUT%\frameturn_test.exe || exit /b 1
%OUT%\frameturn_test.exe || exit /b 1
cl %CF% /O2 test\rxring_test.cpp /Fe:%OUT%\rxring_test.exe || exit /b 1
%OUT%\rxring_test.exe || exit /b 1
cl %CF% /O2 test\watch_test.cpp /Fe:%OUT%\watch_test.exe || exit /b 1
%OUT%\watch_test.exe || exit /b 1
cl %CF% /O2 test\limit_test.cpp /Fe:%OUT%\limit_test.exe || exit /b 1
%OUT%\limit_test.exe || exit /b 1
cl %CF% /O2 test\pd_test.cpp /Fe:%OUT%\pd_test.exe || exit /b 1
%OUT%\pd_test.exe || exit /b 1
cl %CF% /O2 test\pdrx_test.cpp /Fe:%OUT%\pdrx_test.exe || exit /b 1
%OUT%\pdrx_test.exe || exit /b 1
echo HOST TESTS PASS
