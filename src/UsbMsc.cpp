#include "UsbMsc.h"
#include "Browser.h"
#include "Player.h"
#include "Radio.h"
#include "UI.h"
#include <SD.h>
#include <device/dcd.h>
#include <esp_rom_crc.h>
#include <ff.h>
#include <string.h>
#include <tusb.h>

// keep after ff.h: FatFs defines BYTE/DWORD and renames disk_read
#include <diskio.h>

#include "esp_private/usb_phy.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/rtc_cntl_struct.h"
#include "soc/system_struct.h"
#include "soc/usb_serial_jtag_struct.h"

// USB disk mode: the SD card shows up on the PC as a disk over USB MSC.
// Lifecycle adapted from m5launcher's massStorage.cpp.

namespace {

constexpr uint8_t kUsbItfMsc = 0;
constexpr uint8_t kUsbEpOut = 0x01;
constexpr uint8_t kUsbEpIn = 0x81;
constexpr uint16_t kUsbEpSize = 64;

const tusb_desc_device_t kDeviceDescriptor = {
    sizeof(tusb_desc_device_t),
    TUSB_DESC_DEVICE,
    0x0200,
    0x00, // class/subclass/protocol are set on the interface
    0x00,
    0x00,
    CFG_TUD_ENDOINT0_SIZE,
    0x303A,
    0x1001,
    0x0100,
    0x01,
    0x02,
    0x03,
    0x01,
};

const uint8_t kConfigDescriptor[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN,
                          TUSB_DESC_CONFIG_ATT_SELF_POWERED, 500),
    TUD_MSC_DESCRIPTOR(kUsbItfMsc, 4, kUsbEpOut, kUsbEpIn, kUsbEpSize),
};

const char *kUsbStrings[] = {
    "", "BrokenSignal", "Cardputer SD", "BS-Next", "MSC",
};

usb_phy_handle_t s_usbPhy = nullptr;
TaskHandle_t s_usbTask = nullptr;

// pdrv is private in SDFS; needed for multi-sector reads (CMD18)
struct SdDrive : fs::SDFS {
  static uint8_t pdrv() { return SD.*(&SdDrive::_pdrv); }
};

bool readSectors(uint8_t *dst, uint32_t sector, uint32_t count) {
  return disk_read(SdDrive::pdrv(), dst, sector, count) == RES_OK;
}

constexpr uint32_t kSdDefaultHz = 4000000; // Arduino SD.begin() default
constexpr uint32_t kMscSdHz = 25000000;    // SD lib clamps data clock to 25 MHz
constexpr size_t kProbeSectors = 16;

// a few from the start of the card plus some spread across it
void probeSectors(uint32_t total, uint32_t out[kProbeSectors]) {
  size_t n = 0;
  for (uint32_t i = 0; i < 8 && n < kProbeSectors; ++i)
    out[n++] = i < total ? i : total - 1;
  for (uint32_t i = 1; i <= 8 && n < kProbeSectors; ++i)
    out[n++] = (uint32_t)(((uint64_t)total * i) / 9);
}

bool probeCrcs(const uint32_t sectors[kProbeSectors],
               uint32_t crcs[kProbeSectors], uint32_t total) {
  uint8_t buf[1024];
  for (size_t i = 0; i < kProbeSectors; ++i) {
    const uint32_t s = sectors[i] < total - 2 ? sectors[i] : total - 2;
    if (!readSectors(buf, s, 2))
      return false;
    crcs[i] = esp_rom_crc32_le(0, buf, sizeof(buf));
  }
  return true;
}

bool mountSdAt(uint32_t hz) {
  SD.end();
  return SD.begin(SD_CS, SPI, hz);
}

bool mountSdDefault() {
  for (int i = 0; i < 2; i++) {
    if (mountSdAt(kSdDefaultHz))
      return true;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

// try faster clocks while the card is exported, verify by rereading,
// fall back to the default clock
void raiseSdClockForMsc() {
  if (SD.sectorSize() != 512)
    return;
  const uint32_t total = SD.numSectors();
  if (total < kProbeSectors)
    return;

  uint32_t sectors[kProbeSectors], reference[kProbeSectors],
      check[kProbeSectors];
  probeSectors(total, sectors);
  if (!probeCrcs(sectors, reference, total))
    return;

  const uint32_t candidates[] = {kMscSdHz, 20000000};
  for (uint32_t hz : candidates) {
    if (hz <= kSdDefaultHz)
      continue;
    if (mountSdAt(hz) && SD.numSectors() == total &&
        probeCrcs(sectors, check, total) &&
        memcmp(reference, check, sizeof(reference)) == 0)
      return;
  }
  mountSdDefault();
}

void resetUsbDevicePeripheral() {
  REG_CLR_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_IO_MUX_RESET_DISABLE);
  REG_CLR_BIT(RTC_CNTL_USB_CONF_REG, RTC_CNTL_USB_RESET_DISABLE);
  SYSTEM.perip_clk_en0.usb_clk_en = true;
  SYSTEM.perip_rst_en0.usb_rst = 1;
  SYSTEM.perip_rst_en0.usb_rst = 0;
}

void restoreUsbSerial() {
  SYSTEM.perip_clk_en1.usb_device_clk_en = true;
  SYSTEM.perip_rst_en1.usb_device_rst = 1;
  SYSTEM.perip_rst_en1.usb_device_rst = 0;
  // hand the PHY back to the serial console
  USB_SERIAL_JTAG.conf0.phy_sel = 0;
  USB_SERIAL_JTAG.conf0.pad_pull_override = 0;
  USB_SERIAL_JTAG.conf0.dp_pullup = 1;
  USB_SERIAL_JTAG.conf0.usb_pad_enable = 1;
  RTCCNTL.usb_conf.sw_hw_usb_phy_sel = 1;
  RTCCNTL.usb_conf.sw_usb_phy_sel = 0;
  vTaskDelay(pdMS_TO_TICKS(50));
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0); // don't block writes when host isn't reading
}

void usbDeviceTask(void *param) {
  (void)param;
  while (true) {
    tud_task();
    vTaskDelay(1);
  }
}

bool beginUsb() {
  if (s_usbPhy || s_usbTask)
    return true;

  Serial.flush();
  Serial.end();

  resetUsbDevicePeripheral();
  vTaskDelay(pdMS_TO_TICKS(20));

  usb_phy_config_t phyConfig = {};
  phyConfig.controller = USB_PHY_CTRL_OTG;
  phyConfig.target = USB_PHY_TARGET_INT;
  phyConfig.otg_mode = USB_OTG_MODE_DEVICE;
  phyConfig.otg_speed = USB_PHY_SPEED_FULL;
  phyConfig.gpio_conf = nullptr;
  if (usb_new_phy(&phyConfig, &s_usbPhy) != ESP_OK) {
    s_usbPhy = nullptr;
    restoreUsbSerial();
    return false;
  }

  // no tusb_deinit in this SDK: keep the stack, just re-init the DCD
  if (!tusb_inited()) {
    if (!tusb_init()) {
      usb_del_phy(s_usbPhy);
      s_usbPhy = nullptr;
      resetUsbDevicePeripheral();
      restoreUsbSerial();
      return false;
    }
  } else {
    dcd_init(0);
    dcd_int_enable(0);
  }
  tud_connect();

  if (xTaskCreate(usbDeviceTask, "usb_msc", 4096, nullptr,
                  configMAX_PRIORITIES - 1, &s_usbTask) != pdPASS) {
    s_usbTask = nullptr;
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(30));
    dcd_int_disable(0);
    usb_del_phy(s_usbPhy);
    s_usbPhy = nullptr;
    resetUsbDevicePeripheral();
    restoreUsbSerial();
    return false;
  }
  return true;
}

void endUsb() {
  if (s_usbTask) {
    tud_disconnect();
    vTaskDelay(pdMS_TO_TICKS(30));
    vTaskDelete(s_usbTask);
    s_usbTask = nullptr;
  }
  if (tusb_inited())
    dcd_int_disable(0);
  if (s_usbPhy) {
    usb_del_phy(s_usbPhy);
    s_usbPhy = nullptr;
  }
  resetUsbDevicePeripheral();
  restoreUsbSerial();
}

void rescanLibraryAndDraw() {
  allFolders.clear();
  allFolders.shrink_to_fit();
  scanLRUCount = 0;
  folderStack.clear();
  folderPage = 0;
  currentFolderIdx = 0;
  isRecentView = false;
  scanDir("/Music", "Music");
  loadFolderIdx(0);
  drawAll();
  showHdrMsg("LIBRARY RESCANNED");
}

} // namespace

extern "C" uint8_t const *tud_descriptor_device_cb(void) {
  return reinterpret_cast<uint8_t const *>(&kDeviceDescriptor);
}

extern "C" uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
  (void)index;
  return kConfigDescriptor;
}

extern "C" uint16_t const *tud_descriptor_string_cb(uint8_t index,
                                                    uint16_t langid) {
  (void)langid;
  static uint16_t desc[32];
  uint8_t chrCount = 0;

  if (index == 0) {
    desc[1] = 0x0409;
    chrCount = 1;
  } else {
    if (index >= (sizeof(kUsbStrings) / sizeof(kUsbStrings[0])))
      return nullptr;
    const char *str = kUsbStrings[index];
    size_t n = strlen(str);
    chrCount = (uint8_t)(n < 31 ? n : 31);
    for (uint8_t i = 0; i < chrCount; ++i)
      desc[1 + i] = str[i];
  }

  desc[0] = static_cast<uint16_t>((TUSB_DESC_STRING << 8) | (2 * chrCount + 2));
  return desc;
}

extern "C" uint8_t tud_msc_get_maxlun_cb(void) { return 0; }

extern "C" void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                                   uint8_t product_id[16],
                                   uint8_t product_rev[4]) {
  (void)lun;
  memset(vendor_id, ' ', 8);
  memset(product_id, ' ', 16);
  memset(product_rev, ' ', 4);
  memcpy(vendor_id, "BS-Next", 7);
  memcpy(product_id, "Cardputer SD", 11);
  memcpy(product_rev, "1.0", 3);
}

extern "C" bool tud_msc_test_unit_ready_cb(uint8_t lun) {
  (void)lun;
  return true;
}

extern "C" void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count,
                                    uint16_t *block_size) {
  (void)lun;
  *block_count = (uint32_t)SD.numSectors();
  *block_size = (uint16_t)SD.sectorSize();
}

// PC ejected the disk: mark it safe to exit
extern "C" bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition,
                                      bool start, bool load_eject) {
  (void)lun;
  (void)power_condition;
  if (!start && load_eject)
    usbEjectedByPc = true;
  return true;
}

extern "C" bool tud_msc_is_writable_cb(uint8_t lun) {
  (void)lun;
  return true;
}

extern "C" int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16],
                                   void *buffer, uint16_t bufsize) {
  (void)buffer;
  (void)bufsize;
  switch (scsi_cmd[0]) {
  case SCSI_CMD_PREVENT_ALLOW_MEDIUM_REMOVAL:
    return 0;
  case 0x35: // SYNCHRONIZE CACHE (10)
    return 0;
  default:
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    return -1;
  }
}

// raw sector access is safe: the app never touches the SD while usbMode is on
extern "C" int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                                     void *buffer, uint32_t bufsize) {
  const uint32_t sec = SD.sectorSize();
  if (sec == 0 || sec > 512) {
    tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);
    return -1;
  }

  uint8_t sector[512];
  uint32_t sectorLba = lba + (offset / sec);
  uint32_t sectorOffset = offset % sec;
  uint32_t remaining = bufsize;
  uint8_t *dst = reinterpret_cast<uint8_t *>(buffer);

  while (remaining > 0) {
    uint32_t chunk =
        remaining < sec - sectorOffset ? remaining : sec - sectorOffset;
    uint32_t count = 1;

    if (sectorOffset == 0 && chunk == sec) {
      // Every whole sector left goes straight into the USB buffer in one read.
      count = remaining / sec;
      chunk = count * sec;
      if (!readSectors(dst, sectorLba, count)) {
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x11, 0x00);
        return -1;
      }
    } else {
      if (!SD.readRAW(sector, sectorLba)) {
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x11, 0x00);
        return -1;
      }
      memcpy(dst, sector + sectorOffset, chunk);
    }

    remaining -= chunk;
    dst += chunk;
    sectorLba += count;
    sectorOffset = 0;
  }
  return (int32_t)bufsize;
}

extern "C" int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba,
                                      uint32_t offset, uint8_t *buffer,
                                      uint32_t bufsize) {
  const uint32_t sec = SD.sectorSize();
  if (sec == 0 || sec > 512) {
    tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);
    return -1;
  }

  uint8_t sector[512];
  uint32_t sectorLba = lba + (offset / sec);
  uint32_t sectorOffset = offset % sec;
  uint32_t remaining = bufsize;
  uint8_t *src = buffer;

  while (remaining > 0) {
    uint32_t chunk =
        remaining < sec - sectorOffset ? remaining : sec - sectorOffset;

    if (sectorOffset == 0 && chunk == sec) {
      if (!SD.writeRAW(src, sectorLba)) {
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x03, 0x00);
        return -1;
      }
    } else {
      if (!SD.readRAW(sector, sectorLba)) {
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x11, 0x00);
        return -1;
      }
      memcpy(sector + sectorOffset, src, chunk);
      if (!SD.writeRAW(sector, sectorLba)) {
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x03, 0x00);
        return -1;
      }
    }

    remaining -= chunk;
    src += chunk;
    sectorLba++;
    sectorOffset = 0;
  }
  return (int32_t)bufsize;
}

void enterUsbMode() {
  if (usbMode)
    return;

  uint32_t sectors = (uint32_t)SD.numSectors();
  if (sectors == 0) {
    showHdrMsg("SD ERROR");
    return;
  }

  if (settingsDirty) {
    saveSettings(); // don't lose pending settings while the card is shared
    settingsDirty = false; // keep the loop's autosave from writing via VFS
  }

  usbModeFromRadio = webRadioMode;
  fullPlayerMode = false;
  purgeAudioPlayerMemory(); // stopAudio + free folder/items memory
  if (webRadioMode)
    stopRadioStream();
  helpVisible = false;
  settingsMenuVisible = false;
  debugOverlayVisible = false;

  raiseSdClockForMsc();
  sectors = (uint32_t)SD.numSectors();
  usbEjectedByPc = false;
  usbSdSectors = sectors;
  usbSdSectorSize = (uint16_t)SD.sectorSize();

  if (sectors == 0 || !beginUsb()) {
    mountSdDefault();
    if (usbModeFromRadio) {
      drawRadioAll();
    } else {
      rescanLibraryAndDraw();
    }
    showHdrMsg("USB ERROR");
    lastActivityMs = millis();
    return;
  }

  usbMode = true;
  drawUsbAll();
  lastActivityMs = millis();
}

void exitUsbMode() {
  if (!usbMode)
    return;

  endUsb();

  // remount drops the FAT cache so host-written files show up
  bool ok = mountSdDefault();

  usbMode = false;
  usbEjectedByPc = false;
  lastActivityMs = millis();

  if (!ok) {
    drawSplash("> SD CARD ERROR - REBOOT");
    M5Cardputer.Display.setTextDatum(middle_center);
    M5Cardputer.Display.setTextColor(rgb(255, 45, 120));
    M5Cardputer.Display.drawString("INSERT CARD", SCREEN_W / 2,
                                   SCREEN_H / 2 + 32, 1);
    while (true)
      delay(1000);
  }

  if (usbModeFromRadio) {
    drawRadioAll();
    return;
  }

  // Came from the music player: rescan so new files appear.
  rescanLibraryAndDraw();
}

void handleUsbInput(Keyboard_Class::KeysState &ks) {
  if (ks.del) {
    exitUsbMode();
    return;
  }
  for (auto c : ks.word) {
    switch (c) {
    case 'u':
    case 'U':
      exitUsbMode();
      return;
    case 'o':
    case 'O':
      toggleScreen();
      return;
    }
  }
}

bool usbMscHostConnected() { return tud_mounted(); }
