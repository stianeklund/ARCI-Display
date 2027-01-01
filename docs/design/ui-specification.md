# Display design specification

This is the design of the screen as it is built: what is on it, where it stands, what the colors mean and what a touch does. It names no products and needs no pictures. "The radio" is the transceiver, and "the console" is the control unit with knobs and keys that the display sits in and gets its data through.

The code is the final word. If this text and the code disagree, correct this text. Section 12 says where each part is in the code.

## 1. Principles

1. **The screen shows, the console controls.** Knobs, dial and keys are on the console. Touch is for what the console lacks, and as a second way.
2. **The frequency in use comes first.** Nothing covers it, and within the layout in use it never moves.
3. **Only show what the radio reports.** No invented signals, no guesses. An unknown value is shown as unknown. A spectrum is allowed when it is made from the sound really received.
4. **Nothing transmits or switches an antenna by accident.**
5. **Color carries meaning**, never decoration.
6. **Nothing jumps** between receive and transmit. Position becomes memory.
7. **Flat and quiet.** No shadows, gradients, transparency, rounded corners, slides or fades.
8. **Physical size is the limit, not pixels.** The screen is about 5 inches, seen from 15 to 30 cm. More pixels make things sharper, not more numerous.

## 2. Units and grid

One layout in logical units, always **480 high**.

| | Small screen | Wide screen |
|---|---|---|
| Pixels | 800 x 480 | 1280 x 720 |
| Scale, both ways | 1.0 | 1.5 |
| Logical width | 800 | 853.33 |

- Where two numbers are given below, the first is for the small screen and the second for the wide one.
- An edge in pixels is `round(value x scale)`. A width is the difference between two rounded edges, so that neighbors never leave a gap.
- Side margin: 16.
- The function words and the bottom row share **nine columns**, pitch 84.22 / 90.15, with 26 extra after the sixth. The bars in the columns are 16 apart.

## 3. Colors

| Name | Hex | Means |
|---|---|---|
| Background | `#000000` | Behind the frequencies, and text on amber |
| Panel | `#111317` | The panels above and below |
| Key | `#23272e` | The face of a key |
| Line | `#2e333a` | Thin dividing lines |
| Unlit | `#363b43` | Empty lamps, meter segments and tracks |
| Measure | `#1a86e8` | Measured values, and the square of the VFO in use |
| Filter | `#d46ad0` | The receive filter: its body, or the line of its outline |
| Filter shade | `#4a2c4c` | Inside the outline of the small filter |
| On | `#f2a93b` | Switched on or chosen, names that can be touched, the line of an open strip |
| Transmit | `#ff4232` | Transmit, past a limit, link lost |
| Receive | `#55d884` | Receive, and levels the operator sets |
| Value | `#ffffff` | Values, names and figures of active meters |
| Idle | `#969ca5` | The second frequency, resting meters, notes |
| Off | `#5f656e` | Off, not available, or no link |

- On a 16-bit screen each color is rounded to the nearest one it can show. Cutting the low bits turns the panels plain gray.
- In a choice where one option is OFF, a chosen OFF has the Idle color, because amber means on.

## 4. Type

| Role | Typeface | Sizes |
|---|---|---|
| Keys of a strip | Vernier Keys, bold. It is Vernier Wide made 8 % narrower, with equally thick strokes | 32 |
| Words on keys and lamps, their values, titles, names of settings, names of macros, the name of the filter | Vernier Wide, bold | 16 18 20 22 24 26 28 |
| Meters and the rest of the top panel, questions, long names | Vernier Text, bold. It is narrower than Vernier Wide | 16 18 20 22 24 28 40 |
| Notes and the messages in settings | Vernier, bold. It is a little lighter than Vernier Text | 16 18 |
| Main frequency | Vernier, bold | 82 / 90 high |
| Second frequency | The same | 48 / 52 high |
| Frequencies at the top (Waterfall LARGE) | The same, digits and point only | main 56 / 62.7 high (with one large meter the 48 / 52 of the second), second 24 / 26.7 |
| Clock | The same. Only the size 40 | 40 |
| Symbols: gear, lock, settings menu | The one of the two that is sharpest at that size | 24 28 32 |

- The font is Vernier, version 2.100, under the SIL Open Font License. Its letters and digits are based on the font Milford by Roger White, 1994, who declared it public domain. The font files, the license and `ORIGIN.md` are in `assets/fonts`.
- No place depends on the exact width of a letter: there is room for wide letters that are 3% wider.
- **Wide letters are the normal ones** for the words a finger can press and for their values. Narrow letters are for the places without room: the meters and values of the top panel. Apart from the names of macros, the keys of one row never mix them.
- **Names of macros and function words** are wide in the first size of their place. If that does not fit, the narrow letters take its place, first in the same size and then in the smaller ones. So a name gets narrow before it gets small, and small before it is cut.
- Digits of the frequency have equal width: 0.528 of the em. A point takes 0.33. The em is the height in the table divided by 0.77.
- Capitals and digits are 0.74 of the em high. So a frequency is a little lower than its height in the table, and stands on the lower edge of it.
- Text is centered on its **capital letters**, not on its line box.
- Text that does not fit first tries the smaller sizes allowed at that place. Then it is cut and ends in "…".
- Negative numbers use the true minus sign (U+2212).
- The clock always has the same width, so the seconds do not move it.
- Symbols are in the font too, at the codes U+E000 (lock) and U+E010 to U+E018 (gear, then the items of the settings menu; those of the former pages Main screen and Meters are not used). The symbols of Waterfall and Remote are drawn, not in the font. A symbol is centered in a square of its size; the middle of it is 0.365 of the size above the baseline.
- Arrows, triangles, the infinity sign, + and − are drawn, not letters.

## 5. Main screen

```
+------------------------+-------------+--------------------------+
| S                      | FILTER A    | RX/TX   clock      gear  |  top panel
| ALC                    | (its shape) |                    MUTE  |  y 0-168
| SWR                    |             |                          |
| VOX XVTR AT PROC PRE ATT NOTCH NR NB                            |  function words with lamps
+-----------------------------------------------------------------+
|                    14.195.000  [A]                              |  frequencies, on black
|                       14.200.000  B                             |  y 168-368
+-----------------------------------------------------------------+
| MODE      BAND  AGC      ANT         SPLIT  RIT  XIT            |  bottom row, y 368-442
+-----------------------------------------------------------------+
| F1      F2      F3      F4      F5      F6                       |  key names, y 442-480
+-----------------------------------------------------------------+
```

### 5.1 Meters

Every meter has **30 segments**, one for each step the radio reports, with a gap of 2. The pitch is a whole number of pixels.

| Meter | Last blue step | Figures, as a share of the bar |
|---|---|---|
| S | 15 | 1 at 0.083, 3 at 0.183, 5 at 0.283, 7 at 0.383, 9 at 0.483, 20 at 0.65, 40 at 0.85, 60 at 0.98 |
| PWR | 18 | 10 at 0.2, 25 at 0.4, 50 at 0.6, 100 at 1 |
| ALC | 21 | none |
| COMP | 22 | none |
| SWR | 15 | 1 at 0.03, 1.5 at 0.2, 2 at 0.4, 3 at 0.5, infinity at 1 |

- Lit segments up to the last blue step are blue, and lit ones after it are red. Unlit segments never show red. Figures past the limit are red too.
- **At rest** (ALC and SWR on receive): no lit segment, name and figures in Idle. **Without a link:** Off.
- **High SWR** (above 3): the letters "SWR" turn red for at least 2 seconds. No label, and nothing moves.
- No numbers beside a meter: the scale says it.

Movement, in steps of 33 ms:

| Bar | Rises | Falls |
|---|---|---|
| S, smoothing on | half of the distance each step | an eighth each step |
| S with smoothing off, PWR, SWR | at once | at once |
| ALC, COMP | at once | about a quarter of the distance in 100 ms |

Peak hold, when it is on, leaves one lit segment at the highest S or power. It falls one segment each 100 ms unless the operator sets another time. With PEP on, the mark follows the highest power sample instead of the bar.

### 5.2 Top panel with three meters (the default)

| Part | Place |
|---|---|
| Meters | names at x 16, size 22; bars x 64-334 / 64-344, height **22** |
| Tops of the bars | y 25, 52, 79 / 25.33, 52.67, 80 |
| Segment pitch | 9 / 9.33 |
| Figures | size 22; S and PWR centered at y 12.5, SWR at 113 / 114 |
| With speech processor on transmit | ALC and COMP share the second row, 15 segments each, COMP in size 20 |
| Filter | x 360 / 370, width 160 / 200. Its curve is as high as a bar and level with the third one (SWR), y 79-101 / 80-102; the figures of its edges are centered at y 66 / 67 |
| Right column | from x 546 / 596 to the margin |
| Receive mark, clock, gear | center y 20; the clock size 40, 52 from the left side of the mark; the gear 28. There is at least 9 between them |
| MUTE, only while the AF gain is 0 | amber, size 20, ends at width - 16, center y 48 |

- On receive the first row is S, on transmit PWR.
- The receive mark is a 44 x 30 frame with green "RX". On transmit it is filled red with white "TX". Without a link it is red, its text in size 20 with 15 on each side: "NO ARCI" while nothing is heard from the console, "REMOTE LOST" while the call to the radio unit is down (section 7).
- Without a link the filter, the clock and MUTE are hidden.
- Under the clock the place is empty at rest. A value being turned stands there, see 5.5.
- With Waterfall LARGE the frequency has the place of the filter's picture; the name and width of the filter stay. See 5.11.

### 5.3 Top panel with one large meter

The panel has two halves with a thin line between them, at x 391 / 432.67.

| Part | Place |
|---|---|
| Left half | x 16-376 / 16-416 |
| Right half | x 406 / 449.33 to the margin |
| S or PWR | top y 92, height **22**, pitch 12 / 13.33. Its name and figures stand above it, center y 79 |
| ALC, SWR (transmit only) | tops y 9 and 92, height 22, pitch 11 / 11.33 |
| ALC beside COMP | 15 segments each, pitch 8 / 8.67 |
| Receive mark, clock, gear | x 16, x 68, and a gear of 32 at x 344 / 384 |
| Filter (receive) | the right half up to the line before the block, about 169 / 159 wide. Its curve is level with the S bar, y 92-114, and the figures of its edges are on the line of that meter's, y 79; the bandwidth ends at the right side of the filter |
| Block beside the filter (receive) | x 604 / 637.33 to the margin, 180 / 200 wide, y 6-114. A thin line stands before it, with 14 on both sides |
| MUTE, only while the AF gain is 0 | ends 14 before the gear, on its line. With `F-KEYS` beside the gear, below that word, center y 48 |

The bar is as high as each of the three meters. Higher bars were tried (38 and 24) and took over the screen.

The block shows what the setting `Beside the filter` says. It does not answer touch. It goes whenever the filter does: on transmit, for a turned value with a track, and without a link.

- **SIGNAL** (the default): the title in Idle with `1 min` at the right, and 60 bars, one for each second, the newest at the right. Each is the highest S of its second, from y 114 up to y 41 at full scale, 5 pixels wide on 1280x720 and 3 on 800x480, one of them the gap. Blue up to S9 and red above, as on the S meter, and a dashed line in Unlit at S9. A meter that stands still repeats its value. The time stops during a transmission and goes on after it, with one empty bar between. Without a link the history is cleared. It is collected also while it is not shown.
- **LAST TX:** the title, and `POWER` and `SWR` in Idle with their values in white at the right, SWR on the line of the S bar. Before the first transmission both are a dash. The values are those of the transmission that ended last: a transmission without any power keeps the former ones.
  - Power is the highest sample: whole watts below 10 W, else in steps of 5 W. It is read from the scale of the meter (5.1), whose end is 100 W. A radio or band with another full scale is not known to the display.
  - SWR is the highest reading that stood for at least 150 ms, or the highest if none did, with one decimal, and `>3` above 3. While the tuner works it is the latest such reading that is not zero, and a tuner run that ends during a transmission starts the values over, because a run begins with a high SWR.
  - ARCI sends a meter only when it changes. A transmission that gets no SWR shows the last one sent, or a dash when that was 0 or there was none.

With Waterfall LARGE the frequency stands at the top of the right half, and the filter, ALC and SWR in the rows below it, see 5.11. There is no block.

### 5.4 The small filter

- The title is `FILTER A` or `FILTER B` with a triangle at the left, and the bandwidth at the right: `500`, or `2.6k` from 1000 Hz.
- The picture is a curve on a base line, together as high as a meter bar, **22**. The base line is inside this height, 1.5 high in Unlit, so its lower side is level with that of the bar.
- The edges are on a scale from 0 to 3600 Hz (CW 1800, AM and FM 5000). Each flank is half a cosine wave, 15.4 across (0.7 of the height), with its **middle at the edge**: half way up, the curve is as wide as the bandwidth. A flank at an end of the scale reaches past it, and the base line with it.
- The flanks of a filter narrower than 15.4 are as narrow as the filter and just meet, so it keeps its full height. Below 5 it is drawn 5 wide, so that 50 Hz is still seen.
- Both edges stand in figures **above** the curve, size 20 in Idle, centered 13 above its top. They are kept at least 10 apart and inside the ends of the scale.
- It is filled or an outline, as the operator chose (Filter style). Filled: all of it in Filter. Outline: a line of 2 along the curve in Filter, with Filter shade inside.
- A manual notch is a soft narrow cut down to the base line, which in an outline the line follows. It is wider with the wide notch, and at its top takes at most a third of the filter, so that a narrow filter stays visible. While it is turned, an amber line of 2 stands in it, from 3 above the curve.
- On transmit it is dimmed, because it has no effect: Off, and in an outline the line in Off with Key inside.
- While the listening filter is heard, all of it is of that filter: the title is `LISTEN A` or `LISTEN B`, and the radio's filter is a thin gray bracket behind the shape, 3 above it, with a leg where an end of it is on the scale. A listening filter above the scale makes it 3600 or 5000. See 6.3.

### 5.5 AF and RF gain, and the value being turned

The panel has no bars for the AF and RF gain. While the AF gain is 0 it shows the word **MUTE** (see 5.2 and 5.3), which goes while a value stands at its place.

When a knob on the console turns a value, the value shows in the top panel, and an amber line of 3 marks the edge of the panel below it. When the turning ends it goes. A changed gain shows for 2 seconds.

| Meter layout | Value with a track | Value without a track |
|---|---|---|
| Three meters | under the clock | under the clock |
| One large meter, receive | covers the right half | on the line of the filter's name, at the right edge, over the title of the block, its name right before it. The filter stays as it is, because these values change it |

The filter never changes its size while a knob is turned.

| Value | Label | Text | Kind |
|---|---|---|---|
| Transmit power | RF POWER | 50 W | track |
| Monitor level | TX MONITOR | 10 | track |
| Carrier level | CW CARRIER | 50% | track |
| Keying speed | CW SPEED | 22 WPM | track |
| Noise reduction | NR1 LEVEL, NR2 | 5, 12 ms | track |
| Noise blanker | NB LEVEL | 5 | track |
| Speech processor | PROC INPUT, PROC OUTPUT | 50 | track |
| RIT/XIT offset | RIT/XIT OFFSET | +120 Hz | track from the middle |
| Gains | AF GAIN, RF GAIN | 40, or MUTED | track |
| Edges, width, shift, notch | LOW CUT, HIGH CUT, FILTER WIDTH, IF SHIFT, NOTCH | 300 Hz | no track |
| Data mode | DATA | ON | no track |

- The label is amber, size 20 (22 with one large meter). The value is white, size 28.
- A label that does not fit beside its value is replaced by a short one, such as OFFSET.
- With one large meter on transmit, the meter that judges the value stays below it: ALC for the carrier, the monitor and the processor output, COMP for the processor input, SWR for the rest.
- With Waterfall LARGE a value has one line, and there is no amber line at the edge of the panel, see 5.11.

### 5.6 Function words

`VOX XVTR AT PROC PRE ATT NOTCH NR NB`, one in each column, text center y 147, with a lamp bar at y 163, 5 high. The bars are 78.2 / 84.1 wide with a gap of 6 between them, and 16 more after the sixth.

| State | Word | Lamp |
|---|---|---|
| On | amber | amber |
| On, but without effect now (such as PRE on transmit) | Idle | amber |
| Off | Off | Unlit |
| Not available in this mode | Off | none |
| Tuner working | red | red |

- In CW, VOX reads `BK-IN` and PROC reads `CARR`. NR and NB show which kind is on, and an automatic notch reads `A.NOTCH`.
- AT, NOTCH, NR and NB open a choice, and have a small triangle when they can be touched.
- **A word stays with its bar, with its triangle.** The gap before the triangle is 4. The size is 20. A.NOTCH has narrow letters of 18, and may reach 1 past each end of its bar.
- The room for the triangle also counts while it is hidden, so the letters keep their size when transmission starts.
- There is no TUNING label. The red lamp says it.

### 5.7 Frequencies

| Part | Key names shown on one line | Key names off |
|---|---|---|
| Main digits, top y | 194 / 187 | 200 / 186 |
| Second digits, top y | 300 / 303 | 306 / 302 |

- The main digits begin at x 122 / 123 and end at x 642.2 / 693.9. The last digit of both frequencies stands at the same x and never moves.
- **Main:** the VFO in use, white. **Second:** the other VFO, in Idle, only while split is on or always, as the operator chose. Without it its place stays empty and nothing moves. The lamp SPLIT and the second frequency change together, also on a tap that the radio has not confirmed yet. RIT is added to the frequency on receive and XIT on transmit.
- **The square,** 56 x 56 at x 660.2 / 711.9, centered on the height of the main digits, holds A or B, or M and the channel number in memory mode. It is blue on receive and red on transmit.
- The letter of the second VFO stands under the square. **In split** it has a red frame of 44 x 44 on receive, because that VFO will transmit.
- In memory mode the name of the channel takes the place of the second frequency.
- Left of the second frequency is **the message line**, amber, size 20. A message stays for 1.4 seconds. While the console is locked, a lock and `LOCK` stand there.
- **No mark under a digit** for the step of the dial. The step depends on how fast the dial is turned and is not reported, so a mark would often be under the wrong digit.
- With the radio off, only the clock, the gear and `RADIO OFF` are shown.
- With the setting Waterfall the frequencies move: SMALL has them small in one row, LARGE has them in the top panel, see 5.11.

### 5.8 Bottom row

This is the deck in two lines with headings. With the sound below the frequencies the settings can stand on one line instead, see 5.11.

Name in size 20 above its value in size 28. A value wider than its column less 6 takes 26, 24 or 22, such as the offset `+36.1M`. So two values are never closer than 8.

The texts stand in the middle of their columns, except for small shifts that keep long values apart: BAND 4 to the left, AGC and ANT 4 to the right. The lamp bars and the touch areas stay in the columns.

| Field | Value | A tap |
|---|---|---|
| MODE | the present one, with `-D` in amber while data mode is on; two columns wide | opens the choice |
| BAND, AGC | the present one | opens the choice |
| SPLIT, RIT, XIT | ON or OFF, or the offset; with a lamp bar on top | switches |
| ANT | the antenna, two columns wide | nothing, or the choice, see 5.10 |

- Names that open a choice are amber with a triangle. ANT is gray with a white value when it is only shown. As a touch key it reads ANTENNA in the normal row.
- An unknown value reads `---`.
- On transmit the triangles of MODE and BAND go. AGC keeps its triangle, because it can be changed on air.
- **Data mode** has no field of its own. The mode reads `LSB-D`, `USB-D`, `AM-D` or `FM-D`. CW, CW-R, FSK and FSK-R have no data mode, so they never have the suffix, and neither has any mode while it is not known whether data mode is on. It is switched with DATA in the mode strip, which is not there in CW and FSK.

### 5.9 Names of the console keys F1 to F6

The names of the macros stand above the keys of the console, six cells centered at x = width x (88 + 148n) / 905. A key without a macro shows its own name in Off.

| Setting | Bottom of the screen |
|---|---|
| Off | No names. The bottom row begins at y 390, the one line of 5.11 at y 434. Nothing on the screen opens the macros |
| Press (default) | One line, y 442-480, size 18 or 16 |
| Press + hold | Two lines from y 414, the pressed key in size 22 to 16, the held one in 16. The bottom row becomes one line, and SPLIT, RIT and XIT move up beside the second frequency. With Waterfall LARGE they stay in its line, see 5.11 |
| Touch key | No names, and the rest as with Off. With one large meter, a key `F-KEYS` beside the gear opens the macros |

### 5.10 Antennas

- When an antenna switch is in use **and answers**, it chooses the antenna, by name. An antenna it reports as not available is dim.
- Otherwise the choice is `ANT 1` and `ANT 2`: the two connectors of the radio itself.
- The antenna is a touch key only when the operator has chosen that. The default is to show it.
- An antenna is sent only on receive and within one second of the touch. If that fails, the message line says `NOT SWITCHED`.

### 5.11 The sound below the frequencies

Only with the client of a radio unit, whose sound the display has, and only when the setting Waterfall is SMALL or LARGE. The function words, the key names and the strips are as above. The settings below the sound stand on one line with LARGE, and with SMALL as the setting **Deck size** says.

#### SMALL: the frequencies in one row

The top panel is as above.

| Part | Small screen | Wide screen |
|---|---|---|
| Main digits, x | 16 - 320.5 | 16 - 345.8 |
| Digits, top and lower edge y | 177 - 225 | 173 - 225 |
| Square after the main digits, 36 x 36 | 329.5 - 365.5 | 354.8 - 390.8 |
| Second digits begin at | x 432.5 | x 460.5 |
| Letter of the second VFO, frame 38 x 38 | ends at width - 16 | ends at width - 16 |

- Both frequencies have the digits of the second frequency. Colors, the frame in split, the rules for when the second frequency is shown, and RIT and XIT are as in 5.7. The last digit of each never moves.
- Nine digits push the square to the right. The main frequency never begins left of x 16: with nine digits, shown or typed, its last digit gives way instead.
- **LOCK** is only the lock symbol, 24, in the middle of the gap between the square and the second frequency. Between two frequencies of nine digits there is no gap, and it takes the place of the letter in the square.
- **A message** takes the place of the second frequency for 1.4 seconds, right-aligned at width - 16, size 20, amber. The name of a memory channel stands there as well.
- The main frequency answers to touch from the function words down to y 249, from x 16 to the end of the square.
- The sound answers to touch too (below). Where its area begins above y 249, the frequency wins there.
- With press + hold, SPLIT, RIT and XIT have a row of their own at y 246. Their touch areas are y 228 - 282, and that of the frequency ends at 228.
- **Deck size** counts only here. **SLIM**, the default, puts the settings on the one line (below), with SPLIT, RIT, XIT and the offset in it, and the sound reaches down to it. **TALL** keeps the bottom row of 5.8, and the sound ends above it. With press + hold both are the same: the one line, and SPLIT, RIT and XIT in their row above the sound.

#### LARGE: the frequency in the top panel

The sound begins right below the function words. What the frequency takes the place of depends on the meter layout.

| Part | Three meters | One large meter |
|---|---|---|
| Main digits, left x | 360 / 370, lower edge 111 / 110.7 | 406 / 449.3, lower edge 59 / 58.7. The same on receive and transmit |
| Square, 34.7 x 34.7 | ends at width - 16 | ends at width - 16 |
| Second frequency | in the row of the filter's name, from x 360 / 370 | at the right end of the filter's row |
| Its letter, frame 21.3 x 21.3 | after it | ends at width - 16 |

- **FILTER**, its triangle and the width stay, without the picture. The second frequency, gray, takes their place with three meters whenever it is shown. On transmit it stays, without the red frame; beside one large meter it is not shown on transmit.
- **One large meter on transmit:** short ALC at the left and short SWR with its figures at the right of the lower row. With the processor on, COMP stands above ALC. ALC and SWR are at the same place with and without COMP.
- **A memory channel** has M and its number in the square, and its name in the place of the second frequency.
- **A message** takes the place of the second frequency, size 20 to 16. With one large meter it stands at the right of the filter's row, and on transmit in the place of ALC and COMP. SWR stays.
- **A value being turned** stands on one line: its name (the short one where room is short) and the value. With three meters in the row of the filter, and the value ends where the filter does (on 800x480, where the longest offset needs the room, just before the receive mark). With one large meter on receive in the filter's row, with a short track; one without a track leaves the filter and takes the right part, its name right before the value. On transmit it stands where COMP does, with ALC or COMP below it when that meter judges it. SWR and the frequency are never covered.
- **The lock** stands between the last digit and the square, else in the square in place of the letter.
- A typed frequency takes the place of the main one.
- **MUTE** stands where it does without the received sound, see 5.2 and 5.3, also while a value is turned.
- Nine digits may begin 16 left of the place above with three meters, and 4 right of the line between the halves with one. The square gets smaller where the digits reach it.
- The frequency answers to touch and opens the bands. A tap on the sound opens the filter choice, as FILTER does, which the second frequency can hide; it acts when the finger is lifted. Neither answers while a strip is open.
- With the radio off, `RADIO OFF` stands where it always does, and with the link lost the frequencies are gray.

#### The one line

The bottom row of LARGE, and of SMALL with Deck size SLIM, is one line, 46 high, with every setting of the key names. It begins at y 434 with Off and Touch key, at 396 with Press (right above the names) and at 368 with Press + hold.

- From left to right: mode (with `-D` as in 5.8), band, AGC, antenna, then SPLIT, RIT and XIT as words with a lamp bar.
- At the right end is the one offset of RIT and XIT, white, only when one of them is on. There is no split offset: the second frequency is on the screen in split.
- With press + hold and SMALL, SPLIT, RIT, XIT and the offset are not in the line.
- The antenna gives way first: the word `ANT:` goes, then the name is cut.
- The touch areas are 52 high and begin 8 above the line, over the lowest part of the sound.
- A strip hides the line.
- With the radio off, `RADIO OFF` stands in the middle between the top panel and the line.

#### The sound

**The sound** has x 16 to width - 16:

| Waterfall | Key names | Area y | Curve of the spectrum at its top, small / wide screen |
|---|---|---|---|
| SMALL, SLIM | Off, touch key | 235 - 431 | 41 / 62 px |
| SMALL, SLIM | Press | 235 - 393 | 41 / 62 px |
| SMALL, TALL | Off, press, touch key | 235 - 365 | 41 / 62 px |
| SMALL | Press + hold | 268 - 365 | 28 / 42 px |
| LARGE | Off, touch key | 172 - 431 | 59 / 88 px |
| LARGE | Press | 172 - 393 | 59 / 88 px |
| LARGE | Press + hold | 172 - 365 | 59 / 88 px |

The waterfall begins and ends at an even row of the screen, as its copies need it. So the curve of SMALL without press + hold is 61 px on the wide screen, and where the area ends at y 431, its last row stays black.

With SMALL TALL it ends above y 368, so a strip never covers it. Where the one line is, it ends 3 above the line, at a whole pixel. With Off, Touch key and Press that is below y 368, where a strip lies over it: nothing of the sound is drawn there while the strip is open, and the rest goes on. A finger on the covered part belongs to the strip.

| Radio | Shown |
|---|---|
| Receive | The spectrum as a curve, and below it a waterfall |
| Transmit | The same in the same colors, of the sent sound: the microphone, and in CW the radio's sound, which holds the sidetone. A line of a filter that is being changed is gray then |
| Transmit with TX waveform on | The waveform of the sent sound in the place of the curve, on black. The waterfall below it goes on |
| Off, or no link | Nothing |

- **With a listening filter** (6.3) the curve shows what is heard. The columns inside it are as ever, on a field of #161c26 from the top of the curve. The columns beside it have a gray line, #474c52, and a gray fill, #1b1d1f, on black. The edges are those of the listening filter, at the column nearest to each, and follow the knob and the finger at once. It is shown so while the speaker or the sound for the PC is FILTERED; with WIDE for both, nothing is gray. An edge outside the scale counts as at its end, so a filter wholly outside leaves all of the curve gray. The lines of the radio's filter and the CW pitch lie over both as they are. The waterfall does not change. Nothing is gray while the sound of the microphone is shown; in CW it stays as on receive, so that keying does not change it.
- **The scale** is just what the receive filter passes, from its low to its high edge, within 0 - 5000 Hz: the passband fills the width. A signal narrower than the filter takes only its part, as the scale never follows the sound. In CW there is a line at the pitch.
- **On the lower sideband the picture is mirrored**: in LSB, LSB-DATA, CW-R and FSK the 0 Hz side of the audio is at the right, as on an SDR, so that signals move the way the dial is turned and an LSB voice has its low tones at the right. The curve, the waterfall, the lines and what is gray beside the listening filter all go with it; the waveform on transmit is time and stays. FSK-R receives on the upper sideband and is not mirrored. A change of sideband empties the waterfall, as a new scale does.
- **Lines at the edges of the filter** are there only while the filter is changed: from the first change until the new scale is taken, each edge that moved stands where it now is in the old scale. An edge outside that scale, or one that has not moved, has no line. There is none when the edges become known, nor for another mode or the other filter (A or B).
- When the edges are not known or cannot be true, or the CW pitch or the middle of the CW filter is not within 300 - 1200 Hz, the scale is 0 - 3600 Hz without lines.
- The waveform changes up to 55 times a second. The curve changes once for each line of the waterfall, right after it: 30 times a second, or 15 with Speed on SLOW. With LONG it changes 15 times a second, not with the few lines of the waterfall, so that it stays lively while the radio is tuned. A new scale, a line that moves or anything else about it shows at once, and it goes on also while the waterfall stands still. It shows the peak of the last fifth of a second, so a short sound is not lost at 15 a second either. The waterfall gets 30 lines a second, each the stronger of two looks at the sound, so a short sound is not lost. With Speed on SLOW it gets 15, on receive and on transmit alike, each the strongest of four looks, and so holds twice as much of the past: in LARGE about 16 to 20 seconds instead of 8 to 10. There too a short sound is not lost, and the noise is as dark as at 30 lines.
- **Speed RAPID** gives the waterfall 60 lines a second, each a single look at the sound, so that the syllables of a voice stand apart better; it holds half as much of the past as FAST. The lines go to the screen two at a time, so that the screen is copied as often as with FAST, and the curve changes 30 times a second. The averaging takes the same time. The noise is about as dark as with FAST, without averaging up to 1 dB darker. With the finer picture of the narrow filter below there are 30 lines a second, as with FAST.
- **Speed LONG** holds over a minute, about 80 seconds in LARGE, for FT8 and other slow signals. A line comes about every quarter of a second, always with the finer picture of the narrow filter below, and is the mean of the power of its 8 looks, not the strongest: the noise is calm, a steady signal is as bright as before, and one that is there for only a part of the line is dimmer. The noise is as dark on average as at 30 lines. A part without sound, as while the microphone is shut, stays black.
- **A narrow filter** is drawn finer: with a filter of 600 Hz or less the picture has a step every 6 Hz instead of 12, from looks at the sound that are twice as long, 170 ms, and half as many. So two carriers 25 Hz apart show as two, and a weak one stands 3 dB higher above the noise. A row of the waterfall is then one look, two with Speed on slow, and there are as many rows, and the noise is as dark. It stays so until the filter is wider than 700 Hz, so that a filter turned to and fro at one width does not change it each time. When it changes, the waterfall begins empty and the noise is learned anew, as with a new scale; so it does when Speed goes to or from LONG while the filter is wide.
- A new scale empties the waterfall. So while the filter is turned, the scale changes only when the edges have rested for 300 ms.
- The scale, the filter's edges and the CW pitch are those of the receive filter on transmit too. So the waterfall goes on through PTT without being emptied.
- The waveform does not depend on the meter layout or the large filter, and begins empty each time. PTT neither opens the picture again nor makes the library draw.

#### The noise and the colors

- 0 Hz holds no sound, only what is off from zero, the radio's own offset and the rounding of the calculation. Where a scale begins there, it shows what the next step, 12 or 6 Hz, does, with the offset taken out of that too.
- Black is what lies up to 3 dB above the noise, 4 dB below it in the waterfall with the classic colors. The noise is the median of the bins in view, followed over about a second, for the radio's sound and the sent sound each on its own.
- It is followed about ten times as fast, for half a second, when the radio's AF gain changes. The same happens when the sound itself shows a change of gain (RF gain, preamp, band): the level that a fifth of the bins lie below stays more than 6 dB from the known one, on the same side, for 1 s upwards or 0.5 s downwards. Speech and keying come back sooner. This second way rests while transmitting.

| Setting | Choices, the default in bold | What it does |
|---|---|---|
| Gain | -12 to +12 dB in steps of 1, **0** | Moves the black level: at +6 dB sound shows that is 6 dB weaker |
| Contrast | 0 to 10, **5** | From black to white are 48 dB at 5, 4 dB less for each step up (28 at 10), 4 more for each down (68 at 0) |
| Averaging | **Off**, low, medium, high | Calms the noise: each bin follows its level over the lines, a new line weighing 1/2, 1/4 or 1/8 near the noise. From 4 dB above the noise, in this line or the one before, it weighs more, on the square of the way, and from 14 dB it is taken as it is: a signal keeps its brightness and leaves no long tail, and there is no step between noise and signal. It begins with the line as it is, after a new source or scale too |
| Flatten | Off, **auto**, on | Evens out the noise across the filter's passband. Auto does it in the DATA modes: LSB, USB, AM and FM with DATA |
| Noise cleaning | **Off**, low, high | Darkens the noise of the waterfall, see below |
| Speed | Rapid, **fast**, slow, long | Rapid gives the waterfall twice as many lines, slow half as many, long about 4 a second, see above |
| Colors | **Blue**, classic | Those of the waterfall. Blue goes from black over dark blue and light blue to white. Classic goes from black over dark blue, blue, pale yellow, yellow and orange to orange-red, and its black lies 7 dB lower: the noise shows as dark blue, and orange-red is as strong as white in Blue |

- Gain and contrast are relative to the noise, in both sets of colors alike. The first four count for the curve and the waterfall. Noise cleaning, Speed and Colors count only for the waterfall, and the curve is the same with either set of colors. After a change of speed what is on the screen stays where it is, new lines come at the new speed, and the noise is not learned anew. All seven are kept over a restart. Colors and Noise cleaning are chosen on the page Waterfall (8), not in the strip. The first five change the picture without emptying it; a change of colors empties the waterfall, which would else show two sorts of colors for a minute.
- **Flatten** works on the radio's sound while receiving only, between the edges of the scale, and only where these are at least 750 Hz apart. The noise of each 23 Hz is the mean of what it shows near the noise, told against the quiet of its line, so that a change of gain is not one of its shape. It is learned in about a second, settled in about three, and then followed very slowly, so speech hardly moves it, and what lies far above the noise does not count. What the noise lies above the middle one is taken off, at most 30 dB, and what lies below is lifted, at most 33 dB; where there is practically nothing, nothing is lifted. A rise narrower than 200 Hz, as of a carrier or a CW tone, is left in and stays as strong. What is outside the filter is not raised. It is learned anew after a new scale and when Flatten is switched on, which with AUTO is also when DATA is. A signal that is there then and never pauses is taken for noise until it stops.
- **Noise cleaning** works on the radio's sound, not on the microphone's. A bin that was not above the noise in the last half second, taken with its two neighbors, is darkened: by up to 6 dB at low and 12 dB at high. So a speck of noise fades, and a tone, keying and the traces of FT8 stay. What is strong passes at once. The curve stays as it is. It is best with Flatten, which gives the noise one level.

**Holding the sound** for 500 ms, in SMALL and LARGE, opens the strip WATERFALL (6.1) with the first four of these settings and Speed. A shorter touch does what a tap did. A finger that slides off does neither.

## 6. Three depths

| Depth | Where | For |
|---|---|---|
| **Turn** | In the top panel, see 5.5 | One value on a knob. Covers nothing |
| **Choose** | A strip over the bottom of the screen, y 368-480 | One choice out of a few |
| **Set up** | The whole screen | Settings and macros |

### 6.1 Strips

- An amber line of 3 on top. At the right, 112 wide, the name of the strip in amber above `CLOSE`. All of that area closes the strip.
- Up to 4 options stand in one row of keys 68 high. More stand in two rows of keys 46 high, with 4, 6 or 7 columns. The gap is 6.
- All labels of a strip have the same size: the largest of 32 to 18 that fits the longest. The names of macros are 20 to 16, each for itself. TYPE and DATA are 24.
- An extra option that is no part of the choice (DATA, TYPE) stands apart at the right, behind a line.
- An option that transmits has a red frame of 3 and stands 18 away from the others.
- A strip closes when something is chosen. NR, NB and NOTCH stay open when the choice has a level, so that it can be turned, and FILTER stays open for its edges.
- A strip closes by itself when its choice is no longer allowed: on air, locked, or the link is lost.
- WATERFALL holds settings of the display, so it stays open after a key, and the picture above it shows the change at once. It stays on air. It also closes with Waterfall off and with the radio off.

**The FILTER / MULTI knob of the console** (SHIFT/WIDTH on older fronts) works in every strip but FILTER, where it is the filter, or the listening filter while that is heard (6.3).

- WIDTH goes to the next option, from the last to the first and back. It passes options that are not available and keys without a macro. The first click counts from the chosen option.
- In NR, NB, NOTCH and AGC the option is chosen when the knob rests for 150 ms. The strip stays open, also with OFF. SHIFT turns the level of the option. A push closes the strip.
- In the others a push chooses, as a touch would. They transmit, run a macro, or change the band, the mode or the antenna, so turning alone must never do it. A push before the first click only closes the strip.
- A hold closes the strip and chooses nothing.
- In WATERFALL the knob goes over the keys as in the others. A push presses the key with the bar and the strip stays; before the first click it closes the strip. − and + of the strip are dim at their limits.
- The place of the knob is a bar of 5 at the left of the key: amber, and dark on a chosen key. It is there from the first click until a touch.

| Strip | Options |
|---|---|
| MODE | LSB USB CW CW-R FSK FSK-R AM FM, extra DATA |
| BAND | 160 80 60 40 30 20 17 15 12 10 6, extra TYPE |
| AGC | SLOW FAST OFF |
| NR | OFF NR1 NR2 |
| NB | OFF NB1 NB2 NB3 |
| TUNER | OFF ON TUNE (transmits) |
| FILTER | A B and LISTEN (6.3), with the large filter |
| NOTCH | OFF AUTO MAN WIDE, with the large filter |
| ANTENNA | 8 names, or ANT 1 and ANT 2 |
| F-KEYS | The macros of F1 to F6, in the order of the keys |
| FREQ | Digits, point, BKSP and SET |
| WATERFALL | GAIN and CONTRAST, each between − and +; AVERAGING and FLATTEN, keys that go to the next choice; SPEED, such a key too, above DEFAULTS, which sets the waterfall's colors and noise cleaning back too, see 5.11 |

AGC is not offered in FM, NOTCH not in FM and AM, and AUTO not in CW.

**Typed frequency.** With two points, or above 60000, the number is in Hz. Below 100 it is in MHz, else in kHz. The typed text takes the place of the main frequency, with an amber caret. Outside the range of the radio the message is `OUT OF RANGE`.

### 6.2 The large filter

It opens when FILTER or NOTCH is tapped, and also when a filter knob is turned. Opened by a knob it has no keys, covers the full width, and closes 2 seconds after the last turn (5 after a touch).

- The body is 18 high, at y 417-435, on a ruler with ticks and figures.
- Each edge has a line and a triangular grip below the ruler. The part being changed is amber and thicker.
- Edges are dragged. With low and high cut each edge moves alone. With width and shift, the edges change the width and the middle moves the shift.
- A touch area for a handle is at least 56 wide. Where handles are close they share the room, and an area never contains the line of another handle.
- A finger that lies still changes nothing: it must move 3 units first.
- The notch strip has − and + at the ends of the graph. The notch is an amber line with its value, and can be dragged from anywhere on the graph.
- With the waterfall SMALL or LARGE it lies in the place of the waterfall, so on the lower sideband it is mirrored like it (5.11): higher is to the left, and an edge follows the finger. − and + stay lower and higher in audio Hz, and the knobs do what they do. The small filter (5.4) is not mirrored.

| Filter | Ruler |
|---|---|
| Voice | 0-3600 Hz, 0-4200 above 3400, 0-5200 above 4000 |
| AM, FM | 0-5200 Hz |
| CW, FSK | the pitch in the middle, at least 750 Hz to both sides, in steps of 250 |

### 6.3 The listening filter

Only with the client of a radio unit. The radio's own filter stands wide, so that the waterfall shows much, and the operator hears a part of it through a filter in the sound of the display. It changes what the speaker plays and, where that is set, what the PC records over USB.

**Who hears it** is set on its own for the speaker and for the sound of the USB sound card (Settings, Audio): FILTERED or WIDE, the radio's sound as it is. As they come, the speaker is FILTERED and PC USB is WIDE, because programs for digital modes need all of it. There is one filter with one width, and both settings do nothing while LISTEN is off. The picture of the sound always gets the wide sound, and the sidetones are never filtered. The filter runs before the speaker volume, which does not change the sound for the PC; that has its own level, PC USB volume. A change fades over in 10 ms; after a time with WIDE for both, it takes 30 ms. With WIDE for both, LISTEN, the strip and the knob work as ever.

**The key LISTEN** stands in the strip FILTER, x 154-246, apart from A and B and as high as they are. Amber is on. The ruler then starts at x 262. It is there while the call to the radio unit is up, in SSB, SSB-DATA, CW, FSK and AM. FM has no listening filter.

**Places.** Each of the five mode groups has its own edges with filter A and with filter B. On or off is one switch for all of them. Both are kept over a restart.

| | |
|---|---|
| On | The radio's filter becomes the listening filter. Then the radio's is opened: low cut lowest and high cut highest, in SSB and SSB-DATA 3400 Hz unless the filter was wider before, and the listening filter ends there too (in SSB see **SSB view** below); else the widest, with the shift in the middle of 1500 Hz and in CW at the pitch |
| Off | The radio gets the listening edges back, as the nearest steps it has (of two equally near the lower). The display's filter goes when the radio has said so, or after 1 s |
| Another mode or filter, while on | The edges of that place count, and the radio is opened there. The first time in a place, as on |
| Another mode or filter, while off | A place that was opened and never got its filter back gets it now. What the operator has changed there since is kept |
| Without the call | The radio gets its filter back. The switch stays on |

**SSB view in LISTEN** (Settings, Waterfall) says how far the radio is opened in SSB, without DATA, and so how far the waterfall shows: 5 kHz as it comes, or 3.4 kHz. With 5 kHz the listening filter can be turned up to 5000 Hz, and what is heard is otherwise the same. SSB-DATA is always opened to 3400 Hz, so that the picture of FT8 does not get narrower; a radio filter wider than that before is opened to 5000 Hz in both, as ever. A change of the setting while LISTEN is on opens the radio anew at once. A high cut that was set on the radio since it was opened is left as it is, and going back to 3.4 kHz leaves the radio wide while the listening filter reaches past 3400 Hz.

- The values of a new mode or filter arrive one after another. Nothing is set until they have been asked for and have rested for 1 s.
- **The radio is opened only when the listening filter is switched on, when a place is entered and when the SSB view is changed.** A filter that is changed at the radio or the console while on is left as it is. So nothing can loop.
- Nothing is sent and nothing changes while the console is locked, the link is lost, the radio is off or it transmits. What waited is done afterwards. At most 10 commands a second.

**The knob.** While the listening filter is heard the display says `UISN3;`, every 2 s, and the console sends the knob. A strip or the settings take it as usual, and it comes back at once when they close. In the strip FILTER it stays with the listening filter. The notch stays the radio's. An older console ignores `UISN3;`: the knob then changes the radio's filter, which is heard only where it cuts into the listening filter.

| | Voice and AM | CW and FSK, width and shift |
|---|---|---|
| WIDTH | Low cut, 50 Hz a click | Width: 50 80 100 150 200 250 300 400 500 600 800 1000 1500 2000 2500 |
| SHIFT | High cut, 50 Hz a click | Center, 10 Hz a click, 2 or 5 times as much when turned fast |
| Held | SSB 300-2700, SSB-DATA 250-2750, AM 100-3000 | 500 around the pitch or the tones |

What is heard and drawn stays within 50-5000 Hz, the cuts at least 200 Hz apart and any filter at least 50 Hz wide. A finger pulls them as it pulls the radio's filter, on the same grid.

**Width and shift** are kept as they are wanted, also where the filter reaches past 50 or 5000 Hz: only what is heard and drawn is cut there, the figures of WIDTH and SHIFT are the wanted ones, and the radio gets these back. WIDTH never moves the center. SHIFT keeps the width and never jumps: a filter up to 500 Hz wide stops at an end with its width whole, a wider one goes down until its center is at 300 Hz.

**The picture** while it is heard: the small and the large filter, the figures and the names are of the listening filter. The title is `LISTEN` in the place of `FILTER`, and the radio's filter is a thin gray bracket behind, with a leg where an end of it is on the ruler. With Waterfall LARGE, without the small picture, the title and the width say it. In the large filter opened by the knob, a line `LISTEN A` stands below `WIDTH` or `SHIFT`. The curve of the sound is blue where it is heard and gray beside that (5.11); with WIDE for both it is blue throughout.

## 7. Touch rules

1. A tap on a word that is on or off **switches** it. A tap on a word with a triangle **opens** its choices.
2. **No long presses**, with one exception. They are hidden and hard to explain. Holding the sound for 500 ms opens its strip (5.11): the picture has no word of its own, and the same settings stand in Settings. − and + may be held down to repeat: after 450 ms, each 90 ms.
3. Keys act when the finger comes down. **What can transmit** (TUNE, macros) and the sound act when the finger is **lifted**, and sliding off cancels it.
4. Something new under a finger **ignores touch for 400 ms**: a strip, another page, a key that got another meaning. A double tap must never reach it.
5. What is refused looks dim but **still answers**, and says why.
6. No key works while something covers it. This also holds for the part of its touch area that reaches out from under the cover.
7. Dragging and holding send at most 10 values a second. The newest wins, and the last one is always sent.
8. A touch that ends because the screen goes dark, the console is locked, transmission starts or the link is lost ends the drag. What was not sent then is never sent later.
9. Touch areas are larger than what is seen. Most are 50 to 76 high.

| Message | When | What is refused |
|---|---|---|
| `REMOTE LOST` | The call to the radio unit is wanted but down | Everything |
| `NO ARCI` | Nothing is heard from the console | Everything |
| `LOCKED` | The console is locked | Everything |
| `ON AIR` | Transmitting or tuning | Band, mode, DATA, antenna, SPLIT, XIT, frequency, macros, TUNE |
| `TX UNKNOWN` | It is not known whether the radio transmits | The same as on air |

- A tap on TUNE while the tuner works means stop, and is allowed.
- "The link is lost" means either of the first two messages, and `REMOTE LOST` comes first. It exists only with the client of a radio unit: when a call ends with a fault or is made again after one, and when nothing is heard in a call that is up. The first try of a call is not a loss. The mark also shows when the radio was last said to be off, because that is no longer known.
- When the call is lost, or the client gives up, the message line says why, once: `NAME NOT FOUND`, `NO ANSWER`, `REJECTED`, `WRONG PASSWORD`, `RADIO UNIT HUNG UP`, `NO NETWORK` or `NOTHING HEARD`. It is not said again while the call is made again for the same reason. After a wrong password the connection is off, so there is no mark.
- **Unknown is never treated as receive.** The state is unknown after a start or a lost link until the radio has answered.

## 8. Settings

The whole screen. A menu at the left chooses a page. A page shows all its settings as two columns of names with their values, and one editor at the bottom changes the chosen one.

| Part | Place |
|---|---|
| Menu | width 212, six items of 70.7 each, symbol of 24 with its middle at x 28, name in size 18 from x 48. A line stands above Antennas and above CAT & system. A name that does not end by x 200 in wide letters takes narrow ones |
| Open item | Key background with an amber bar of 5 at the left |
| Header | 56 high, title in size 26, messages at the right |
| Columns | two, 16 apart, with a heading in capitals at y 60. Rows from y 72, 58 apart and 54 high. A page with a column of six has them 50 apart and 46 high, in both columns, one with a column of seven 43 apart and 39 high |
| Column row | name at the left and value at the right, both in size 18. The chosen row has the key background, and an amber bar while the knob is on it. An amber value is ON, a red one is a fault, a dim row cannot be changed now |
| Editor | a line at y 372, then from y 374, 104 high: name in size 20, a gray note in size 16 below it, the control at the right |
| Keys | up to 56 high, in a control of 258, or 389 for long texts, sliders and where a key would be narrower than 74; gap 4; text in size 18, four keys in 16 |

A touch anywhere on a column row chooses it. The settings open on Display after a restart, and then on the page used last; every page remembers its chosen setting. Both are kept until the next restart. A value that changes redraws only its row.

The keys of a control have the same width. Only when a text would come closer than 8 to the edges of its key does that key take the room it needs from the others. Notes beside a wide control are short.

A red `TX` or `LOST` stands in place of the word "Settings" only while it applies. There is no RX mark.

While the link is lost, the rows of the radio are dim and the header says why: `No ARCI: dim keys cannot be changed` or `Remote lost: dim keys cannot be changed`. A lost call leaves the settings of the display, of the client and of the console as they are.

| Kind of setting | Control |
|---|---|
| Two to four choices | Keys beside each other |
| A short range | −, value, +. A key is dim at its limit |
| A longer list | Arrows with the value between them |
| Brightness, a time | Slider with a large handle |

Meter segments mean "this is a reading" and are never a control.

| Page | Left column | Right column |
|---|---|---|
| Display | SCREEN: Brightness (5 to 100 %), Screen off after (5, 10, 15, 30 min, Never), Wake on transmit, VFO B, Filter style, ANT button, F-key labels | METERS: Meter layout, Beside the filter (only with one large meter, and not with Waterfall LARGE), S-meter smoothing, Peak hold, PEP peak, Peak decay (0.3 to 30 s for the whole bar) |
| Audio | TRANSMIT: FM mic gain (1 to 3), Radio USB TX, ACC2 TX audio (0 to 9) | RECEIVE: Radio USB RX, ACC2 RX audio (0 to 9). Radio USB is the radio's own USB jack |
| CW | KEYING & SPLIT: Auto filter A/B (in CW split: filter A on VFO A, B on VFO B). The display keeps this choice, and gives it to the console again when the console has started again | SIDETONE: Sidetone volume (0 to 20), CW pitch (300 to 1000 Hz, steps of 50) |
| Antennas | The antennas, Use antenna switch, on a page of its own | |
| Macros | See section 9 | |
| CAT & system | CAT: Radio link (state), AI mode, CAT polling, ARCI updates | SYSTEM: Transverter offset (off, added by the display, added by the console so that the PC gets it too), Restart display (dim on air; it needs neither the console nor the radio) |

The knob of the console: in the menu WIDTH goes through the pages, and a page opens when the knob rests for 150 ms. A push enters it at its remembered setting. WIDTH then goes through both columns, round at the ends, over all rows, also dim ones and Radio link, since only the editor tells why. SHIFT changes the setting; a refusal shows its reason. A push presses a button setting (Restart display asks first). A hold goes back to the menu, and there closes. Antennas and Macros answer `TOUCH ONLY`.

### With the client of a radio unit

Only a build with the client (`CONFIG_RRC_CLIENT`) has what follows. All other builds look as described above.

| Part | Difference |
|---|---|
| Menu | Two more items: `Waterfall` after CW, with a small waterfall display drawn in white, and `Remote` above CAT & system, with a globe. The lines stand above these two instead. The items are 53 high |
| Remote | CONNECTION: Connection, Profile, Radio unit, Connect at start. TIMING: RX jitter delay, Key delay, TX time limit |
| Waterfall | VIEW: Waterfall (OFF is `Large frequency`, SMALL is `Small frequency, sound below`, LARGE is `Frequency at the top`), Deck size (SLIM is `One line, more waterfall`, TALL is `Two lines with headings`, see 5.11), Colors (BLUE is `Noise black, signals blue and white`, CLASSIC is `Noise dark blue, signals to red`), Speed (RAPID is `About 60 rows a second`, FAST is `About 30 rows a second`, SLOW is `Twice as far back`, LONG is `Over a minute, for FT8`), TX waveform (off is `Curve on transmit`, on is `Your audio in the curve's place`), SSB view in LISTEN (6.3). SIGNAL: Gain (`Higher shows weaker sounds`), Contrast (`Higher sets signals apart`), Averaging (`Calms the noise`), Flatten (OFF and ON are `Levels received noise`, AUTO is `On in DATA modes`), Noise cleaning (OFF, LOW, HIGH: `Darkens received noise`), see 5.11. Without Waterfall SMALL Deck size is dim, with the note `Needs Waterfall SMALL`. Without Waterfall the other rows are dim too, with the note `Needs Waterfall`, all but SSB view in LISTEN, which also says how far the radio is opened for listening. A dim row keeps its value. All count when the main screen is shown again |
| Audio | THIS DISPLAY: Speaker volume (0 to 20), PC USB volume (0 to 20), Mic gain, Speaker in LISTEN, PC USB in LISTEN (6.3), Full duplex, PTT-off mute delay (0 to 500 ms in steps of 50). RADIO: FM mic gain, Radio USB RX, Radio USB TX, ACC2 RX audio, ACC2 TX audio. The left column has only what the display keeps, the right one only menus of the radio, so that the two are not taken for each other. `PC USB` is the display's own USB sound card, `Radio USB` the radio's own USB jack. PC USB volume and PC USB in LISTEN are only there with the USB sound card |
| CW | KEYING & SPLIT: Keyer speed (10 to 40 WPM, of the radio and the display), KEY jack (paddle, reverse, straight: a straight key on the dot contact), Auto filter A/B. SIDETONE: Radio volume, Radio CW pitch, Display volume (0 to 20), Display pitch (Radio: the radio's CW pitch; or 300 to 1000 Hz in steps of 50), and with the USB sound card PC USB sidetone (0 to 20) |

None of these settings exists in a build without the client. Connection, Profile and Radio unit answer SHIFT and push with `TOUCH ONLY`, so that a turn by accident cannot drop the call.

The rows of the display work without the radio and without the console, and the lock of the console does not stop them.

| Row | Control | Note in the editor |
|---|---|---|
| Connection | Off, on | What the connection does, see below. An error is red |
| Profile | Arrows; the name of the profile, or `Profile 1` to `Profile 5` | `Connection must be off` while it is on, and the row is dim |
| Radio unit | `EDIT` | The address, or `Not set up`. Dim while the connection is on |
| Connect at start | Off, on | |
| RX jitter delay | 40 to 160 ms in steps of 20 | Radio's sound, from the next connection |
| Key delay | 0 to 250 ms | Longer for an uneven network |
| TX time limit | 1 to 10 min | Releases PTT |
| Full duplex | Off, on | Hear on TX. RTP Tx mode: Continuous |
| PTT-off mute delay | 0 to 500 ms | Speaker silent after transmit. Dim while Full duplex is on |
| SSB view in LISTEN | 3.4 kHz, 5 kHz | How wide the radio opens in SSB |
| Speaker in LISTEN | FILTERED, WIDE | WIDE plays all of the radio's sound |
| PC USB in LISTEN | FILTERED, WIDE | WIDE suits FT8 and other digital modes |
| PC USB volume | 0 (off) to 20, 2.5 dB each; 20 at first, the sound as it comes | Radio's sound, from this display to the PC |
| Radio USB RX, Radio USB TX | 0 to 9 | `Menu 72: out of the radio's own USB jack`, `Menu 71: into the radio's own USB jack` |
| PC USB sidetone | 0 (off) to 20 | Level of the CW sidetone to the PC |

| Connection | Note |
|---|---|
| Off | `Not connected`, or why it ended (red), or `No address, set up the radio unit` |
| On, no call yet | `Looking up the address`, `Calling`, or what failed and that it is tried again (red) |
| In a call | `Connected, audio 16 kHz, 0.3 % lost` with the rate in use and the sound lost or late in the last minute (left out while too little is sent to judge), or why PTT was released (red) |

- A wrong password switches the connection off, and the note stays.
- Switching on without an address does nothing but the message `NO ADDRESS`.

The editor of a radio unit uses the whole screen: NAME (16 characters), ADDRESS (32), USER (32), PASSWORD (10), `CANCEL` and `SAVE`, and its own keyboard with small letters, capitals and signs.

- `SHIFT` is for one character, or until it is touched again. `BKSP` erases the character before the cursor. Among the signs its key is the space.
- Keys that the field does not take are dim: an address has no space, a user name no quotation mark.
- The password is readable only while its field is in use, and only what was typed: a stored one is stars, and stays when nothing is typed.
- A write that is refused leaves the editor open, with the message `NOT SAVED`.

### Choices for the main screen

| Setting | Choices, the default in bold |
|---|---|
| VFO B | **Split only**, always |
| Filter style | Outline, **solid** |
| ANT button | **Off** (the antenna is only shown), on |
| Meter layout | 1 large, **3 small** |
| Beside the filter | **Signal** (S meter of the last minute), last TX. Only with one large meter |
| F-key labels | Off, **press**, press + hold, touch key |
| Waterfall | **Off**, small, large. Only with the client of a radio unit |
| Deck size | **Slim**, tall. Only with the client of a radio unit, and with Waterfall small |
| TX waveform | **Off**, on. Only with the client of a radio unit, and with Waterfall |
| Gain, contrast, averaging, flatten, speed of the waterfall | See 5.11. Only with the client of a radio unit, and with Waterfall |

## 9. Macros

- The console keeps and runs the macros. The display shows, edits and starts them.
- 50 macros and 12 places: F1 to F6 pressed, and F1 to F6 held.
- The page has two views: by key, and all macros. Beside them stands how many are on no key ("3 more"), or how many there are.
- `REFRESH` asks the console for all keys and macros again, as opening the page does without a word. The known ones stay until the answers come, and the key is dim meanwhile. Then the message is `UPDATED`, or `NO ANSWER` when some or all answers are missing.
- What the console announces by itself counts at once, on the page, in the names above the keys and in the strip.
- A name has at most 31 characters, and the name and commands together at most 53, because of the length of a message.
- A new macro is only put in a place that the console has said is empty.
- The editor uses the whole screen, with its own keyboard and a picture of the F-keys to choose a place. A macro that would lose its key is named before that happens.
- Deleting asks first. The red key of the question ignores touch for 400 ms.
- A macro is not started from the screen before the console has told which macro the key has. Until then the keys are dim, and without an answer the strip reads `NO ANSWER`.

## 10. Drawing cost

These rules keep the smallest board fast. A full screen takes 135 to 240 ms there.

1. What moves all the time stays under 20,000 pixels in 33 ms on the small screen and 55,000 on the wide one.
2. Only changed digits, segments and edges are drawn again. Compare before setting a value. When only the time changes, only the clock is set anew.
3. A part that changes gives fewer than 10 changed areas. When the graphics library runs out of places for them, it draws the whole screen.
4. Bars that have a long way to go share the steps: 40 segments in one step at most, or 8 while something else moves.
5. Settings pages never scroll. They fit, or they have page keys.
6. The signal history is drawn at most once a second, only while it is shown and only where its bars changed.

The sound of 5.11 moves all over its area: the waveform about 55 times a second, at the wide screen's own rate, the curve 30 or 15 times a second, and the waterfall by 30 lines a second, or 60, or 15, or with LONG about 4. The graphics library cannot draw that fast enough. So it goes past the library, straight to the screen (`components/sound_scope`). The two never draw in the same place at once:

- Its area is black in the graphics library, and no part of the screen draws into it.
- It pauses before the library draws anything that touches its area: a change of the layout, another screen, the screensaver.
- It also pauses while the settings are shown and while the backlight is off.
- It is closed when the setting is switched off, the radio is off or the link is lost, and the library paints the area again.

## 11. Tried and rejected

Do not bring these back without a new reason.

| Idea | What was wrong |
|---|---|
| A large central meter, a tall S meter, or a thicker large meter | Took over the screen |
| Keys along the edge of the screen | An enclosure may cover them |
| Tiles, cards, boxes around everything, rounded accents | Looks like a web dashboard |
| A mode or transmit mark for each VFO | Says the same thing twice |
| Meters and frequency kept above the settings | Wastes scarce space |
| Settings as an overview with pages behind it | Too many steps to a setting |
| Settings as one list with a control in every row | Rows got too small as settings were added. Two columns and one editor replace it |
| Labels for tuning and high SWR | Noise. The red says it |
| Holding a word to reach its options | Hidden |
| Meter segments as a control | Look like a reading |
| Popups over the lower middle of the screen | Cover things and look slapped on |
| A mark under the digit the dial changes | The step is not known, see 5.7 |

## 12. Where it is in the code

| Section here | Code |
|---|---|
| 2 Units | `main/ui/theme/screen_size.h`, `main/ui/main_screen/layout.h` |
| 3 Colors | `main/ui/theme/palette.h` |
| 4 Type | `main/ui/theme/typography.h`, `tools/make_ui_fonts.py` |
| 5.1 Meters | `main/ui/main_screen/meter_marks.h`, `main/radio/meter_ballistics.*` |
| 5.2, 5.3 Top panel | `main/ui/main_screen/top_layout.h` and the `*_top.cpp` files beside it |
| 5.3 The block beside the filter | `main/ui/main_screen/beside_block.*`, `main/radio/signal_history.*`, `main/radio/last_transmission.*` |
| 5.5 Turned values | `main/radio/adjust_state.*`, `main/radio/turned_text.*` |
| 5.7 Frequencies | `main/ui/main_screen/field*.cpp`, `main/ui/widgets/frequency.*` |
| 5.11 The sound and the frequencies with it | `main/ui/main_screen/field*.cpp`, `main/ui/main_screen/large_meter_row.*`, `main/ui/main_screen/turned_line.*`, `main/ui/main_screen/layout.h`, `main/ui/main_view_sound.*`, `main/ui/main_screen/sound_strip.*`, `main/ui/widgets/hold_area.*`, `main/radio/sound_scale.*`, `components/sound_scope` |
| 6.1 Strips | `main/ui/main_screen/strip*.cpp`, `main/radio/choices.*` |
| 6.2 Large filter | `main/ui/main_screen/large_filter*.cpp`, `main/radio/filter_scale.*` |
| 6.3 Listening filter | `main/radio/listening_filter.*`, `main/ui/main_view_filter.*`, the knob in `main/ui/main_view.cpp`, the sound in `components/rrc_client` |
| 7 Touch rules | `main/radio/touch_policy.*`, `main/ui/widgets/touch_pause.h` |
| 8 Settings | `main/ui/settings/`, with the client of a radio unit also `main/remote/` |
| 9 Macros | `main/radio/macro_store.*`, `main/ui/settings/macro*` |

The simulator in `test/ui_sim` runs the same code on a PC and draws every state at both sizes. It is the quickest way to see the design.
