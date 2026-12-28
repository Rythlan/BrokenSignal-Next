# BrokenSignal NEXT

An audio player and web radio for the **Cardputer ADV**. 

Fork of MarcoRR's **BrokenSignal**, rebuilt as a PlatformIO project. Plays MP3/M4A/WAV/Opus/FLAC with rewind, streams MP3/AAC radio over HTTP/HTTPS with auto-reconnect, and adds a fullscreen player, settings menu and USB disk mode. Also carries many fixes over the original: HTTPS streams, ICY metadata stripping, a radio ring buffer with auto-reconnect, faster SD access, a custom M4A demuxer and assorted playback stability improvements.

> ⚠️ **Status:** `v1.3.0-rc1` prerelease — adds WAV, Opus and FLAC playback with rewind. More device testing pending; `v1.2.0` remains the latest stable.

<img src="./images/BS-NEXT.png" width="400" alt="BrokenSignal NEXT boot splash">

---

### What's New in this Fork

- **Settings menu** (press `M`): Configure seek/rewind step intervals, toggle WiFi power-save modes, adjust screen brightness, and choose auto screen-off timeouts.
- **USB disk mode** (press `U`): Plug the cardputer into a PC over USB-C and it shows up as a disk — copy music onto the card, eject, exit with `U`/`DEL`.
- **Blocky UI + fullscreen player**: Sharp, flat look across music, radio, WiFi and USB, plus a fullscreen player (`F`, `;`/`.` tracks, `DEL` exits).
- **Debug overlay** (press `D`): Monitor live diagnostics such as available heap space, min-heap, active codec, network buffer fill level, RSSI, system uptime.
- **HTTPS and robust AAC support**: Integrates a custom stream wrapper that enables HTTPS streaming and improves AAC stream decoding stability. Includes a Force AAC toggle (press `I`) to handle streams that do not broadcast correct MIME-type headers.
- **More formats (`v1.3.0-rc1`)**: Plays `.wav`, `.opus` and `.flac` with rewind alongside MP3/M4A.
- **PlatformIO transition**: Migrated the codebase to a PlatformIO project with a standard `platformio.ini` environment for easier building and dependency management.

---

## Features

- **Help overlay**: Press `H` at any time to open a context-aware help screen for your current mode.
- **MP3, M4A (AAC-LC), WAV, Opus and FLAC playback**: Plays native iTunes M4A files using a custom MP4 container demuxer, plus WAV, Opus and FLAC with rewind, removing the need to convert your library beforehand.
- **Web radio streaming**: Press `W` to jump to radio mode and stream your favorite web stations (MP3/AAC) over WiFi.
- **USB disk mode**: Press `U` to share the SD card with a PC over USB-C, drop files on it, eject and go back to playing.
- **Folder navigation**: Browse nested directories under `/Music/` with lazy-loading directory scans to ensure quick startups.
- **Large folder support**: Long folders are paginated into pages of 25, with a 200-entry name cache kept around the current page.
- **Six visual themes**: Switch themes instantly using keys `1` to `6`, applying cohesive styling to both the media player and radio UI.
- **Repeat modes**: Toggle between off, repeat one, or repeat all.
- **Shuffle**: Play back tracks in random order.
- **Recent tracks**: A virtual playlist showing the 10 most recently played tracks.
- **Persistent settings**: Themes, volume levels, repeat preferences, shuffle states, seek steps, power-saving options, brightness, and auto-dim timers are saved automatically to `/Music/settings.cfg`.
- **Screen off**: Turn off display power to conserve battery life while your audio continues playing in the background.

---

## Themes

| Key | Name | Palette |
|-----|------|---------|
| `1` | Neon Noir | Magenta + cyan on dark background |
| `2` | Glitch Terminal | Phosphor green CRT, amber accents |
| `3` | Corpo Chrome | Gold + chrome on dark slate |
| `4` | Miami Vice | Hot pink + turquoise on dark navy |
| `5` | Ash | Monochrome white-on-black |
| `6` | Synthwave | Orange + magenta + yellow on deep purple |

---

## Controls

### Music player

| Key | Action |
|-----|--------|
| `;` / `.` | Cursor up / down |
| `ENTER` | Open folder / Play track / Press again to stop |
| `DEL` | Back to parent folder |
| `SPACE` | Pause / Resume / Start playback if idle |
| `F` | Fullscreen player (toggle; `;`/`.` tracks, `DEL` exits) |
| `,` | Rewind (seek back) / Prev page or parent folder (if browsing and no track is active) |
| `/` | Forward (seek forward) / Next page (if browsing and no track is active) |
| `+` / `=` | Volume up |
| `-` | Volume down |
| `R` | Cycle repeat mode (off -> one -> all) |
| `S` | Toggle shuffle |
| `W` | Switch to web radio mode |
| `U` | USB disk mode (SD share) |
| `O` | Screen on / off |
| `M` | Settings menu |
| `D` | Debug overlay |
| `H` | Help overlay |
| `1`–`6` | Switch theme |

### Web radio

| Key | Action |
|-----|--------|
| `;` / `.` | Scroll up / down the station list |
| `ENTER` / `SPACE` | Play selected station / Press again to stop |
| `A` | Add station (prompts for URL and station name) |
| `X` | Remove selected station (requires confirmation) |
| `I` | Toggle Force AAC codec |
| `R` | Restart stream connection |
| `+` / `=` | Volume up |
| `-` | Volume down |
| `W` / `DEL` | Return to music player |
| `U` | USB disk mode (SD share) |
| `M` | Settings menu |
| `D` | Debug overlay |
| `O` | Screen on / off |
| `H` | Help overlay |
| `1`–`6` | Switch theme |

### WiFi overlay

If no saved network credentials are found on startup, a network selector will display automatically.

| Key | Action |
|-----|--------|
| `;` / `.` | Scroll network list |
| `ENTER` | Select network (prompts for password) |
| `DEL` | Cancel / dismiss |

### Settings menu

| Key | Action |
|-----|--------|
| `;` / `.` | Navigate options |
| `+` / `-` | Cycle values |
| `ENTER` | Toggle settings (e.g. WiFi powersave ON/OFF) |
| `M` / `DEL` | Exit and save |

**Settings options:**

| Option | Values |
|--------|--------|
| Seek step | `10s` (default) - adjustable |
| WiFi power save | ON / OFF |
| Brightness | 16 / 64 / 128 / 200 / 255 |
| Auto screen off | OFF / 15s / 30s / 60s / 120s |

---

## Hardware Requirements

- **Cardputer ADV**
- **MicroSD card**

---

## SD Card Layout

```
SD/
└── Music/
    ├── track.mp3
    ├── track.m4a
    ├── track.flac
    ├── track.wav
    ├── track.opus
    ├── settings.cfg           ← theme, volume, repeat, shuffle, seek, powersave, brightness, auto screen-off (auto-created)
    ├── _radio/
    │   ├── webradio.cfg       ← saved station list (auto-created)
    │   └── wifi.cfg           ← WiFi credentials (auto-created on first connect)
    └── Album Folder/
        ├── 01 - Track.mp3
        └── 02 - Track.m4a
```

The app handles folder trees to any depth. The system skips the `_radio/` configuration directory automatically during regular music scans. All required configuration files are generated by the software; you do not need to create them manually.

---

## Installation

### M5Launcher

Download the precompiled `.bin` from the releases section, save it to your SD card, and launch it via [M5 Launcher](https://github.com/bmorcelli/Launcher). You can also search for "BrokenSignal" directly in the online OTA repository.

### M5Burner

The build is available for direct flashing on M5Burner.

---

## Build via PlatformIO (Recommended)

### Prerequisites

Install [PlatformIO](https://platformio.org/) for your favorite editor (VS Code, CLI, etc.).

### Build and upload

```bash
platformio run --environment m5stack-stamps3
platformio run --environment m5stack-stamps3 --upload
```

Alternatively, you can build and flash the device using the integrated PlatformIO extension buttons in your IDE.

### Dependencies

Managed automatically inside `platformio.ini`:

| Library | Version |
|---------|---------|
| M5Cardputer | 1.1.1 |
| ESP8266Audio | 2.2.0 |

---

## Screenshots

<p>
  <img src="./images/screenshots/player.png" width="32%" alt="Music player">
  <img src="./images/screenshots/fullscreen.png" width="32%" alt="Fullscreen player">
  <img src="./images/screenshots/radio.png" width="32%" alt="Web radio">
</p>


---

## Recommended Stations

### 🟢 Reliable & Stable Streams

These stations utilize continuous streaming configurations that play reliably with the Cardputer's audio buffer:

| Station | Stream URL |
|---------|------------|
| **Radio Paradise (AAC/HTTPS)** | `https://stream.radioparadise.com/aac-128` *(Consistent stability and high quality)* |
| **Laut.fm Ambient (MP3/HTTP)** | `http://ambient.stream.laut.fm/ambient` *(Stable, continuous ambient stream)* |
| **Laut.fm Lofi (MP3/HTTP)** | `http://lofi.stream.laut.fm/lofi` *(Stable lofi stream)* |

---

## Radio Streaming Details

### Protocol Support

Supports HTTP and HTTPS streams with MP3 and AAC decoding. A custom stream wrapper (`AudioFileSourceHTTPSStream`) handles both protocols dynamically: it uses `WiFiClient` for standard HTTP streams and `WiFiClientSecure` for HTTPS, helping save valuable RAM overhead on unencrypted streams.

### Stability Tweaks

- **ICY Metadata Stripping**: An `Icy-MetaData: 0` header is sent with outgoing web requests, and when a server still injects metadata (`icy-metaint`), the wrapper strips those blocks so the decoder only sees audio. Stations without metadata are unaffected.
- **Graceful Reconnects**: If the network buffer empties temporarily, the wrapper returns 0 instead of immediately closing and reopening the TCP connection. This minimizes reconnect loops, reducing screen freezes and stuttering.
- **Proactive Buffering**: The `radioBuf->loop()` function runs inside the `pumpRadioAudio()` iteration to keep the RAM buffer filled in the background, separating network speeds from audio decoding routines and keeping the UI snappy.
- **5-Second Connection Timeout**: Unresponsive radio streams time out after 5 seconds instead of locking up the system indefinitely.

### Force AAC Codec

Some web radio stations serve AAC streams without defining the proper file extension. Pressing **I** in radio mode overrides auto-detection and forces all streams to be decoded as AAC instead of MP3.

---

## Technical Notes

- **M4A Playback**: The player utilizes a custom MP4 container demuxer (`AudioFileSourceM4A`) that parses the `moov` atom tree, extracts sample tables, and feeds audio frames with pre-pended ADTS headers directly to `AudioGeneratorAAC`. File durations are calculated starting from the end of the file to bypass long, sequential FAT chain walks over large `mdat` data blocks.
- **Custom HTTPS Stream**: `AudioFileSourceHTTPSStream` extends the standard `AudioFileSource` to support dynamic client allocation, ICY metadata stripping, and optimized reconnection behavior. It replaces the stock HTTP stream wrapper to provide uniform stability fixes.

---

## License

This project is licensed under the `MIT License`.

---

## Credits

- Original codebase: [MarcoRR / BrokenSignal](https://github.com/MarcoRR/BrokenSignal)
- Underlying audio engine: [earlephilhower / ESP8266Audio](https://github.com/earlephilhower/ESP8266Audio/tree/master)
- USB disk mode lifecycle adapted from [bmorcelli / M5Launcher](https://github.com/bmorcelli/Launcher) (MIT)