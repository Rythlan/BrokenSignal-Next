#include "Browser.h"
#include "Player.h"
#include "Radio.h"
#include "State.h"
#include "UI.h"
#include "UsbMsc.h"
#include <M5Cardputer.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>

// Opus/FLAC decoders need more than the Arduino loop task's default 8 KB stack.
SET_LOOP_TASK_STACK_SIZE(24 * 1024);

void setup() {
  Serial.begin(115200);

  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);

  auto cfg = M5.config();
  M5Cardputer.begin(cfg, true);
  M5Cardputer.Speaker.begin();
  M5Cardputer.Speaker.setVolume(volume);
  M5Cardputer.Display.setRotation(1);

  drawSplash("> SCANNING /MUSIC/...");

  SPI.begin(SD_CLK, SD_MISO, SD_MOSI, SD_CS);
  SPI.setFrequency(25000000); // 25mhz
  if (!SD.begin(SD_CS)) {
    drawSplash("> SD CARD ERROR - REBOOT");
    M5Cardputer.Display.setTextDatum(middle_center);
    M5Cardputer.Display.setTextColor(rgb(255, 45, 120));
    M5Cardputer.Display.drawString("INSERT CARD", SCREEN_W / 2,
                                   SCREEN_H / 2 + 32, 1);
    while (true)
      delay(1000);
  }

  output = new AudioOutputM5Speaker(&M5Cardputer.Speaker, 0);
  statusCanvas.createSprite(SCREEN_W, STATUS_H);
  headerCanvas.createSprite(SCREEN_W, HEADER_H);

  allFolders.clear();
  scanDir("/Music", "Music");
  loadRecentFromSD();
  loadSettings();
  M5Cardputer.Display.setBrightness(screenBrightness);
  lastActivityMs = millis();
  loadFolderIdx(0);

  int totalTracks =
      (int)allFolders[0].tracks.size() + (int)allFolders[0].subFolderIds.size();
  if (totalTracks == 0) {
    drawSplash("> NO FILES IN /MUSIC/");
    while (true)
      delay(1000);
  }

  delay(300);
  drawAll();
}

static void updateIdleCpu() {
  bool idle = !screenOn && !isPlaying && !radioIsPlaying && !usbMode &&
              WiFi.getMode() == WIFI_OFF;
  uint32_t cur = getCpuFrequencyMhz();
  if (idle) {
    if (cur > 80)
      setCpuFrequencyMhz(80);
  } else if (cur < 240) {
    setCpuFrequencyMhz(240);
  }
}

void loop() {
  M5Cardputer.update();
  updateIdleCpu();

  if (!usbMode) {
    if (webRadioMode)
      pumpRadioAudio();
    else
      pumpAudio();
  }

  bool anyPlaying = isPlaying || radioIsPlaying;
  delay(anyPlaying ? 1 : 10);

  if (!isScanning && M5Cardputer.Keyboard.isChange() &&
      M5Cardputer.Keyboard.isPressed()) {
    Keyboard_Class::KeysState ks = M5Cardputer.Keyboard.keysState();

    lastActivityMs = millis();

    if (!screenOn) {
      wakeScreen();
      return;
    }

    if (usbMode) {
      handleUsbInput(ks);
      return;
    }

    if (settingsMenuVisible) {
      handleSettingsInput(ks);
      return;
    }

    if (debugOverlayVisible) {
      for (auto c : ks.word)
        if (c == 'd' || c == 'D')
          toggleDebug();
      return;
    }

    if (helpVisible) {
      for (auto c : ks.word)
        if (c == 'h' || c == 'H')
          toggleHelp();
      return;
    }

    if (webRadioMode) {
      bool overlayOpen = wifiOverlayVisible || wifiPassOverlayVisible ||
                         addUrlOverlayVisible || addNameOverlayVisible ||
                         removeConfirmVisible;
      if (overlayOpen)
        handleOverlayInput(ks);
      else
        handleRadioInput(ks);
      return;
    }

    if (fullPlayerMode) {
      if (ks.del) {
        fullPlayerMode = false;
        drawAll();
        return;
      }
    } else {
      if (ks.enter)
        enterItem(selectedItem);
      if (ks.del)
        goBack();
    }

    for (auto c : ks.word) {
      switch (c) {
      case ';':
        if (fullPlayerMode) {
          stepFullTrack(-1);
        } else if (!items.empty()) {
          selectedItem =
              (selectedItem - 1 + (int)items.size()) % (int)items.size();
          drawTrackList(false);
        }
        break;
      case '.':
        if (fullPlayerMode) {
          stepFullTrack(1);
        } else if (!items.empty()) {
          selectedItem = (selectedItem + 1) % (int)items.size();
          drawTrackList(false);
        }
        break;
      case ',':
        if (fullPlayerMode) {
          if (isPlaying || isPaused)
            seekTrack(-(int)seekSeconds * 1000);
        } else if (isPlaying || isPaused) {
          seekTrack(-(int)seekSeconds * 1000);
        } else if (folderPage > 0) {
          stopAudio();
          folderPage--;
          loadFolderIdx(currentFolderIdx);
          selectedItem = 0;
          drawAll();
        } else {
          goBack();
        }
        break;
      case '/':
        if (fullPlayerMode) {
          if (isPlaying || isPaused)
            seekTrack((int)seekSeconds * 1000);
        } else if (isPlaying || isPaused) {
          seekTrack((int)seekSeconds * 1000);
        } else {
          int total = allFolders[currentFolderIdx].totalItems;
          if ((folderPage + 1) * PAGE_SIZE < total) {
            stopAudio();
            folderPage++;
            loadFolderIdx(currentFolderIdx);
            selectedItem = 0;
            drawAll();
          }
        }
        break;
      case ' ':
        if (isPlaying)
          pauseAudio();
        else if (isPaused)
          resumeAudio();
        else {
          int t = (currentTrack >= 0) ? currentTrack : -1;
          if (t < 0) {
            for (int i = 0; i < (int)items.size(); i++)
              if (!items[i].isFolder) {
                t = i;
                break;
              }
          }
          if (t >= 0)
            startTrack(t);
        }
        break;
      case '+':
      case '=':
        volume = (uint8_t)min(255, (int)volume + 10);
        M5Cardputer.Speaker.setVolume(volume);
        settingsDirty = true;
        settingsDirtyMs = millis();
        if (fullPlayerMode)
          drawFullPlayerFooter();
        else
          drawStatus();
        break;
      case '-':
        volume = (uint8_t)max(0, (int)volume - 10);
        M5Cardputer.Speaker.setVolume(volume);
        settingsDirty = true;
        settingsDirtyMs = millis();
        if (fullPlayerMode)
          drawFullPlayerFooter();
        else
          drawStatus();
        break;
      case '1':
        setTheme(0);
        break;
      case '2':
        setTheme(1);
        break;
      case '3':
        setTheme(2);
        break;
      case '4':
        setTheme(3);
        break;
      case '5':
        setTheme(4);
        break;
      case '6':
        setTheme(5);
        break;
      case 'f':
      case 'F':
        toggleFullPlayer();
        break;
      case 'r':
      case 'R':
        cycleRepeat();
        break;
      case 's':
      case 'S':
        toggleShuffle();
        break;
      case 'o':
      case 'O':
        toggleScreen();
        break;
      case 'h':
      case 'H':
        toggleHelp();
        break;
      case 'm':
      case 'M':
        enterSettingsMenu();
        return;
      case 'd':
      case 'D':
        toggleDebug();
        return;
      case 'w':
      case 'W':
        enterWebRadioMode();
        return;
      case 'u':
      case 'U':
        enterUsbMode();
        return;
      }
    }
  }

  static unsigned long lastDraw = 0;
  static unsigned long lastElapsedSec = 0xFFFFFFFFUL;
  if (screenOn && !helpVisible && !settingsMenuVisible && !toastActive &&
      millis() - lastDraw >= 500) {
    lastDraw = millis();

    if (usbMode) {
      // Refresh only when host/eject state actually changes.
      static bool lastConn = false, lastEj = false;
      bool conn = usbMscHostConnected();
      if (conn != lastConn || usbEjectedByPc != lastEj) {
        lastConn = conn;
        lastEj = usbEjectedByPc;
        drawUsbAll();
      }
    } else if (debugOverlayVisible) {
      drawDebug();
    } else if (!webRadioMode && !isScanning) {
      if (isPlaying) {
        unsigned long elapsed = pausedElapsedMs + (millis() - trackStartMs);
        if (elapsed > trackDurationMs && trackDurationMs > 0)
          elapsed = trackDurationMs;
        unsigned long sec = elapsed / 1000;
        if (sec != lastElapsedSec) {
          lastElapsedSec = sec;
          if (fullPlayerMode)
            drawFullPlayerProgress();
          else
            drawStatus();
        }
      } else {
        lastElapsedSec = 0xFFFFFFFFUL;
      }
    }
  }

  if (toastActive && millis() > toastEnd) {
    toastActive = false;
    if (screenOn && !helpVisible && !settingsMenuVisible)
      drawAll();
  }

  if (hdrMsgEnd > 0 && millis() >= hdrMsgEnd) {
    hdrMsgEnd = 0;
    if (screenOn && !helpVisible && !settingsMenuVisible) {
      if (usbMode)
        drawUsbAll();
      else if (webRadioMode)
        drawRadioHeader();
      else if (fullPlayerMode)
        drawFullPlayerFooter();
      else
        drawHeader();
    }
  }

  if (settingsDirty && !isPlaying && !isPaused &&
      millis() - settingsDirtyMs >= 2000) {
    saveSettings();
    settingsDirty = false;
  }

  if (batteryLevel < 0 || millis() - batteryLastMs >= BATTERY_INTERVAL) {
    batteryLevel = (int)min((int32_t)100, M5.Power.getBatteryLevel());
    batteryLastMs = millis();
    if (screenOn && !helpVisible && !settingsMenuVisible) {
      if (usbMode)
        drawUsbAll();
      else if (webRadioMode)
        drawRadioStatus();
      else if (fullPlayerMode)
        drawFullPlayerFooter();
      else
        drawStatus();
    }
  }

  // Battery-safe auto screen off: only when idle, never over an open
  // menu/overlay.
  if (screenOn && autoScreenOffSec > 0 && !settingsMenuVisible &&
      !helpVisible && !debugOverlayVisible && !wifiOverlayVisible &&
      !wifiPassOverlayVisible && !addUrlOverlayVisible &&
      !addNameOverlayVisible && !removeConfirmVisible &&
      millis() - lastActivityMs >= (unsigned long)autoScreenOffSec * 1000UL) {
    screenOn = false;
    M5Cardputer.Display.setBrightness(0);
  }
}