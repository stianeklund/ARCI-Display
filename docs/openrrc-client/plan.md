# OpenRRC client on the Waveshare display: implementation plan

Branch `openrrc-client`. Started on 27 December 2026. Finished steps are ticked in section 6.

**Goal:** the ESP32-P4 display also does the job of the RRC-1258 control unit. It calls the radio unit over WiFi and carries audio, PTT, CAT and CW (paddle, straight key, WinKeyer) with a local sidetone. The box then needs no RRC-1258 of its own.

**Given:**
- The radio unit runs OpenRRC in program mode 20, "Kenwood CAT controller". It passes CAT through unchanged by default.
- It must work both over the home network and over the internet. The main radio is at another place.
- For testing there is a second radio unit at home, with a TS-480 instead of a TS-590. It runs OpenRRC build `c6b8e32` as radio unit, in program mode 20, wired to the TS-480's COM port. By the code, mode 20 passes any CAT command through unless its filter is on, so it should work with a TS-480 too; not tried.
- STUN is not in use: OpenRRC clears the STUN server at every start. The radio unit answers to the address and port that packets come from, for the call, the sound and CAT, so the client at home should need no forwarded ports. Read in the code, not tried over the internet.
- The microphone on the display board is used for now. The hand microphone is chosen later.

**Not a goal:** the radio side, the Sunton display (ESP32-S3), other radios than the TS-590, and stock RemoteRig firmware in the radio unit.

## 1. Approach

Use OpenRRC's protocol files unchanged, and write a new, small ESP-IDF client around them.

Not chosen:
- **Port all of OpenRRC.** It would need stand-ins for the old board's Ethernet chip, SPI flash, codec and UART registers. It also brings a web server, telnet and a second settings store.
- **Rewrite the protocol.** RRC units have their own SIP dialect, and OpenRRC's tests cover it. A rewrite throws that away.

## 2. Components

| Component | Contents | May know about |
|---|---|---|
| `openrrc_core` | OpenRRC as a git submodule at a fixed commit, and a `CMakeLists.txt` with the files of section 3. No ESP-IDF calls | nothing |
| `rrc_client` | New C++: call, sockets, settings in NVS, keying and PTT inputs, CAT. Its header shows no OpenRRC types | `openrrc_core`, `board_audio`, `usb_audio` |
| `board_audio` | ES8311 and I2S, from the audio trial | ESP-IDF |
| `usb_audio` | The USB sound device of step 11, only on the ESP32-P4 | ESP-IDF |
| `main` | The display. Starts the client and shows its status | the header of `rrc_client` |

`rrc_client` never includes LVGL or anything from `main`.

### CAT
ARCI sits between the display and the radio. Its radio side gets a serial port of its own on the P4, which the client connects to the call. The display's CAT port and `uart.cpp` stay as they are.

### Tasks
Starting values, to be measured. Drawing and the display's CAT input stay on core 1. lwIP has priority 18.

| Task | Core | Priority | Work |
|---|---|---|---|
| `rrc_engine` | 0 | 17 | Woken by an event: a key contact, a packet, or the 1 ms timer while somebody keys. The only owner of SIP, radio control and keyers. Sockets that never wait |
| `rrc_audio` | 0 | 16 | I2S blocks, mixer and sidetone |
| slow work | any | 2 to 5 | DNS, NVS, logs |

### Wake for an event, never to check
A task sleeps until there is a key contact, a packet, a block of sound or a deadline. The code for pins, timers, tasks, sound, network and settings is written for ESP-IDF. Protocol and keyer logic stay OpenRRC's own files.

- **Key contacts** come in by interrupt. The first keyer tick runs at once, and a 1 ms timer runs until the keyer is at rest. OpenRRC's keyer does nothing at rest but count its clock, so that clock is set again at each wake-up.
- **No GPIO glitch filter of the chip.** The flex filter (750 ns window and threshold) got stuck on bouncing contacts: the input went dead, or keyed by itself. The interrupt reads the pin instead, and the contact is held for 5 ms after each change.
- **Writing to flash stops the tasks**, so a saved setting can disturb keying and sound. To be measured. A change is written about a second after the last one, never while PTT or a key is active, and not until both have been off for 2 s. A quiet call does not hold it back, because a call can stay up for days. If that disturbs the sound: run the program from PSRAM.

### Rules that come from how OpenRRC works
- **One keyer tick for every millisecond that passed**, also after a delay. OpenRRC's own loop only keeps a flag and loses the time (`src/app/scheduler.c`).
- **Paddle keyer and WinKeyer share one clock** (`src/app/app_keyer.c`).
- **The audio lock must be real.** OpenRRC blocks an interrupt there. Here the two sides are tasks, so it must be a lock that can nest (`src/rtp/rtp.h`, `audio_lock`).
- **No waiting in the engine.** `src/app/app_sip.c` waits for DNS and between SIP messages. The client uses states for this.
- **PTT and key are released** when the call ends, the network goes away or a task stalls. The radio unit releases a stuck key after 1 s by itself, but that is only the last resort.

### Pins for keying
On the header. On the Waveshare between two GND pins, in the same place on the 5 GHz board. Each input is closed to GND, with the pull-up of the chip.

| Waveshare | Guition | Use |
|---|---|---|
| GPIO28 | GPIO32, pin 19 | paddle, dot |
| GPIO29 | GPIO33, pin 21 | paddle, dash |
| GPIO30 | GPIO20, pin 17 | straight key |
| GPIO31 | GPIO1, pin 7 | PTT |

The Guition JC-ESP32P4-M3-DEV has Ethernet on the pins of the Waveshare. ARCI's radio side is on pin 13 (GPIO4, TX) and pin 15 (GPIO5, RX) of its header.

The PTT pin can be chosen (`RRC_PTT_PIN`). A pin with another job does not compile.

GPIO4 and GPIO5 are kept for ARCI's radio side. GPIO46 to 48 are avoided, because the chip feeds them from the supply for the SD card, which may be off.

### Sidetone
Made on the board, never from the network. Goal: less than 10 ms from key to sound. The audio trial had 40 ms of sound waiting. `board_audio` has blocks of 2 ms and two of them waiting. The 20 ms network packets are put together separately.

### Volume and sidetone settings
All can be changed while the radio is in use. The volumes are kept in NVS.

| Setting | Effect |
|---|---|
| Speaker volume | The radio's sound in the speaker, down to off. Does not change the sidetone or PC USB |
| Sidetone volume | The sidetone in the speaker, down to off. Does not change the radio's sound |
| PC USB sidetone | The sidetone in the PC's sound, down to off. Does not change the sidetone in the speaker |
| Sidetone pitch | The tone in Hz: the radio's CW pitch, or a fixed one of the display, for a radio whose menu 040 is not the pitch |
| PC USB volume | The level of the radio's sound to the PC, down to off. Does not follow the speaker volume and does not change the sidetone |

The mixer sets the levels, because the volume of the codec chip works on everything in the speaker. The chip stays at one fixed volume. Level changes are ramped, so they do not click. A volume is a step from 0 (off) to 20, 2.5 dB each.

### USB audio
The display shows up in Windows as a speaker and a microphone, for digital modes, a headset on the PC and recording. Sound only: PC programs use CAT through ARCI, and PTT comes from ARCI or a foot switch. So there is no COM port and no PTT over this USB.

- **Socket:** on the Guition, the USB-C socket "High Speed USB". On the Waveshare, P1 (4 pins, MX1.25), which goes to the P4's own USB. The USB-C socket cannot do this, it only reaches the serial chip for flashing.
- **Cable:** for the first test, a plain cable with a USB-A plug. In the finished box, a USB-C socket with ESD protection at the case wall; P1 seems to have none.
- **5 V:** P1 can power the board. By the schematic, 5 V from USB-C also reaches P1. So the 5 V wire of P1 stays open whenever USB-C is connected.
- **Format:** USB Audio Class 2, 48 kHz, 16 bit, mono in both directions, with `esp_tinyusb`. It needs no driver in Windows 10 (1703) or later. USB runs at full speed, one packet per millisecond.
- **In Windows:** the display is called "ARCI Radio". Windows may choose it as the default speaker, so choose another one for other sounds. Windows 11 may also turn on "Voice Clarity" for its microphone. Turn it off, because it changes the radio's sound.

| Sound | Speaker | USB to the PC |
|---|---|---|
| Radio | yes | yes, at the same time |
| Sidetone | yes | off at first, with its own level |

- **To the radio** goes the onboard microphone or the sound from the PC, chosen in the settings, never both.
- **If the USB cable comes out** while the PC is chosen, silence goes to the radio. It does not change to the onboard microphone by itself.
- **Speaker and PC have different clocks.** The speaker's clock leads. USB feedback corrects the sound from the PC, and the display varies how much it sends to the PC. USB must never delay the sidetone.
- **Delay:** 4 to 8 ms more in each direction (estimate), plus what the PC and the headset add. For keying, listen to the sidetone in the speaker.

## 3. Files from OpenRRC

Commit in use: `f57fa70`. 32 files, 15,824 lines. Step 6 added `app/scheduler`.

| Folder in `src` | Files |
|---|---|
| `util` | `fmt` `fw_atoi` `ipv4` `log_line` `md5` |
| `sip` | `call_history` `sip_build` `sip_digest` `sip_parse` `sip_prepare` `sip_session` `sip_tables` `sip_text` `sip_transport` |
| `rtp` | `rtp` |
| `audio` | `adpcm` `audio_coding` `audio_dsp` `audio_mixer` `tone_voice` |
| `radio` | `modes_a` `modes_b` `modes_c` `modes_d` `peer_announce` `program_modes` `radio_modes` `radioctrl` `rtp_ptt_off` |
| `keyer`, `winkeyer`, `io` | `cw_keyer`, `winkeyer`, `ptt_marker` |

The files for other radios (`modes_a` to `modes_c`, about 37 KB) are not used, but `radio_modes.c` refers to them. Leaving them out would mean changing OpenRRC.

Written new, about 1,500 to 2,500 lines (estimate): what `app_sip.c`, `app_keyer.c` and parts of `app_main.c` do in OpenRRC. This is the riskiest part, because the order of events lives there.

`src/net/stun.c` is not needed: the client sends first on all three ports, and the radio unit answers to where the packets come from. Only the router at the radio needs forwarded ports (13000 to 13002 by default). To be confirmed by the internet call in step 7.

### When something goes wrong

| | |
|---|---|
| Nothing accepted from the radio unit for 5 s | PTT and key are released and blocked, the call stays up. The one frame a second that the radio unit sends while its sound is off counts as heard, so `RRM1;` from ARCI or a switched-off audio stream is no fault |
| The radio unit has lost the call (restart) | After 5 s without sound the display asks once a second, with a BYE for an unknown call. Only a radio unit without a call answers, then the display calls again at once. A live call is left alone, so this needs no change in the radio unit. At home on 2026-12-27 sound was back 11.3 s after it stopped, 0.3 s after the answer (60 s before). With the network cable of the radio unit out for 31 s the same call went on, and the TS-480 stayed on |
| WiFi is lost | The call ends, and a new one starts when WiFi is back |
| Wrong password (403) | No more calls until the user connects again |
| Sound muted from ARCI (`RRM1;`) | Asked for again after an automatic new call, because the radio unit forgets it |
| No answer, or the name is not found | Tried again |

**No automatic new call while the old one may still be up.** The radio unit takes a new call from the same client, but on the way it sends `PS0;` and then `PS1;`, so the radio goes off and on. Seen against OpenRRC on the PC. Ways out: a change in OpenRRC, or "leave radio on" in the radio unit. Decided 2026-12-27: a change in OpenRRC for program modes 18 to 20, tried on the radio unit at home first. Passed there on 2026-12-27: the display was restarted in a call and called again after 13 s, and the TS-480 stayed on. The change also sends `RX;` when the call is restarted, so that a `TX;` from the old call does not go on; tested on the PC only, to be tried on the dummy load in step 8. Not on the main radio unit yet.

**Receive only** (`CONFIG_RRC_TRANSMIT` off, the default): PTT contact and keyer are not passed on, silence replaces the microphone, and CAT commands that transmit are taken out (`cat_guard.h`).

ARCI's radio side is UART2, TX GPIO4 and RX GPIO5, 57600 baud, as in ARCI. Not yet tried with ARCI.

### Settings and messages on the screen (step 9)

Decided:

- **All settings are made on the display's screen.** No web server: everything needed fits on the screen.
- **Five profiles,** for example the radio unit at home and the main one: name, host, user, password and the three ports (13000 to 13002, not on the screen yet). A profile without a host is empty.
- **No setting for the program mode or the audio coding.** The mode stays 20, and the radio unit decides the coding. The coding in force is shown.
- **The keyer follows the radio's CW speed and CW pitch.** It has no setting of its own for the speed. For the pitch of the display's sidetone there is one, as menu 040 of another radio than the TS-590SG is something else.
- **A wrong password stops the connection,** as before.
- A profile is selected or edited only while disconnected, so PTT cannot end up at another radio.

Common to all profiles, each a minus, a value and a plus on the screen. The `RRC_` options of the menu are only what a board with nothing stored starts with.

| Setting | Values | Holds |
|---|---|---|
| Speaker volume | 0 (off) to 20 | at once |
| Sidetone volume | 0 (off) to 20 | at once |
| PC USB sidetone | 0 (off, as at first) to 20, only with the USB sound card | at once |
| PC USB volume | 0 (off) to 20 (as at first), only with the USB sound card | at once |
| Sidetone pitch | the radio's (as at first), or 300 to 1000 Hz in steps of 50 | at once, from the next element |
| Key delay | 0 to 250 ms in steps of 10, 50 at first | at once, the paddle keyer from its next rest |
| KEY jack | paddle (as at first), paddle reversed, straight key | at once; what is keyed ends |
| Microphone gain | 0 to 42 dB in steps of 6 | at once |
| Full duplex | off (as at first), on | at once, also with PTT on |
| PTT-off mute delay | 0 (as at first) to 500 ms in steps of 50 | from the next PTT off; 0 ends a running one |
| Transmit time limit | 30 to 600 s in steps of 30 | at once |
| RX jitter delay | 40 to 160 ms in steps of 20, 60 at first | from the next call |
| Connect at start | off, on | at the next start |

The RX jitter delay is the sound that is collected before playing starts, as "Receive jitter delay" in OpenRRC. The buffer takes a third more. At 24 kHz it ends at about 100 ms, because OpenRRC holds 16 packets and these are short.

**The speaker while transmitting.** It is muted while PTT is on, and for the PTT-off mute delay after it. With Full duplex it stays on and the delay has no meaning; the radio unit sends sound during transmit only if its own "RTP Tx mode" is Continuous. A call that ends ends the mute. The display's sidetone is never muted. The transmit test (`CONFIG_RRC_TRANSMIT_TEST`) is full duplex whatever is set.

**ARCI gets the transmit time limit too**, as it limits a transmission that it commands by itself. A display with the client sends `UITLnnn;` (whole seconds, three digits, 030 to 600) when the limit is changed, when ARCI is heard (at the start, and again after `NO ARCI`), and when ARCI asks `UIPT;`, which it only does when it starts, as a restart can be too short for `NO ARCI`. A message that finds the send queue full is offered again a second later. ARCI confirms with the same message. An ARCI without the command says `?;`. The display takes no notice of either.

Pages (step 9b):

- Settings > Remote, the editor of a radio unit, and the rows that CW and audio levels get: see section 8 of `docs/design/ui-specification.md`. The screens have their own types (`main/ui/settings/remote_data.h`); `main/remote` puts them on `rrc_client.h`, the simulator on a made-up client.
- The note under Connection also says how much of the radio's sound was lost in the last minute, late packets included (`loss_window.h`); not while too little is sent to judge, as when muted.
- ARCI asks `KS;` after all its other questions, takes the speed of a knob turned at the console, and hands speed and pitch to the client, each as soon as it is known. The pitch is menu 040 of the TS-590SG.
- Status comes from `RRC_CLIENT_EVENT`; a page that opens reads it once.

Marks on the main screen (step 9c):

- `NO ARCI`: nothing is heard from ARCI. `REMOTE LOST`: the call is wanted but down, but not on its first try. REMOTE LOST comes first. While either is shown, nothing is sent to the radio for a touch.
- A short message says why, once: WRONG PASSWORD, NO ANSWER, NAME NOT FOUND, REJECTED, RADIO UNIT HUNG UP, NO NETWORK or NOTHING HEARD. A stalled connection and the transmit time limit have none yet.

### KEY jack, start check and pins (rear board rev 4S)

**Tested** on the PC (`test/rrc_client`, `test/ui_sim`) and by the user on the Guition board (2026-12-29). The rear board itself is not built, and the final pins are open.

- **KEY jack** (one row on Settings > CW over two stored settings: paddle reverse, and straight key). With a straight key, DOT is the key and DASH is ignored, as a mono plug holds it closed. The separate straight key input works with either. A change ends what is keyed, and each contact counts again only once it has been seen open.
- **Start check** (`start_check.h`): after the pull-ups and 5 ms, PTT, DOT, DASH and the straight key input must be open for 50 ms without a break. Until then the keyer does not run (no sidetone), `TX;` is dropped and the PTT contact is not followed. With a straight key, DASH is not asked. A contact still closed after 1 s is named in the log, once. Once passed, it stays passed until restart. The straight key input counts too: a key that is down at start is as much a fault.
- **Pins:** `RRC_DOT_PIN`, `RRC_DASH_PIN`, `RRC_STRAIGHT_KEY_PIN` and `RRC_PTT_PIN`. A pin with another job does not compile.

## 4. Staying in sync

**With the display**
- One repository, merged into `main` in small steps. No long-lived branch.
- `CONFIG_RRC_CLIENT`, off by default, only on the ESP32-P4.
- Component requirements must not depend on `CONFIG_` options, only on `IDF_TARGET`. `CONFIG_RRC_CLIENT` therefore chooses source files, not requirements. `main/CMakeLists.txt` now uses `CONFIG_IDF_TARGET_ESP32P4` for this and has to change.
- Each chip has its own lock file: `dependencies.lock.esp32s3` and `dependencies.lock.esp32p4`.

**With OpenRRC**
- Corrections go into OpenRRC first. Then the submodule moves to the new commit. No local changes.
- Each move: OpenRRC's own tests, a P4 build and one real call.

**Checked on the PC before a commit**, with `tools/check_builds.ps1` for the builds.
- Builds: ESP32-S3, ESP32-P4 without the client, ESP32-P4 with it.
- Tests on the PC: the display's, OpenRRC's for the files above, and the new client against OpenRRC playing the radio unit in memory.

## 5. What is known, and what is not

Measured with the audio trial, a measuring firmware that is not part of this branch, normal screen and radio data, 58 minutes:

| | |
|---|---|
| Processor | about 5 % per core |
| Internal RAM free | 235 KB, lowest 170 KB |
| Packets lost | none of about 173,650 |
| Packets too late for the 60 ms buffer | 35, about 0.7 s of sound in 13 short moments |
| Longest round trip | 193 ms |

Measured with the keying test (`sdkconfig.keying_test`). The board closes its own contacts by switching the pull resistors, and listens with its microphone. One round of 74 s with radio data on the screen:

| | |
|---|---|
| Contact to sound at the microphone | 6.4 ms on average, 5.4 to 8.4 ms, since step 7b (9.3 ms before) |
| Start of an element against the keyer's time | 0.04 ms off at most |
| Elements, also with bouncing and very short presses | all as expected |
| Wake-ups of the engine at rest | 0 in 10 s |
| Gaps in the sound | 0 |

A real paddle on the Guition works by hand (28 and 29 December 2026). These times were not measured with it.

Simulated on the PC (`test/rrc_client`): the client against the complete OpenRRC program as radio unit, with a network in memory:

| | |
|---|---|
| PTT contact to the radio | on after 2 ms, off after about 70 ms |
| The same with 5 % of the packets lost | on within 64 ms, off within 831 ms |
| Radio stops transmitting after a network cut | 2.2 s with PTT, 0.8 s with the key down |
| Length of CW elements | exact at 30 ms jitter; at 60 ms one was 4 ms off, exact with a key delay of 80 ms |
| Call of 30 minutes, clocks 100 ppm apart | at most 9 of 90,000 pieces of sound damaged |

Measured in the first real calls, 27 December 2026, with the radio unit at home over WiFi, 8 kHz, receive only. 30 minutes, hang-up, 10 s pause, 1 minute:

| | |
|---|---|
| Sound frames | 92,473 received, none lost, none too late |
| Longest pause between two frames | 220 ms. The buffer holds about 60 ms, so a pause like that may be heard; nothing was noticed by ear |
| CAT questions (`ID;`, `FA;`, `IF;`) | 925 asked, 925 answered |
| Calls dropped, keyer ticks lost, queues overflowed | none |
| Internal RAM free | 207 KB, lowest 152 KB |

The first try failed: with the factory firmware of the WiFi chip, `esp_hosted` 3.1.0 stopped receiving at the first burst of packets. `patches/apply_patches.py` corrects this. New firmware for the WiFi chip (3.1.0) would make the patch unnecessary; not tried.

The radio unit sends sound in its own `audioQ` setting. The client follows it, also when it changes, and sends back in the same one. The radio unit reads the setting only when it starts. The main radio unit is used with Linear 16 bits at 8, 12 or 16 kHz.

Risks, largest first:
1. **The new client gets the order of events wrong**, for example at PTT release. The test against OpenRRC in memory is there for this.
2. **CW over WiFi.** Key events carry a time stamp, and the radio unit plays them after a set delay of up to 250 ms. Shorter WiFi pauses should not be heard, but each event is sent only once.
3. **Sidetone delay**, or uneven keying while the screen draws.
4. **WiFi pauses.** To try: a 100 ms buffer, new firmware for the WiFi chip (it reports version 0.0.0, 3.1.0 is expected), or the 5 GHz board.
5. **Internet delay** comes on top of the WiFi pauses, so the buffer must be adjustable. How much delay there is has not been measured.
6. **The radio is at another place.** A mistake at PTT cannot be stopped by hand there. See step 8.
7. **Transmitting by CAT.** Solved in the client: `TX;` and `TX0;` from the display never go to the radio. They count as PTT, with the same release rules and time limit as the contact, and `RX;` ends them. The other commands that transmit (`TX1;`, `TX2;` for tune, `KY`, `PB`, `CA` and so on) are blocked until each has its own solution. Tried with ARCI and the TS-480 (step 8c). A key or paddle that is stuck while the link works is not limited by the client, as with a key connected to the radio itself. If the link is lost, the radio unit ends a key-down after 1 s.
8. **USB audio disturbs WiFi, screen or sidetone.** In a call, core 0 is about 19 % busy with sound both ways, and 16 % without USB (step 11b). On rare occasions the sound stops for a moment. The cause is not known. Keying with USB has not been tried.
9. **Pins.** Two serial ports, paddle, straight key and PTT need free pins on the header. Chosen: GPIO3 and GPIO2 for the display's CAT, GPIO4 and GPIO5 for ARCI's radio side. Nothing is wired yet.

If step 5 or 8 fails and cannot be repaired, the client moves to an ESP32-S3 of its own. `openrrc_core` and most of `rrc_client` can move with it.

## 6. Steps

- [x] 1. A lock file for each chip. Both boards build, and neither build changes the other file
- [x] 2. A script that builds both boards. PC tests are added with step 6
- [x] 3. `openrrc_core` builds and links for the P4: 32 files, 221 functions, 121 KB, no global variables. The Sunton build has the same size as before. Nothing of it has run on the board yet
- [x] 4. `board_audio` from the trial, with blocks of 2 ms
- [ ] 5. **Bench test, no network:** paddle to sidetone, below 10 ms and even, while the screen is busy. Passed with simulated contacts, 6.4 ms on average. A real paddle works by hand. Open: the effect of writing to flash
- [x] 6. `rrc_client` calls OpenRRC in memory on the PC
- [x] 7. **First real call, receive only:** 30 minutes with sound, correct answers to `ID;` and `IF;`, clean end and new call. Nothing is transmitted. With the radio unit at home first, then over the internet. **Passed with the radio unit at home** (`sdkconfig.call_test`). **Over the internet** to the main radio unit: passed by the user on 28 December 2026, the length of the call was not noted
- [x] 7b. **Sound at 12, 16 and 24 kHz.** The codec always runs at 48 kHz and the sound of the call is converted, so the sidetone goes on when the rate changes, and USB audio (step 11) has the 48 kHz it needs. Heard from the radio unit at home at 8, 12 and 16 kHz: 57,993 packets in 15 minutes, none lost or late, longest gap 152 ms. The display called again by itself after both restarts of the radio unit. CAT questions did not go out in that test, because a stray character at start blocked them; after the fix 85 of 85 were answered at 16 kHz. Open: 24 kHz with the real radio unit
- [ ] 8. **Transmitting into a dummy load.** First with the radio unit at home. With the main radio only when somebody is there, or it can be switched off from here in another way
  - [x] a. `TX;` by CAT ends safely when the connection is lost (risk 7), in memory
  - [x] b. **PTT and onboard microphone, at home** (`sdkconfig.transmit_test`, BOOT button as PTT). Every press keyed the TS-480 and every release ended it. The voice was good in the TX monitor, which comes back through the display's speaker if the radio unit's "RTP Tx mode" is Continuous. The monitor must be low, or it howls. Network cable of the radio unit out while transmitting: the TS-480 went to receive, the display released PTT after 5 s. Cable in after about 11 s with the button still held: same call, no transmitting until the button was released and pressed again
  - [x] c. PTT by CAT from ARCI, and the time limit, on the real radio unit (**the time limit passed** on 28 December 2026, Guition and TS-480: a contact held for 75 s, limit 1 minute; PTT was released after 60 s, the TS-480 reported RX 0.2 s later, and nothing was sent again while the contact stayed closed. PTT closed 0.2 s after the call came up did not key the radio at all, also not later: press again. **PTT by CAT passed** the same day: a test build sent `TX0;` and `RX;` to ARCI by the display's serial line, ARCI passed them on. Five transmissions; `RX;` ended three, and the TS-480 reported RX 0.2 s later. ARCI ended the other two itself after 30 and 31 s, by a limit of its own. It has since taken the limit from the display (`UITLnnn;`): with 1 minute set, one transmission by ARCI ended after 60.0 s, and ARCI got the value again after a restart. ARCI's own transmit button was not pressed; it sends the same commands, but its long press sends `TX2;`, which is blocked)
  - [x] d. **CW** (`sdkconfig.cw_test`: each press of BOOT sends "VVV TEST" by the paddle keyer and "TEST" as straight key, through simulated contacts on the real pins). Passed on the display in a call with the radio unit at home: 48 of 48 key events sent, timing error 1 ms at most, a second press stops it. **The TS-480 keys** (28 December 2026, Guition, real paddle, dummy load; the user: "works well"). It needs a 3.5 mm stereo cable from the PAD jack of the radio unit (tip, OUT2 mode = Keyer) to the KEY jack of the TS-480, and break-in (VOX in CW) on at the radio
  - [ ] e. A short cut towards the radio unit only: the display still hears it, so a held PTT transmits again when the link is back. In memory only
  - [ ] f. A real paddle and key, and WinKeyer. The paddle and the KEY jack setting passed by hand on the Guition, 29 December 2026. Open: WinKeyer
  - [x] g. The main radio (TS-590SG) over the internet, transmitting included: used by the user on 28 December 2026 with the Guition, no log
- [ ] 9. Settings and call status on the screen
  - [ ] a. **Store:** profiles and settings in NVS, and the functions the screen uses (`rrc_client.h`). Passed in memory, builds and on the board (receive only): profile, password and settings are there after a restart, connect at start calls by itself, a profile cannot be written while connected. Ten changes saved in two calls at 16 kHz lost no packets, but the speaker ran dry 3 times in each call, 2 ms each time, against none in a call without saving. Open: whether that can be heard, and saving around keying
  - [ ] b. **Pages** for the settings, and ARCI hands the client the radio's CW speed and pitch (`rrc_client_set_cw`). Passed in the simulator: the Remote page, the editor of a radio unit, the added CW and audio rows. Open: on the board, with a real connection, and that the keyer follows the radio
  - [ ] c. **Marks** on the main screen: `NO ARCI` and `REMOTE LOST`, with a message that says why. Passed in the simulator. Open: on the board
  - [x] d. **ARCI in place of the RRC-1258 cable** (28 December 2026, Guition with a spare ARCI-SMT, receive-only firmware). Both CAT ports are wired, and ARCI, the display and the radio talk to each other. Checked by the user: the VFO knob is followed by the radio and the display, a change at the radio shows on the display, about 10 minutes with sound ran well. In a 40 second log of both boards: no restart, nothing dropped on the display. ARCI logged 10 `?;` answers within 5 seconds, the last for `GC;`, and both reject the value 4 for `EX056`. Open: which radio gave these answers, buttons (none wired on the spare board), PTT
- [ ] 10. The audio board in the ARCI box
- [ ] 11. **USB audio.** Low priority: only when the steps above are done
  - [x] a. A separate test program (`test/usb_audio_board`, checked with `tools/usb_audio_check.py`): Windows finds the speaker and the microphone, sound both ways for 10 minutes without gaps. Passed on the Guition, 28 December 2026
  - [ ] b. In the display (`CONFIG_RRC_USB_AUDIO`): the PC gets the radio's sound. What the PC plays is thrown away. Tried on the Guition in calls, with receive-only firmware, 28 and 29 December 2026:
    - The sound is good in the speaker and on the PC. The sidetone reaches the PC without a delay that one notices
    - One run of 10 minutes with sound both ways had no fault. Another had one short gap, and a short run lost 13 packets. Older firmware has such gaps too
    - Core 0 is about 16 % busy without USB, 17 % when the PC records and 19 % when it plays too (`CONFIG_RRC_LOAD_TEST`). Two runs of the same firmware can differ by 3 points. At least 132 KB of internal RAM stays free
    - Keying and PTT while the PC listened over USB: passed by hand, 29 December 2026
    - Open: sidetone still below 10 ms with USB on, by measurement, and the USB cable pulled during a call
  - [ ] c. Sound from the PC to the radio. **Not made:** the firmware reads what the PC plays and throws it away (`UsbSound::block()`)
  - [ ] d. In the settings: the volume to the PC is made (PC USB volume). Open: the choice of microphone

Steps 5 and 7 decide whether the approach holds. Steps 4 and 5 do not depend on 6 and 7.

## 7. Open questions

- The display and ARCI are made for the TS-590SG. Which of their commands does a TS-480 not know? The first call needs only `ID;`, `FA;` and `IF;`. The full CAT test needs the TS-590.
- **The menu numbers (`EX`) mean something else on a TS-480**, by Kenwood's command reference: 006 is the AM step (the sidetone volume is 013, 0 to 9), 040 the SSB to CW correction (the pitch is 034, 400 to 1000 Hz), 053 the split transfer (FM mic gain is 044), and **056 the speed of the COM port**. So the display reads a wrong pitch, its rows for these change other settings of the radio, and ARCI's transverter macro (`EX05600001;`) would set the COM port to 9600 baud and cut CAT. `EX056` value 4, which both reject, is only 57600 baud.
- **The TS-480 has no AI4**, only AI0 to AI3 by the same reference. With the saved setting AI4 of the display, changes made at the radio did not arrive; with AI2 they do (28 December 2026). The TS-480 goes back to AI0 when it is switched off. Idea, not done: ARCI uses AI2 when the radio refuses AI4.
- **The TS-480 does not know `GC;`** (AGC). The display asks for it once a second until there is an answer, and each time the radio says `?;`. Harmless, not changed.
- **ARCI showed RX during a long transmission.** Its limit of 30 s also covered a PTT held at the radio, which `RX;` does not end. Corrected in ARCI, tried with the TS-480: the screen said TX for the whole 60 s. Still open there: the transmit button of ARCI, pressed to stop while PTT is held elsewhere, shows RX at once.
- What should happen to a call that is lost while the radio unit still holds it? See "When something goes wrong".
- **CW over a link that loses packets.** OpenRRC sends each key event once. In memory, with 2 % loss about half of the sequences of 24 elements lost at least one. At home nothing is expected to be lost; over the internet this has to be measured.
- **Break-in from the display.** The CAT guard blocks `VX1;` but passes `VX0;`, so VOX on the screen can turn break-in off in CW, but not on.
- Is the hand microphone dynamic or electret? Needed for step 10. Its type or model name is enough to find out.
