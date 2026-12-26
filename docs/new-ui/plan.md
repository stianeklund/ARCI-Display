# New UI: implementation plan

Branch `new-ui`. Work started on 25 December; finished steps are ticked in section 7.

**Reference:** the page "combined 6", which is "combined 5" with your comments worked in and a few values corrected to what the radio really sends.
Reference images for both sizes: 68 states with your defaults, and 71 with the other main-screen choices. Those that the simulator uses are in `test/ui_sim/reference`. The pages are not in the repository.

**The design as it is built:** [design specification](../design/ui-specification.md). This plan tells how it came about. The page "combined 5" is now the same design to click through, made equal to the firmware of commit aec5a2e.

## 1. Can it be done?

Yes. The receive screen and the Display settings page of "combined 5" were drawn on the PC with the real LVGL 9.6.1, the new fonts and draw buffers of the same size as on the boards. Then they were compared with the mockup pixel by pixel.

| | 800x480 | 1280x720 |
|---|---|---|
| Meters, AF/RF lines, lamp bars, panel edges | 0 pixels differ | 0 pixels differ |
| Filter shape | 2 of 6,156 | 6 of 15,219 |
| Text | same place, up to about 7 px wider | up to about 5 units wider |

Not proven yet: speed and look of the new UI on the real panels, strips, icons and the keyboard. The costs of the 800 board below come from earlier logs of your board. The 1280x720 board was measured on 25 December, see section 5.

## 2. Your comments, and what they became

| Comment | In combined 6 |
|---|---|
| RX label in settings | Removed. A red TX or LOST mark appears there only while it applies. |
| How to set the notch | Tap NOTCH. The large filter strip opens with OFF, AUTO, MAN, WIDE, − and + keys, and the notch as an amber line with its value. Drag anywhere on the graph, or use − and +. Holding NOTCH on the console and turning MULTI shows the same strip without keys. |
| TUNING label and thick SWR meter | Removed. The AT lamp turns red while tuning. |
| HIGH SWR label | Removed, and high SWR no longer changes the meters. Above SWR 3 the segments and the letters "SWR" turn red (the letters are my addition). They stay red for 2 s so they do not flicker between words. |
| Antenna, show only | Moved to the empty place in the bottom row: grey "ANT", white name below. |
| Settings drawing | Removed. Main screen is six plain rows. |
| Settings grounded in LVGL | Built from standard LVGL objects with one shared style set, see 4.3. |

Defaults: second frequency only in split, three meters, F-key labels on press, ANT button off, solid filter style. If a board already has saved settings, its own filter shape is kept.

### Corrected because the mockup was wrong
- **S meter:** S9 sits at 48 %, as on your present scale, not 60 %. The radio sends 30 steps and S9 is about step 15.
- **SWR scale:** 3 sits at half scale.
- **Notch in CW:** uses the same position-to-Hz conversion as the other modes.
- **Macros:** the name can have 31 characters, and name and commands together 53. The display cannot send a longer frame.

### Where the firmware must differ from the mockup
- **Top panel:** 168 high instead of 140, and the frequencies are 14 lower. Each meter has 30 segments, one for each dot the radio reports, and its bars, names and figures are larger. So are the clock and the gear. The filter picture keeps its shape. You chose this from several versions. Section 3.4 has the measurements.
- **One large meter at the top:** the same panel height, segments, text sizes and colours. The S and PWR bar is 22 high, as the three meters are (18 in the mockup), and fills the left half, with its name on the line of the scale figures. ALC, COMP and SWR are as high. On 26 December you found 38 far too heavy, and then 24 still a little too high. A filter knob opens the large filter, as with three meters and as in the mockup (you decided this on 26 December). Only while another strip is open, or when a knob must not open the large filter, is the turned place a text at the top right: the small filter stays as it is and the value replaces AF and RF. The mockup stretches the filter over the whole half then.
- **Notch in a narrow filter:** the drawn notch takes at most a third of the filter. In the mockup it hides a CW filter of 100 Hz completely.
- **SSB in width/shift mode** (radio menus 28 and 29): the filter strip needs handles for width and shift instead of low and high cut.
- **Antennas:** the mockup invents which antenna covers which band, and picks one by itself. The firmware uses only the "available" flag from your antenna server.
- **DATA** is also offered in AM. **AGC** is not offered in FM. **Power** stops at 25 W in AM.
- **60 m** has no band command, so that key sends a frequency.
- **MULTI in menus and choices:** ARCI cannot send that, so version one is touch only there. See section 9 for notch, NR and NB.
- **No line under a digit of the frequency.** In the mockup it marks what one step of the dial changes, and it is red on transmit. ARCI chooses the step by the speed of the dial, and does not report it, so the line would mark the wrong digit. You had it removed on 26 December.
- **MUTE** is shown when AF is 0, because ARCI does not report mute itself.
- **Macro editor:** the "." key is drawn at size 28, not 36, to save a font.

### What changes from today
- The second frequency is shown only while split is on, or always, as Settings > Main screen has it. You asked for the choice on 26 December. Until split is known it is hidden.
- Settings > Macros, the antenna keys and the red key of a question ignore touch for 400 ms after something else came under the finger, as the strips do. Before, a double tap on an F-key gave it the macro that came under the finger.
- What is refused on air (antenna, band, mode, DATA, SPLIT, XIT, frequency, macros, TUNE, transverter by ARCI) is also refused while it is not known whether the radio transmits: TX UNKNOWN. That is before the first answer after the start or a lost link, and as long as "ARCI updates" is OFF. Before, not known counted as receive. The display then asks IF; each second, and also with AI OFF, where nothing else tells the start of a transmission.
- While the antenna switch is on and answers, it chooses the antenna. When it is off or does not answer, the main screen and Settings > Antennas show and choose ANT 1 and ANT 2 of the radio (you asked for this on 26 December; before, a switch that did not answer left only dim names and NO LINK). When this changes while the strip or the page is open, touches are ignored for 400 ms. The strip of the mockup also has ANT 1 and ANT 2 beside the antennas of the switch; ours has not.
- An antenna that is only shown (the default) does nothing when it is touched.
- An antenna of the server is sent within one second of the touch and only in receive. If that fails the message line says NOT SWITCHED.
- In CW, PROC becomes CARR and a tap opens the carrier level. Today it is a hold.
- The two refresh buttons in Settings go. The values are read when CW, Audio levels or Macros opens. Macros got one back on 26 December, as you missed it: REFRESH beside NEW asks for all keys and macros again and says UPDATED or NO ANSWER.

## 3. Rules for looks

### 3.1 Scale
One layout in logical units, always 480 high. 800x480: scale 1.0, 800 wide. 1280x720: scale 1.5 both ways, 853.33 wide.

Pixel edges are `round(v * scale)`, and a width is the difference between two rounded edges. This gives the zero-pixel result. The present `ui_sx`/`ui_sy` stretch 1.6 across and 1.5 down, so the new UI does not use them.

### 3.2 Colours
| bg | panel | raise | line | unlit | meas | filt |
|---|---|---|---|---|---|---|
| 000000 | 111317 | 23272e | 2e333a | 363b43 | 1a86e8 | d46ad0 |

| on | onInk | tx | rx | val | idle | off |
|---|---|---|---|---|---|---|
| f2a93b | 000000 | ff4232 | 55d884 | ffffff | 969ca5 | 5f656e |

`unlit` is lighter than in the mockup (272b31), so that the scale of an empty meter can be seen. Names and figures of the meters that rest on receive are `idle`, not `off`. They are `off` only without the link.

LVGL cuts the low bits for 16-bit colour, which turns the blue-grey panel plain grey. The palette is rounded to the nearest 16-bit colour at compile time.

### 3.3 Fonts
The font is Vernier 1.900, based on the public domain font Milford by Roger White (`assets/fonts/ORIGIN.md`): Vernier Wide for the words on keys and lamps, Vernier Text for the places with less room, and Vernier for the frequency, the clock and the notes. Version 1.900 is a prototype of version 2.000. For the released files, put them in their place and run the script again. `tools/make_ui_fonts.py` names the font files. 4 bits per pixel.

| Role | 800 px | 1280 px |
|---|---|---|
| Wide | 16 18 20 22 24 26 28 | 24 27 30 33 36 39 42 |
| Bold (narrow) | 16 18 20 22 24 28 40 | 24 27 30 33 36 42 60 |
| Vernier for notes (grey notes 16, messages 18) | 16 18 | 24 27 |
| Frequency, main / second | 114 / 62 | 187 / 101 |
| Clock, in the digits of the frequency | 40 | 60 |
| Symbols: menu and lock, gear | 24, 28 and 32 | 36, 42 and 48 |
| Flash | 303 KB | 596 KB |

- The fonts of the old screen used about 523 KB on the 800 board, so flash use falls.
- `python tools/make_ui_fonts.py` makes every font file again, byte for byte.
- The generated `.c` files are committed, so a build never needs npm.
- The converter's normal hinting is sharpest for text and the clock: it puts the top and foot of the letters on whole pixels. The digits of the frequency are made without hinting, because that would make the largest ones a pixel lower.
- One helper centres text on its capital letters. `LV_ALIGN_CENTER` centres the line box and sits wrong.
- The gear, the lock and the symbols of the settings menu are glyphs of Vernier. Their small fonts only have the symbols in use, from the cut (Vernier or Vernier Text) whose lines fall best on whole pixels.
- Arrows, triangles, the infinity sign, + and − are drawn.
- Antenna names can contain æøå, so the sizes that show them also get Latin-1. ARCI drops those letters in memory and macro names, so the macro keyboard stays plain ASCII.
- Long names are cut in our own code and end in "…".

### 3.4 Main measurements (logical units, 800 / 853 wide)
The drawing code in the mockup is the full source, except for the top panel and the places of the frequencies. The simulator keeps approved pictures of those (`test/ui_sim/approved`).

| Part | Place |
|---|---|
| Top panel / field / bottom row / F-key names | y 0-168 / 168-368 / 368-442 / 442-480 |
| Side margin | 16 |
| Column pitch, 9 columns | 84.22 / 90.15 with bars of 78.22 / 84.15, and 16 more after column 6 |
| Meters | x 16, bars x 64-334 / 64-344, tops y 25, 52, 79 / 25.33, 52.67, 80, height 22, 30 segments, pitch 9 / 9.33 (14 px) |
| Names and figures of the meters | size 22, figures centre y 12.5 above and 113 / 114 below |
| With PROC on transmit | ALC and COMP share a row, two equal bars of 15 segments, COMP in size 20 |
| Small filter | shape x 360 w 160 h 34 / x 370 w 200 h 38, foot y 100 / 100.67, title centre y 20, figures size 20, centre y 113 / 114 |
| State, clock, AF, RF | from x 546 / 596, centre y 20, 20, 68, 109, clock size 40, gear 28 |
| Value being turned | label size 20 and value size 28, centre y 68, track y 106. Without a track centre y 88.5 |
| One large meter: halves | left x 16-376 / 16-416, line x 391 / 432.67, right from x 406 / 449.33, all between y 6 and 114 |
| One large meter: S, PWR | top y 92, height 22, 30 segments, pitch 12 / 13.33 (20 px), name and figures size 22 centre y 79 |
| One large meter: ALC, SWR | tops y 9 (on the line of the clock) and 92, height 22, bar 330 / 340 after a name of 48, pitch 11 / 11.33 (17 px). ALC and COMP beside each other: 15 segments, pitch 8 / 8.67 (13 px) |
| One large meter: state, clock, gear | state x 16, clock x 71 size 40, gear 32 at x 344 / 384 with a touch area of 55 x 54 |
| One large meter: filter, AF, RF | shape w 180 / 200, h 38, foot y 94, figures size 20; AF and RF centre y 42 and 87 |
| One large meter: value being turned | label size 22 and value size 28, track 10 thick with a marker of 34, scale figures size 20 |
| Lamps | text centre y 147, bar y 163 h 5, touch 86 / 92 x 54 |
| Main frequency digits | 88 / 96 high, centre y 232 / 229 |
| Second frequency digits | 48 / 52 high, centre y 324 / 329 |
| A/B square | 56 x 56 at 648,204 / 698,201 |
| Bottom row | label y 390, value y 420, touch 82 / 88 x 76. Texts beside the middle of their column: MODE +2, BAND −4, AGC and ANT +4 |
| Strip | y 368-480, 3 px amber line, CLOSE 112 wide at the right |
| Strip keys | one row 68 high (touch 109) or two rows 46 high (touch 54.5) |
| Settings | menu 212 wide, header 56, rows 70, 84 or 96 high, keys 56 high and 127 wide |

## 4. Structure

### 4.1 Folders
```
main/ui/theme/       palette, scale, text placement, shared LVGL styles, fonts
main/ui/widgets/     painter, segment meter, frequency, lamp, filter shape, icons
main/ui/main_screen/ top panel, field, bottom row, strips, message line, wiring
main/ui/settings/    frame with menu, row types, one small file for each section
main/radio/          the logic units below, without LVGL
test/ui_sim/         PC simulator and image comparison
```
Views take plain data and a send function, not radio or board headers. That is what lets the real firmware views compile on the PC.

### 4.2 Logic moved out of the screens
Plain C++ without LVGL, tested on the PC. Most of this sits inside `ui_Screen1.cpp` (4,300 lines) and `ui_Screen2.cpp` (3,352 lines) today.

| Unit | Job | Stage |
|---|---|---|
| `cat_replies` | Text parsing of each new or changed reply. `cat_parser.cpp` cannot be compiled on the PC, so it only calls this. | 2 and later |
| `meter_ballistics` | All five meters from one tick: attack, decay, peak hold, PEP, 2 s red SWR | 2 |
| `tx_tracker` | One transmit state from `TX`/`RX`, `IF` and a time limit | 2 |
| `link_monitor` | Link lost, radio off, unknown | 2 |
| `vfo_view` | Main and second frequency, A/B/M mark, memory name, split | 2 |
| `radio_text` | Number and name formatting | 2 |
| `mode_queries` | Which filter values to ask for after a mode or DATA change | 2 |
| `macro_store` | 50 macros, 12 key places, `;` to `\|` conversion, moving a macro between keys | 2 |
| `settings_boot` | Restores settings before any screen exists | 2 |
| `adjust_state` | The value being turned, who owns it, when it closes | 2 |
| `touch_policy` | Touch to CAT command, or refused: LOCKED, ON AIR, no link | 3, 4 |
| `frequency_entry` | Typed text to a frequency: MHz, kHz or Hz, 30 kHz to 60 MHz | 4 |
| `filter_scale` | Ruler, step tables, drag to value, for cut, width, shift and notch. The only reader of the filter: small and large picture and the texts all use it | 5 |
| `choices`, `band_choice`, `pick` | What each strip offers, what an option sends, and when the strip closes | 4 |
| `filter_editor` | The filter under a finger: ten messages a second at most, always the last value, then one question | 5 |
| `turned_filter` | Which cut, width or shift a knob is turning, seen from the values alone | 5 |

**Who owns the data:** these units belong to the LVGL task. The parser task only posts to the existing queue. Closing a value view and the end of a transmission must not be lost when that queue is full. Today PEP values, the macro list and the transmit flag are shared between the two tasks without a lock.

### 4.3 What is drawn and what is standard LVGL
| Part | Built as |
|---|---|
| Meters, frequency, filter shapes, lamps, icons | One custom-drawn object each |
| Settings menu, rows, titles, notes | `lv_obj` and `lv_label` with shared styles |
| Choice, OFF/ON, − and + keys, strips | One `lv_button` for each key, with a larger touch area |
| Macro keyboard, number pad, band grid | `lv_buttonmatrix` with styles |
| RESTART, CLOSE, SAVE | `lv_button` |
| Brightness, peak fall time | Small slider of our own. `lv_slider` ignores a press on the track until the finger moves or lifts. |

`lv_buttonmatrix` is not used for the strips. It cannot give their tall touch areas, and it has one look for all keys. Where it is used, hold-repeat is on by default and must be turned off for every key except delete and the cursor keys.

There is one main screen, and strips are hidden containers on it. Settings is a second screen that builds only the open section. The main screen keeps its values current while settings is open.

### 4.4 Touch
- Keys act on press, as in the mockup. Anything that can transmit (TUNE, and macros that transmit) acts on release, and sliding off cancels it.
- A new strip ignores touch for 400 ms.
- NOTCH and AGC look dim when the mode does not have them, as in FM, and a tap says why.
- A strip that closes also ends the level in ARCI, but only when it is the level of that strip. Another one, such as PWR, stays open on the console.
- A touch that ends in another way than by lifting (dark display, LOCK, a transmission, link lost) ends the pull. What was not sent yet is not sent later.
- Refused keys look dim but still answer, and the message line says why. They are never set to LVGL's disabled state, because that makes them silent.
- Dragging or holding − or + sends at most about 10 values per second. The newest value wins and the last one is always sent. The drawing task never waits for the send queue; today that wait can be 100 ms.

## 5. Performance rules

Cost on the 800 board, from logs of your board: 0.35-0.63 µs per pixel. A full screen takes 135-240 ms.

| Update | Pixels | 800 board |
|---|---|---|
| Three meters, all segments | 17,700 | 6-11 ms |
| One frequency digit | 5,000 | 2-3 ms |
| Whole main frequency | 47,000 | 16-30 ms |
| Whole graph band of the large filter | 45,000-54,000 | 16-34 ms, too slow for a drag. Only when the filter no longer fits on its ruler |
| One step of the large filter | 4,400-14,000 | 2-9 ms |
| A strip or the large filter opening or closing | 90,000-100,000 | 31-56 ms, once |

1. Continuous updates stay under 20,000 pixels per 33 ms on the 800 board and under 55,000 on the 1280 board.
2. Under 10 changed areas for each part that changes. LVGL redraws the whole screen when it runs out of places for them. A new band and mode gives 44, so `CMakeLists.txt` raises the limit from 32 to 64. That costs about 0.5 KB.
3. Only changed digits and segments are redrawn. Compare before setting any label.
4. During a drag, only the part between the old and the new edge and the changing number are redrawn.
5. No shadows, gradients, transparency, rounded clipping, slides or fades. New objects do not use the default theme.
6. Settings pages never scroll. They fit, or they have page keys.
7. No logging and no flash writes from the drawing task.
8. Frame buffer count and offset, DMA burst, bounce buffers and pixel clock stay as they are. They were tuned against the picture shifting.

**Counted in the simulator with the larger top panel (pixels, 800 / 1280):**

| Update | Three meters | One large meter |
|---|---|---|
| Speech, most in one picture | 7,392 / 17,259 | 10,608 / 26,172 |
| S meter, one segment | 154 / 363 | 240 / 612 |
| S meter, full swing | 5,896 / 13,761 | 8,592 / 21,492 |
| All meters full swing at once | 17,688 / 41,283 | 24,336 / 57,996 |
| Receive to transmit, first picture, once | 29,287 / 71,190 | 71,781 / 169,106 |
| Value being turned, one step | 2,492 / 5,559 | 2,992 / 6,642 |

**The filter on the real main screen, most in one picture (800 / 1280), while all meters swing from end to end, on receive and on transmit:**

| Update | Three meters | One large meter |
|---|---|---|
| Finger on the low cut | 11,879 / 27,597 | 12,773 / 29,652 |
| Finger on the high cut | 14,686 / 34,059 | 15,655 / 36,114 |
| Finger on the notch | 9,210 / 21,687 | 10,292 / 23,742 |
| Knob for the low or the high cut, each step | 17,549 / 41,407 | 18,631 / 43,462 |
| From one knob to the other, once | 20,242 / 46,692 | 21,211 / 48,747 |
| First step of a knob, once | 95,629 / 232,467 | 92,292 / 221,183 |
| End of it, once | 91,395 / 220,329 | 91,856 / 220,692 |
| Any strip opens or closes, once | 99,740 / 239,430 | |

The large filter leaves less room for the meters. While it is turned or pulled, all bars together move at most 8 dots in one tick instead of 40. Without that, the high cut with one large meter took 24,723 pixels on the 800 board. It was 12 dots until a knob opened the large filter beside one large meter too: a jump of the low cut over its whole range then took 21,701. A bar that swings from end to end takes four ticks, 0.13 s.

With one large meter, all meters at full swing in the same picture is more than rule 1 allows. Speech after a pause, or into a poor match, would do that. So all bars together move at most 40 dots in one tick of 33 ms (`meter_ballistics`). A bar that would pass that waits, and goes first in the next tick. When all four swing fully, the last one waits three ticks. The red SWR name does not wait. With every meter at full scale, speech and Morse code then stay under 11,000 / 27,000. The start of a transmission changes the whole panel once.

The measured times below are from before the meters got larger (three meters were 12,500 pixels then).

**1280 board, measured with the old screens (average, ms):**

| Update | Before | Now |
|---|---|---|
| One frequency digit | 1.5 | 1.0 |
| Whole main frequency | 19.5 | 6.2 |
| Three meters, all segments | 13.6 | 5.7 |
| A strip | 62.9 | 16.0 |
| Whole main screen | 223 | 75 |
| Opening settings | 262 | 76 |

"Now" is one draw buffer of 50 lines in internal RAM, copied to the panel by DMA2D. Rotation by the PPA gave nothing extra and is not used. About 141 KB of internal RAM stays free, largest block 37 KB.

**1280 board, the new parts (ms):**

| Update | Average | Worst |
|---|---|---|
| One frequency digit | 1.2 | 1.3 |
| Whole main frequency | 7.9 | 9.2 |
| S meter, one step / full swing | 0.4 / 1.1 | 0.7 / 1.2 |
| Three meters, full swing | 3.9 | 8.8 |
| Small filter, one step of a drag | 3.5 | 8.0 |
| Receive to transmit | 7.6 | 8.0 |
| New band and mode, nearly everything changes | 35 | 36 |
| Whole main screen | 80 | 81 |
| Opening settings, and back | 67 | 80 |

The new main screen takes 19 KB of internal RAM and a settings page 18 KB. The old screens are deleted when the new ones replace them.

**800 board, the new parts (ms):**

| Update | Average | Worst |
|---|---|---|
| One frequency digit | 2.3 | 3.2 |
| Whole main frequency | 17 | 17 |
| S meter, one step / full swing | 1.3 / 2.3 | 1.7 / 2.5 |
| Three meters, full swing | 7.5 | 22 |
| Small filter, one step of a drag | 6.0 | 19 |
| Value being turned | 3.2 | 12 |
| Receive to transmit | 20 | 21 |
| New band and mode, nearly everything changes | 87 | 88 |
| Whole main screen | 198 | 199 |
| Opening settings, and back | 185 | 200 |

Everything that moves all the time fits in the 33 ms between two pictures. The new main screen takes 15 KB of internal RAM and a settings page 11 KB. The old settings screen alone gives back 63 KB. **The old and new screens do not fit at the same time:** with both old screens loaded, opening the new settings stopped the display. Each new screen must therefore replace its old one in the same step.

**Memory on the 800 board:** when the plan was written, 36.5 KB of internal RAM was free and the largest block was 14.8 KB. After stage 1 it is 31.5 KB and 9.2 KB, although the new parts are not used yet. The cause is the task that saves settings (added 2026-12-23): its stack is 3.5 KB and must be in internal RAM. In stage 2 the main task ends after the start, which gives back its own 3.5 KB stack. Stage 2 may use up to 2 KB more, because both old screens still exist. Every later stage must end with at least the numbers from when the plan was written. **After stage 2 it is 83.4 KB and 61.4 KB**, measured on the board with the old screens.

## 6. Radio data that is missing today

Every command is checked against the CAT command file in `spec/` when it is implemented.

| Need | Work | Stage |
|---|---|---|
| AF and RF lines | Ask `AG0;` and `RG;` at start. Without that they show a false 50 %. ARCI sends no "being turned" message for these, so the large value opens when the number changes and closes after 2 s. | 3 |
| Lock | Parse `LK`, ask at start. ARCI's lock does not stop commands from the display, so the display must refuse touch itself. | 3 |
| ANT 1 / ANT 2 | Ask `AN;` at start. The touch key uses its own copy today and can send the wrong antenna. | 3 |
| Link lost | Ask `UIDE;` every 10 s. ARCI answers it even when "ARCI updates" is off. No answer for 25 s means the ARCI cable is lost. | 3 |
| RIT and XIT in the large frequency | The mockup adds the offset. Check first on the radio whether the reported frequency already includes it, or it is counted twice. | 3 |
| Mode, DATA, AGC, band, filter A/B, RIT, XIT, split, VOX, typed frequency | New set commands | 3, 4 |
| NR and NB levels | Parse `RL` and `NL`. `RL` gives an error with NR off, and means level in NR1 but speed in NR2. | 4 |
| Notch and filter edges | Ask `BP;` at start. Send `NT`, `BP`, `SH`, `SL`, `FW`, `IS`. | 5 |
| Large filter by knob | In CW, SHIFT announces itself with `UIIS`. For the others the ruler opens when one value changes while mode, DATA, filter, band, VFO and channel have been unchanged for 1 s, and closes 2 s after the last step. Two values at once are not a knob. With another strip open it is a text at the top right. | 5 |
| F-key strip | Send `MXE1;` to `MXE6;` | 7 |

**After each set command:** ARCI does not echo the display's own commands. The screen updates at once and then reads the value back. ARCI can answer from its cache, so this only puts VX, PR, RT and XT right. A refused PRE, ATT or similar stays lit until ARCI tells otherwise.

### Existing faults this work fixes
These were found by reading the code. Each gets a test that fails first where the PC can test it.

| Fault | Stage |
|---|---|
| ALC and COMP can stop halfway down, because they only fall when a new value arrives | 2 |
| FM mic gain is one step off: the menu sends 1-3, but ARCI accepts 0-2 | 2 |
| A macro containing `;` stores only its first command, and the rest goes to the radio as live commands | 2 |
| Four sample macros appear at start and are never sent to ARCI | 2 |
| A macro moved to another F-key also keeps running from the old key | 2 |
| Replies for F-key places 7-12 are misread and overwrite F1 and F2 | 2 |
| An old memory name can stay on screen after leaving memory mode | 2 |
| The clock shows 18:20:30 before it has the time | 2 |
| One tap on AT starts a tune and transmits | 3 |
| SPLIT cannot be switched by touch: the key only appears when split is already on, and then only sends "on" again | 3 |
| A macro reply rebuilds the page and throws away what you are typing | 6 |

## 7. Stages

Each stage ends with firmware that works on the 800 board, and with your review.

### Before stage 1
- [x] You decide about the open passband changes in this folder: they go with the old graph (26 December).

### Stage 0: Baseline
- [ ] Fresh build for both boards with LVGL 9.6.1. This folder still holds 9.5.0 from March.
- [x] Remove `main/lv_conf.h` (it has no effect), its CMake block and the `patch_lvgl` scripts.
- [x] Read where the 800 board draw buffers are: in PSRAM, 32,000 bytes, by the start log.
- [x] Log free memory just before and after each screen is built.

**Done when:** both boards build and the 800 board numbers are recorded.

### Stage 0b: 1280 board
The code was set up for another board with the same chip and screen size. Compared with the circuit diagram of the board in use:

| Item | Code | Board in use | Action |
|---|---|---|---|
| CAT transmit | GPIO1 | Goes to the 32 kHz crystal, not on the header | **Must change.** Proposed: GPIO3, header pin 14 |
| CAT receive | GPIO2 | Header pin 15 | None |
| Touch and backlight (I2C) | SDA 7, SCL 8 | The same, also on the display cable | None |
| Touch reset | GPIO23 | Only on the header, not on the display cable | Remove it if touch works without |
| Link to the WiFi chip (SDIO) | GPIO14-19 | The same | None |
| Chip version | Build needs 3.1 or newer | **1.3** (read 25 Dec) | Done: `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y`. One build cannot serve both chip generations. |
| Flash | 16 MB | 32 MB | None |

**Read from the board, 25 Dec:** 360 MHz, 32 MB flash and 32 MB PSRAM. It runs our own firmware built in March. Panel, touch and backlight all start. Free internal RAM is 314 KB, largest block 238 KB, so the draw buffers can move from PSRAM to internal RAM.

**Rotation:** on, 270 degrees, done by the CPU. The panel itself is 720 wide and 1280 high, and it cannot swap width and height. A landscape screen therefore always needs a quarter turn in the firmware, and turning the panel around only changes 270 to 90, at the same cost. Turning with the chip's PPA was tried and gave no gain.

**CAT for tests, over the USB port:** the board's USB port is one serial line (UART0, TX 37 and RX 38), shared by flashing, log and CAT.
- [x] Build option: CAT on UART0, and every log line sent whole with a marker in front.
- [x] Small PC program that connects the board to one of ARCI's USB ports, saves the log lines to a file, and releases the port for flashing.
- [x] The program stops the display's own `UI..;` commands. ARCI does not check which port they come from, so they would act on the other display.
- [x] Record radio data once and play it back, so every speed test gets the same input without the radio.

Limit: ARCI sends its `UI..;` messages (values being turned, dimming, F-key layer) only to the real display port. Over USB those must be played back from a file. The final wiring in the console still uses the header pins above.

Done with today's screens, results in section 5:
- [x] Startup log and free memory.
- [x] Drawing time for one digit, a meter swing, the whole screen and opening settings.
- [x] The same with hardware rotation (PPA) and with DMA2D.
- [x] Webcam check for tearing, wrong colours and picture shift.
- [x] 10 minutes with live radio data: no restarts, no lost messages, steady free memory.

**Left for this board:** the CAT transmit pin, before it is wired to a radio.

### Stage 1: Theme, widgets, simulator
- [x] Palette, scale, text helper, fonts, painter.
- [x] Meter, frequency, lamp, small filter, icons, key, slider.
- [x] Simulator in `test/ui_sim` with the reference images, and a comparison that fails on any geometry difference or wrong touch area, and allows a limit for text.
- [x] Layout of the receive screen and of Settings > Display. 26 states of the main screen and 9 of Settings are drawn already and equal the design at both sizes. The states with an open strip or the large filter come with their stages.
- [x] The same test on the 1280 board, with photos of both screens. Results in section 5.
- [x] Small test on the 800 board: filter drag and a full meter swing, timed. Results in section 5. No photos yet: the camera picture was black.

**Done when:** those two screens match at both sizes on the PC, and the drag is within section 5 on the 800 board.

### Stage 2: Logic, with tests first
- [x] The units marked 2 in section 4.2, used by the old screens.
- [x] The faults marked 2 in section 6.
- [x] Transverter data (`XO;`, `EX056`) is asked for at start again.
- [x] Seen on the 800 board, with its free RAM measured: 100 s with the real radio, no fault and no lost message.
- [ ] Used on the real radio by you.

**Done when:** tests pass, and the old UI works as before on the radio with those faults gone.

**Checked on 25 December, on the 1280 board with a made-up ARCI (no radio):**
- Receive, transmit, a 45 s transmission, a transmission whose end is lost, memory channels, split, the power popup, and radio off and on: 23 photographed cases, no crash.
- Settings pages open in 39 to 128 ms, macros in 87 ms, with the saved values shown.
- A macro message holds 61 characters, name and command together at most 53. 62 is refused and the editor stays open; 61 is sent and saved. ARCI's own limit on this line is 64.
- Transverter: with full heap checking on, the start and then 3,600 rounds of transverter messages in 60 s left the heap whole. **The old crash did not come back, but its cause was never found**, and this was not run on the 800 board. 28.100.000 with a 116 MHz offset shows 144.100.000.
- Static internal RAM on the 800 board is 28.8 KB lower according to the map files.

**Known and left for later:**
- At about 240 messages a second the queue to the screen fills, and a message that comes only once can be lost: XVTR stayed lit after "off". The new main screen must read the last known state again instead of trusting each message (stage 3).
- On the 1280 board the old main screen draws "M.CH" over the mode, and the M mark is too small the first time. Both go away with the old screen (stage 3).

**Still to try on the radio:** two transmissions with equal SWR, ALC and COMP; more than 10 s on a memory channel; split on a memory channel.

**Possible changes in ARCI, not needed for this plan:** answer `RM;` with all three meters, and keep the memory channel's frequency for its own `IF;` answers.

### Stage 3: New main screen
- [x] Top panel, frequency field, bottom row, F-key names and message line, in every state: receive, transmit, split, memory, CW, FM, tuning, high SWR, link lost, radio off.
- [x] The value being turned appears at the top right, replacing the popup.
- [x] Lock, on-air and no-link refusals, then the strip frame, then the AT strip with OUT, IN and TUNE. Unlike the mockup, TUNE is refused on air, except to stop the tuner. An open strip closes when the display goes dark, so a touch to wake it cannot transmit.
- [x] Every touch that exists today: PRE, ATT, PROC/CARR, NR, NB, DATA, split on and off.
- [x] Give the old Settings screen, the clock, `ui.cpp` and the parser new links. They all use the old main screen today.
- [x] Delete `ui_Screen1.cpp`, `ui_events.cpp` and `ui_power_popup.cpp`.
- [x] Delete the old passband widget, `ui_passband_scope`.

**Done when:** all main states match on the PC, meters and tuning are within section 5 on the board, no touch function from today is missing, and you have used it on the radio.

**Memory on the 800 board with the new main screen:** 128 KB of internal RAM is free and the largest block is 106 KB. 75 s of log showed no fault.

**Order changed on 25 December:** Settings (stage 6) and the choice "Meter layout: 1 large / 3 small" come next, before stages 4 and 5. Reason: you want to judge both before deciding on the smallest text, which looked a little too small on the 800 board at first sight.

### Stage 4: The other strips
- [x] Mode, AGC, NR, NB, band and typed frequency. The large frequency opens the bands, TYPE there opens the keys. Mode, band and typed frequency are refused on air, and close when a transmission starts.
- [ ] Used on the real radio by you.
- [ ] RIT, XIT, VOX, XVTR.

**Done when:** every touch area sends the command in the spec, tested on the PC and then on the radio with you.

### Stage 5: Large filter and notch
- [x] Filter strip for cut, width and shift, by tap and by knob.
- [x] Notch strip as in section 2.
- [ ] Calibrate notch position to Hz on the radio. The present 300-3000 Hz scale is an estimate.

**Done when:** dragging is within section 5 and the notch line matches what you hear.

**Validation log, stages 4 and 5 (PC only, nothing flashed):**
- Every option of every strip is tapped on the real `MainView`, and its text to the radio compared, in SSB, CW, FSK, on VFO B and from a memory channel (`model/main_view_strips.cpp`).
- LOCK, dark, dimmer, transmission, radio off and link lost each close each strip, except that AGC, NR, NB, NOTCH, FILTER and TUNER stay open on air. The level that ARCI has open is given back. A choice that the new mode does not have closes too.
- Fingers on both edges, width, shift and notch, and knobs, with three meters and with one large (`model/main_view_filter.cpp`). At 800 and 1280.
- 50 rounds of all strips take no memory and leave no object or timer. Nothing is drawn and no timer runs while a strip is only open.
- A review of the finished work found faults in what these tests did not do: a finger that is still down when the display goes dark or LOCK comes, MULTI after a finger on the notch, a level of the console behind a strip, a full send queue, and all meters moving during a pull. Each is now a test in `model/main_view_filter.cpp`, `model/main_view_knobs.cpp`, `model/main_view_strips.cpp` or `test/radio`. The rules of the strips and the filter were then broken one at a time in a copy: one of 40 goes unnoticed, the second check of LOCK behind − and +.
- **Still for the radio:** ARCI's MULTI on the levels, the old edges after a change of filter (section 9), two edges that the radio reports one after the other, the feeling of a drag, and internal RAM on the 800 board.

### Stage 6: Settings
- [x] Frame and menu; Meters, Display, Antennas, CW, Audio levels, CAT & transverter.
- [x] Macros: list, 12 key places, editor, delete question.
- [x] Main screen page with the filter shape and the meters at the top (one large or three), saved with the other settings.
- [x] Delete `ui_Screen2.cpp`, `ui_scale.h` and the old fonts.

- [x] One large meter at the top in every state, also with the AT strip open, split and a value being turned. It has its own layout since the top panel became higher (section 3.4).
- [x] A touch that wakes the display reaches no key of the settings. Open questions (restart, delete) close when the display goes dark, and the brightness row cannot make it dark.
- [ ] Seen on both boards: every page, the large meter, saved values after a restart.

**Done when:** those pages match, old saved settings load correctly, and values survive a restart.

### Stage 7: Main screen choices
- [x] Four more saved values and the full Main screen page.
- [x] Antenna touch key with its strip: the eight antennas of the server, or ANT 1 and ANT 2 with the switch off or without its answer. Those that the server does not call available are dim and say why.
- [x] F-key labels off and press + hold. With press + hold the message and LOCK stand above SPLIT, RIT and XIT.
- [x] The large filter always opens by the filter knobs and by a tap on FILTER. The setting for it (off, tap, knob or tap) was there for a day and went on 26 December.
- [x] The function words, SPLIT, RIT and XIT always answer touch. The setting that turned it off went on 26 December.
- [x] F-KEYS strip that runs macros by touch. It exists only with one large meter and F-key names off. Every key answers when the finger is lifted from it, sends `MXE1;` to `MXE6;` and closes the strip. A key without a macro sends nothing, and a macro that changes under the finger is not run. What ARCI announces of a change at a PC is taken at once, but not every ARCI does that, so each opening asks it with `MXA;` and `MXRnn;` for F1 to F6. Until all is answered the keys are dim and run nothing. After one second the strip says NO ANSWER. When the link returns all macros are asked again.

**Done when:** each choice matches its images, alone and in the two tightest combinations.

### Stage 8: Finish
- [ ] 1280 board: as close to 60 Hz as possible (wanted, not a priority). LVGL redraws at most every 33 ms today, and the panel runs at about 55 Hz by its timing. Try 16 ms with the new UI, measure a filter drag, meters and tuning, then check whether a higher pixel clock is stable. The panel supports up to 60 Hz. The newest version of its driver (2.2.1) has two sets of timing: V1 is what we use (58 MHz, about 55 Hz), V2 is 65 MHz with other porches, about 59 Hz. Find out first which version this panel is, because its start commands may differ too. The 800 board keeps 33 ms (30 fps): its panel runs at about 39 Hz by its timing, so a faster rate gains almost nothing. The setting goes in the defaults file of each board.
- [ ] Try internal draw buffers on the 800 board if memory allows. Keep them only if faster.
- [ ] One hour on each board while receiving: no memory loss, no picture shift.
- [ ] Before and after table, short validation log, PR.

## 8. How each stage is checked
1. **Unit tests** on the PC for the logic, compiled the way the present PC tests are. `idf.py test` is not set up in this project; if a test must run on the board, I ask you to run it.
2. **Image comparison** at both sizes for every state the stage covers: with the mockup for the settings and below the frequencies, with our own approved pictures above that.
3. **Drawing counts** in the simulator: changed areas and pixels for each update, held against section 5.
4. **On the 800 board:** webcam pictures and the timing log. I ask before each flash and check the board's MAC first. No simulated taps on the board, because they reach your real radio.
5. **On the 1280 board:** the same, once it is connected.

## 9. ARCI
Nothing in ARCI is required for this plan. The first change below is done on its own branch in ARCI, `feat/display-opens-adjustment`, and runs on the console since 25 December. It is not merged: turning the knob and the console's NTCH, NR, NB and CW carrier keys are **not tested on the radio yet**. The second change is not planned.

| Change | Size | Gives |
|---|---|---|
| Bare `UINF;`, `UIRL;`, `UIRS;` and `UINL;` from the display start that adjustment, as `UICG;` already does for the CW carrier | Small | MULTI turns the notch, NR or NB level after you tap it on the screen. Without it, MULTI keeps stepping the radio's own channel control, and NR and NB levels can only be opened from the console. |
| ARCI detects that the radio has stopped answering, and tells the display | Needs its own design | LINK LOST also covers the cable between ARCI and the radio |
| After `FL`, ARCI forgets the stored `SH`, `SL`, `FW` and `IS` | Small | The edges of filter B after a tap on B. ARCI can answer with those of filter A for up to 30 s today, unless the radio reports the new ones itself. |
| When the display sets `BP` while ARCI has the notch open, ARCI moves its own value too | Small | Nothing visible. ARCI keeps the old position today, and the next step of MULTI jumps back to it. The display goes around this: it closes and opens the notch in ARCI after the last value of a pull, `BPnnn;BP;UIMN0;UINF;`. With the change it can stop doing that. |
| After `BU` and `FR`, ARCI forgets the stored `DA` | Small | The right DATA after a change of band or VFO. The mode has the same question. |

The display cannot go around the rows about `FL`, `BU` and `FR`: it has no way to ask the radio itself. **Not known yet:** which of `MD`, `DA`, `SH`, `SL`, `FW` and `IS` the radio reports without a question after `FL`, `BU` and `FR`. Listen on the radio before ARCI is changed.

**Visual Scan:** the radio does not change band while it scans, and the display does not know that it scans. A tap on a band then shows the new band until the radio tells the old one.

## 10. Risks
| Risk | Handling |
|---|---|
| The code's CAT transmit pin is not on the header of the 1280 board | Settled in stage 0b, before any radio test on that board |
| Strips and settings open as a visible wipe on the 800 board (about 50 ms and up to 240 ms) | Accepted, as today. Removing it needs a second frame buffer, which risks the picture-shift fault. |
| The display runs out of internal RAM | Recorded at each stage |
| The first frequency font may not be free to publish | The frequency and all text now use the font Vernier instead, based on a public domain font. Digits made from the first font are still in the git history, from February to December 2026. That font file stays out of git. |
| Asking for transverter data at start once crashed with heap corruption | On again since stage 2. The crash did not come back in a heavy test on the 1280 board, but the cause is unknown. If it returns on the 800 board, the question is switched off again and the "DISPLAY" choice is left out. |

## 11. Answers, 25 December
1. **ARCI adjustment change:** yes, by a separate agent that follows ARCI's own rules.
2. **Transverter offset:** "ARCI" is what you use today. ARCI converts the frequency for everything, logging software included. It stays unchanged. "DISPLAY" shows the converted frequency here while the PC gets the radio's own. It stays in the menu unless the old crash returns, see section 10.
3. **1280 board:** it can be connected. See stage 0b.
4. **CAT on the 1280 board:** not wired. Tests run over USB, see stage 0b.
5. **Rotation on the 1280 board:** on, and needed. Turning the panel does not remove it.
6. **USB port of ARCI for tests:** either of the two.
