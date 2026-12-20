# D - Buzzer sound: notes, melodies, jingle ideas

Research only. Nothing here was built, flashed or heard on the board. Tags: [S] from a source, [I] my inference from
physics or the code, needs a bench ear-check. Note fields below follow `Buzzer::Note`:
`hz, ms, glide, attack, release, peak, hold` (hold = level at the end of the body, 0-255; rest = hz 0).

## 1. What the current synth does (read from Buzzer.cpp)

- Pitch and duty are loaded every PWM period. Duty comes from a LUT (asin) so the fundamental follows the envelope
  linearly; envelope is squared first. 50 % duty is the loudest, so there is no headroom above it. [V]
- Glide only works between two notes. A note after a rest has no start pitch (`s_fromHz` = 0), so a scoop from below
  needs a short quiet lead note. [V]
- Duty is loudness only. There is no timbre control, no vibrato, no chord cycling, no per-pitch loudness curve. [V]
- Glide curve is fixed ease-out (cubic). Release is linear in the envelope. [V]

## 2. Findings

1. Resonance is the loudest point; a passive magnetic buzzer needs a square wave, 1/2 duty is the datasheet drive.
   Datasheets quote a fixed rated frequency (one: 2731 Hz, 1/2 duty). Real resonance can differ from rated, so find it
   by sweeping. [S] [CUI buzzer basics](https://cuidevices.com/product-spotlight/piezo-and-magnetic-buzzers),
   [Same Sky](https://www.sameskydevices.com/blog/buzzer-basics-technologies-tones-and-driving-circuits),
   [Master Electronics](https://masterelectronics.com/upload/resources/magnetic%20buzzer%20science.pdf)
2. No source gives the off-resonance loss. Model [I]: second-order peak, Q about 4 at 2.7 kHz: E6 (1319 Hz) about
   10 dB below the peak, B7 (3951 Hz) about 13 dB below, 1.8-3.5 kHz within about 6 dB. Measure it once (section 6).
3. Low notes still sound loud through their harmonics [I]. A 50 % square has odd harmonics (1/n). A5 880 Hz has its 3rd at
   2640 Hz, on the resonance; 540 Hz has its 5th there. The ear still hears the low pitch, with a reedy, nasal timbre.
   Use this for the error sound and for "bass" notes.
4. Pulse width sets timbre. Harmonic n has amplitude proportional to sin(n*pi*d)/n [I, standard Fourier of a pulse].
   12.5 % is thin and nasal, 25 % is the classic lead, 50 % is hollow and full; 75 % sounds like 25 % (same spectrum).
   [S] [NESdev APU Pulse](https://www.nesdev.org/wiki/APU_Pulse),
   [FamiTracker handout](https://happysoul.github.io/nes/nesasm/scraper/files/famitracker-workshop-handout.pdf).
   Duty 1/3 removes the 3rd harmonic, 1/4 the 4th, 1/5 the 5th [I]. On this drive duty is also loudness, so a timbre
   sweep always changes level too: narrower = quieter, about -8 dB from 50 % to 12.5 % [I].
5. Arpeggio chord: fast note cycling fuses into a chord, slow gives an arpeggio; typical rate is one note per frame
   (about 16 ms at 60 Hz). [S] [djkokumo tutorial](https://djkokumoproductions.netlify.app/tut-fami),
   [Furnace NES notes](https://www.mintlify.com/tildearrow/furnace/chips/console/nes). Cycling a duty table
   (50/25/12.5/25 %) adds movement [S, single source].
6. Vibrato and pitch bends are done by modulating the period; the NES pulse works the same way. [I] On a resonant
   buzzer a pitch wobble also becomes a level wobble (tremolo), which is bell-like.
7. PWM audio normally needs a low-pass and an amplifier; a magnetic buzzer is a coil in series with a resistor, so
   its coil already acts as a low-pass at a high carrier. [S] [TI SPMA084](https://ti.com/document-viewer/lit/html/SPMA084),
   [Same Sky](https://www.sameskydevices.com/blog/buzzer-basics-technologies-tones-and-driving-circuits).
   No source tests a high carrier into a magnetic buzzer; treat section 5 as untested [I].
8. Earcon rules (Brewster, Glasgow): accent the first note, make the last note slightly longer so it sounds finished,
   keep loudness in a narrow range, tell sounds apart by rhythm first, then pitch. Google's earcon guide: as short as
   possible, greetings may run longer, use few and consistent sounds.
   [S] [Glasgow guidelines](https://www.dcs.gla.ac.uk/~stephen/earcon_guidelines.shtml),
   [Google earcons](https://developers.google.com/assistant/conversation-design/earcons)
9. Clicks and pops come from abrupt starts and stops. A short attack (a few ms) and a release ramp remove them. [S]
   [Noise Engineering](https://noiseengineering.us/blogs/loquelic-literitas-the-blog/eliminating-clicks-aka-the-reverse-adwords/)
   The existing attack/release already does this; keep attack at least 3 ms and release at least 20 ms on every note. [I]
10. Not verified here: startup-chime lore (length of the Mac or Windows chimes, rising vs falling). General practice,
    stated as rule of thumb: rising, major, ends on the tonic, under 3 s. [I]

## 3. Design rules for this buzzer

- Key: E major, tonic E7 2637 Hz (61 cents below the 2731 Hz peak). Keep the body of every sound in 1.8-3.5 kHz.
- Rising and ending on the tonic = ready. Falling = off or fail. Equal repeated tones = attention.
- No polyphony: echoes, chords and "layers" are time-shared or fast-cycled.
- Keep one loudness: loud notes near the peak get a lower `peak`; notes far from it get the full `peak`, since 50 % is the cap.
- Min note length for a clear pitch: about 60 ms. Gaps between notes at least 20 ms so each note starts clean.

## 4. Jingle ideas (startup, all under 3 s)

Hz: E6 1319, F#6 1480, G#6 1661, A6 1760, B6 1976, C#7 2217, D#7 2489, E7 2637, F#7 2960, G#7 3322, B7 3951.

### J-A  "Lock-in"  (current synth, no change)
Scoop from below into a steady arpeggio, ring, then two echoes. Owner: arpeggio right, too fast, wanted swoosh; slow
gliding rejected. This keeps the notes distinct (190 ms each, glide 30 ms only) and puts the swoosh once, at the start.

| # | Hz | ms | glide | att | rel | peak | hold |
|---|----|----|-------|-----|-----|------|------|
| 1 | 0 | 40 | - | - | - | - | - |
| 2 | 880 (A5, lead) | 70 | 0 | 30 | 0 | 90 | 255 |
| 3 | 1319 E6 | 190 | 110 | 0 | 0 | 170 | 230 |
| 4 | 1661 G#6 | 190 | 30 | 0 | 0 | 190 | 230 |
| 5 | 1976 B6 | 190 | 30 | 0 | 0 | 215 | 230 |
| 6 | 2637 E7 | 700 | 30 | 0 | 500 | 255 | 170 |
| 7 | 0 | 60 | - | - | - | - | - |
| 8 | 2637 E7 | 140 | 0 | 6 | 60 | 180 | 255 |
| 9 | 0 | 60 | - | - | - | - | - |
| 10 | 2637 E7 | 140 | 0 | 6 | 100 | 125 | 255 |

Length 1.78 s. Why: slower than the old 130 ms steps so each pitch is heard, one swoosh gives the "swoosh" without
smearing; echoes 6 dB apart give a delay tail, a modern feel; ends on the tonic.

### J-B  "Count-in"  (current synth, no change)
Three equal ticks, then the tonic. Reads as a precise instrument counting in, then "ready".

| # | Hz | ms | glide | att | rel | peak | hold |
|---|----|----|-------|-----|-----|------|------|
| 1 | 0 | 40 | - | - | - | - | - |
| 2,4,6 | 1976 B6 | 60 | 0 | 4 | 25 | 200 | 255 |
| 3,5,7 | 0 (gap) | 90 | - | - | - | - | - |
| 8 | 2637 E7 | 1100 | 0 | 5 | 800 | 255 | 170 |

Length 1.59 s. Why: equal ticks give rhythm identity (Brewster: rhythm first); B6 to E7 is a rising fourth to the
tonic, no glide, no mush. The repeated pitch is easy to hear on a peaky buzzer.

### J-C  "Sweep and ping"  (current synth, no change)
One fast swoosh up, then a clean accent. For the light-sweep in the boot animation.

| # | Hz | ms | glide | att | rel | peak | hold |
|---|----|----|-------|-----|-----|------|------|
| 1 | 0 | 40 | - | - | - | - | - |
| 2 | 700 | 60 | 0 | 30 | 0 | 90 | 255 |
| 3 | 2637 | 640 | 600 | 0 | 30 | 200 | 255 |
| 4 | 2637 E7 | 1100 | 0 | 6 | 900 | 255 | 160 |

Length 1.84 s. Why: the glide ends on the resonance so the sweep gets louder as it arrives; the 6 ms re-attack makes
the ping an accent. The old 3.4 s glide jingles were too long; this swoosh is 0.6 s.

### J-D  "Echo ladder"  (current synth, no change)
Short and light, for a quick boot or a soft-volume setting.

| # | Hz | ms | glide | att | rel | peak | hold |
|---|----|----|-------|-----|-----|------|------|
| 1 | 0 | 40 | - | - | - | - | - |
| 2 | 1976 B6 | 110 | 0 | 4 | 30 | 200 | 255 |
| 3 | 2637 E7 | 130 | 0 | 3 | 40 | 255 | 255 |
| 4 | 0 | 130 | - | - | - | - | - |
| 5 | 2637 E7 | 130 | 0 | 3 | 40 | 180 | 255 |
| 6 | 0 | 130 | - | - | - | - | - |
| 7 | 2637 E7 | 130 | 0 | 3 | 40 | 128 | 255 |
| 8 | 0 | 130 | - | - | - | - | - |
| 9 | 2637 E7 | 260 | 0 | 3 | 200 | 90 | 255 |

Length 1.19 s. Why: each echo is 3 dB down in peak (about 6 dB in level with the squared envelope); a digital-delay
feel, no extra feature.

### J-E  "Bell chord"  (needs F3 chord cycling)
E major triad B6 1976, E7 2637, G#7 3322 cycled 14 ms per note (about 24 Hz cycle), sharp 2 ms attack.
Chord 0-600 ms, level 255 falling to 130; then E7 alone 900 ms, release 800, with 40 ms glide into the solo.
Length 1.55 s. Why: all three notes sit near the resonance so they stay loud; the chord blooms into the root, a
strike-and-ring bell. Cycle step 12-16 ms to tune the warble.

### J-F  "Vibrato bell"  (needs F2 vibrato)
Grace B6 1976, 90 ms, peak 200; then E7 2637, 1700 ms, attack 5, release 1200, peak 255, hold 160. Vibrato 5.5 Hz,
depth +-12 cents, delay 350 ms, ramp-in 300 ms. Length 1.8 s. Why: a held square tone is dead; a late, shallow vibrato
makes it sing, and on a resonant buzzer the pitch wobble adds a soft tremolo [I].

### J-G  "Shimmer arpeggio"  (needs F4 duty per note)
E6 G#6 B6 at 170 ms, duty 50 % (full), glide 25 ms; then E7 1000 ms with duty sweeping 50 % to 12.5 % along the decay,
release 600. Length 1.6 s. Why: the final note thins and brightens like a plucked string dying; the narrow pulse puts
more energy in harmonics near resonance, so it stays audible while it fades [I]. Level drops with duty (finding 4);
set the envelope so the total fade is smooth.

### Pick
First try J-A (closest to the owner's feedback), J-B (most "instrument") and J-C. J-A/B/C/D need no firmware change.

## 5. Beyond one square wave: carrier PWM (F6)

Idea: run TIM2 at a fixed carrier (100 kHz = 250 counts at 25 MHz, about 8 bits) and DMA only the compare value, one
word per carrier period, computed from a sine table and phase accumulators. The coil low-passes the carrier; the
diaphragm is a band-pass around 2.7 kHz anyway. [I]
- Gains: pure sine tones, true two- or three-voice chords, smooth envelopes with no edge clicks, vibrato and tremolo for free.
- Costs: lower loudness (a sine of the same amplitude has about 2 dB less fundamental than a square, a chord splits
  amplitude among voices); only notes near the resonance sound loud; levels have 8-bit resolution.
- Load: 100 k words/s by DMA, interrupt every 64 samples (about 1.5 kHz), about 20 cycles per sample at 100 MHz, fine.
- Risk: no source tests it on a magnetic buzzer. Do it as a second mode and compare by ear before keeping it.
- Rule check: stays hardware (timer + DMA); the table is under 1 KB (256 x 8 bit = 256 B).

## 6. UI sounds

All in the 2-3.5 kHz zone, one loudness band, short. Defaults from the owner's volume setting.

| Sound | Notes (Hz, ms) | Envelope | Why |
|-------|----------------|----------|-----|
| Key click | 2731, 10 | att 2, rel 6, peak 140 | Quiet tick at the resonance; not a thump. Min tone length may limit this (`CFG_BUZ_TONE_MIN_MS`). |
| Key click, special key (long press, mode) | 3322, 14 | att 2, rel 8, peak 150 | Higher tick tells the key class apart. |
| OK / done | 1976 B6 70, 2637 E7 120 | att 4, rel 40 on the last, peak 200 then 255 | Rising fourth to the tonic, the startup motif in short form. |
| Error | 880 A5 140, rest 70, 880 A5 220 | att 3, rel 30, peak 255, 50 % duty | Low and buzzy: 3rd harmonic hits the resonance; equal repeats, no rise. |
| Warning | 2217 C#7 90, rest 90, x3 | att 3, rel 20, peak 230 | Equal repeated tone on the 6th, unresolved, urgent but not harsh. |
| Power off | 2637 E7 150, 1976 B6 150 (glide 40), 1319 E6 450 (glide 60) | att 4, rel 300 on the last, peak 220, 200, 170 | Mirror of startup: falls to the tonic an octave down; E6 is weak, so it fades like power draining. |

Distinctness: OK rises, error is low and repeated, warning is high and repeated three times, off falls. [Brewster: rhythm, then pitch]

## 7. Firmware features needed

| Id | Feature | Needed by | Size (Claude Code time) |
|----|---------|-----------|--------------------------|
| F0 | None: use `Note` arrays and the `jingle` command | J-A, J-B, J-C, J-D, UI sounds | 10-20 min to add them as jingles and wire the UI events |
| F1 | Per-pitch loudness curve (12-point gain table applied in `dutyFor`) | all, evens out the register | 20-30 min with a host test |
| F2 | Vibrato (rate, depth, delay in the note; 64-entry sine LUT, 128 B) | J-F | 30-45 min |
| F3 | Chord cycling (up to 3 Hz values and a step in ms per note) | J-E, nicer J-B | 30-45 min |
| F4 | Duty/timbre per note with a sweep (decouple from loudness as far as the 50 % cap allows) | J-G | 45-60 min |
| F5 | Glide start pitch from a rest (start Hz field), exponential glide option | cleaner J-A, J-C | 15-25 min |
| F6 | Carrier PWM sine mode (section 5) | optional, best quality | 2-3 hours with bench ear-tests |

Bench check before any of it (one 5-minute run, by the owner's go): `tone` sweep 500-6000 Hz in 250 Hz steps at fixed
`peak`, note loudness by ear or a phone SPL meter; it replaces the model in finding 2 and sets the F1 table. No flash
or board action was done for this report.

STATUS: DONE
