#include "Player.h"
#include "Browser.h"
#include "UI.h"

unsigned long readM4ADuration(const char *path) {
  File f = SD.open(path);
  if (!f)
    return 0;
  uint32_t fsz = f.size();

  auto r32 = [&]() -> uint32_t {
    uint8_t b[4] = {0, 0, 0, 0};
    if (f.read(b, 4) != 4)
      return 0;
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
           ((uint32_t)b[2] << 8) | b[3];
  };
  auto fcc = [](char a, char b, char c, char d) -> uint32_t {
    return ((uint32_t)(uint8_t)a << 24) | ((uint32_t)(uint8_t)b << 16) |
           ((uint32_t)(uint8_t)c << 8) | (uint8_t)d;
  };

  uint32_t moovTag = fcc('m', 'o', 'o', 'v');
  uint32_t moovStart = 0, moovLen = 0;

  if (fsz > 8) {
    f.seek(fsz - 8);
    uint32_t lastSz = r32();
    uint32_t lastTag = r32();
    if (lastTag == moovTag && lastSz >= 8 && lastSz <= fsz) {
      moovStart = fsz - lastSz + 8;
      moovLen = lastSz - 8;
    }
  }

  if (!moovLen) {
    uint32_t pos = 0;
    while (pos + 8 <= fsz) {
      f.seek(pos);
      uint32_t sz = r32();
      uint32_t tag = r32();
      if (sz < 8)
        break;
      if (tag == moovTag) {
        moovStart = pos + 8;
        moovLen = sz - 8;
        break;
      }
      pos += sz;
    }
  }

  if (!moovLen) {
    f.close();
    return 0;
  }

  uint32_t pos = moovStart;
  uint32_t end = moovStart + moovLen;
  while (pos + 8 <= end) {
    f.seek(pos);
    uint32_t sz = r32();
    uint32_t tag = r32();
    if (sz < 8)
      break;
    if (tag == fcc('m', 'v', 'h', 'd')) {
      f.seek(pos + 8);
      uint8_t version = 0;
      f.read(&version, 1);
      if (version == 0) {
        f.seek(pos + 8 + 1 + 3 + 4 + 4);
        uint32_t timescale = r32();
        uint32_t duration = r32();
        f.close();
        if (timescale == 0)
          return 0;
        return (unsigned long)((uint64_t)duration * 1000 / timescale);
      } else {
        f.seek(pos + 8 + 1 + 3 + 8 + 8);
        uint32_t timescale = r32();
        uint64_t hi = r32();
        uint64_t lo = r32();
        uint64_t duration = (hi << 32) | lo;
        f.close();
        if (timescale == 0)
          return 0;
        return (unsigned long)(duration * 1000 / timescale);
      }
    }
    pos += sz;
  }
  f.close();
  return 0;
}

unsigned long readMP3Duration(const char *path, size_t fileSize) {
  File f = SD.open(path);
  if (!f)
    return 0;

  uint32_t audioStart = 0;
  uint8_t hdr[10] = {0};
  if (f.read(hdr, 10) != 10) {
    f.close();
    return 0;
  }
  if (hdr[0] == 'I' && hdr[1] == 'D' && hdr[2] == '3') {
    uint32_t id3Size =
        ((uint32_t)(hdr[6] & 0x7F) << 21) | ((uint32_t)(hdr[7] & 0x7F) << 14) |
        ((uint32_t)(hdr[8] & 0x7F) << 7) | (uint32_t)(hdr[9] & 0x7F);
    audioStart = 10 + id3Size;
  }

  f.seek(audioStart);
  uint8_t b[4] = {0, 0, 0, 0};
  int got = f.read(b, 4);
  f.close();

  if (got != 4)
    return 0;
  if (b[0] != 0xFF || (b[1] & 0xE0) != 0xE0)
    return 0;

  static const uint16_t br1[16] = {0,   32,  40,  48,  56,  64,  80,  96,
                                   112, 128, 160, 192, 224, 256, 320, 0};
  static const uint16_t br2[16] = {0,  8,  16, 24,  32,  40,  48,  56,
                                   64, 80, 96, 112, 128, 144, 160, 0};

  uint8_t version = (b[1] >> 3) & 0x3;
  uint8_t layer = (b[1] >> 1) & 0x3;
  uint8_t brIdx = (b[2] >> 4) & 0xF;

  if (layer != 1)
    return 0;
  uint16_t bitrateKbps = (version == 3) ? br1[brIdx] : br2[brIdx];
  if (bitrateKbps == 0)
    return 0;

  uint32_t audioBytes = fileSize - audioStart;
  return (unsigned long)((uint64_t)audioBytes * 8 /
                         ((uint32_t)bitrateKbps * 1000) * 1000);
}

struct WavInfo {
  uint32_t byteRate = 0;
  uint32_t dataOffset = 0;
  uint32_t dataSize = 0;
  uint16_t blockAlign = 0;
};

static bool readWAVInfo(const char *path, WavInfo &info) {
  File f = SD.open(path);
  if (!f)
    return false;
  uint8_t h[16];
  bool haveFmt = false, haveData = false;
  if (f.read(h, 12) == 12 && memcmp(h, "RIFF", 4) == 0 &&
      memcmp(h + 8, "WAVE", 4) == 0) {
    while (f.read(h, 8) == 8) {
      uint32_t csize = (uint32_t)h[4] | ((uint32_t)h[5] << 8) |
                       ((uint32_t)h[6] << 16) | ((uint32_t)h[7] << 24);
      if (memcmp(h, "fmt ", 4) == 0) {
        if (csize >= 16 && f.read(h, 16) == 16) {
          info.byteRate = (uint32_t)h[8] | ((uint32_t)h[9] << 8) |
                          ((uint32_t)h[10] << 16) | ((uint32_t)h[11] << 24);
          info.blockAlign = (uint16_t)h[12] | ((uint16_t)h[13] << 8);
          haveFmt = true;
        }
        if (csize > 16)
          f.seek(f.position() + (csize - 16));
        if (csize & 1)
          f.seek(f.position() + 1);
      } else if (memcmp(h, "data", 4) == 0) {
        info.dataOffset = f.position();
        info.dataSize = csize;
        haveData = true;
        break;
      } else {
        f.seek(f.position() + csize);
        if (csize & 1)
          f.seek(f.position() + 1);
      }
    }
  }
  f.close();
  return haveFmt && haveData && info.byteRate != 0 && info.dataSize != 0 &&
         info.dataSize != 0xFFFFFFFF;
}

static unsigned long readWAVDuration(const char *path) {
  WavInfo info;
  if (!readWAVInfo(path, info))
    return 0;
  return (unsigned long)((uint64_t)info.dataSize * 1000 / info.byteRate);
}

class SeekableWAV : public AudioGeneratorWAV {
public:
  void setRemaining(uint32_t n) { availBytes = n; }
};

struct FlacInfo {
  uint32_t sampleRate = 0;
  uint64_t totalSamples = 0;
  uint8_t channels = 0;
  uint8_t bitsPerSample = 0;
};

static bool readFLACInfo(const char *path, FlacInfo &info) {
  File f = SD.open(path);
  if (!f)
    return false;
  uint32_t pos = 0;
  uint8_t h[10];
  if (f.read(h, 10) == 10 && memcmp(h, "ID3", 3) == 0)
    pos = 10 + (((uint32_t)(h[6] & 0x7F) << 21) |
                ((uint32_t)(h[7] & 0x7F) << 14) |
                ((uint32_t)(h[8] & 0x7F) << 7) | (h[9] & 0x7F));
  bool ok = f.seek(pos);
  uint8_t b[4];
  uint8_t si[34];
  if (ok)
    ok = f.read(b, 4) == 4 && memcmp(b, "fLaC", 4) == 0;
  if (ok)
    ok = f.read(b, 4) == 4 && (b[0] & 0x7F) == 0;
  if (ok) {
    uint32_t len = ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
    ok = len >= 34 && f.read(si, 34) == 34;
  }
  f.close();
  if (!ok)
    return false;

  info.sampleRate = ((uint32_t)si[10] << 12) | ((uint32_t)si[11] << 4) |
                    (si[12] >> 4);
  info.channels = (uint8_t)(((si[12] >> 1) & 0x07) + 1);
  info.bitsPerSample = (uint8_t)((((si[12] & 0x01) << 4) | (si[13] >> 4)) + 1);
  info.totalSamples = ((uint64_t)(si[13] & 0x0F) << 32) |
                      ((uint64_t)si[14] << 24) | ((uint64_t)si[15] << 16) |
                      ((uint64_t)si[16] << 8) | si[17];
  return info.sampleRate > 0 && info.channels >= 1 && info.channels <= 8 &&
         info.bitsPerSample >= 4 && info.bitsPerSample <= 32;
}

static unsigned long readFLACDuration(const char *path) {
  FlacInfo info;
  if (!readFLACInfo(path, info) || info.totalSamples == 0)
    return 0;
  uint64_t dur = info.totalSamples * 1000ULL / info.sampleRate;
  return (dur > 0 && dur < 12ULL * 3600 * 1000) ? (unsigned long)dur : 0;
}

class SeekableFLAC : public AudioGeneratorFLAC {
public:
  FlacInfo info;
  bool seekMs(unsigned long ms) {
    if (!flac || !output || info.sampleRate == 0)
      return false;
    if (!FLAC__stream_decoder_process_until_end_of_metadata(flac))
      return false;
    uint64_t target = (uint64_t)ms * info.sampleRate / 1000;
    if (info.totalSamples > 0 && target >= info.totalSamples)
      target = info.totalSamples - 1;
    if (!FLAC__stream_decoder_seek_absolute(flac, target))
      return false;
    channels = info.channels;
    sampleRate = info.sampleRate;
    bitsPerSample = info.bitsPerSample;
    output->SetRate((int)sampleRate);
    output->SetChannels((int)channels);
    output->SetBitsPerSample((int)bitsPerSample);
    return buffLen > 0;
  }
};

// OGG-Opus duration: granule position of the last (EOS) page, @48kHz.
static unsigned long readOpusDuration(const char *path, size_t fileSize) {
  if (fileSize < 64)
    return 0;
  File f = SD.open(path);
  if (!f)
    return 0;
  const uint32_t CHUNK = 1024;
  const uint32_t MAX_SCAN = 66 * 1024;
  uint32_t minStart =
      (fileSize > MAX_SCAN) ? (uint32_t)fileSize - MAX_SCAN : 0;
  uint32_t winEnd = (uint32_t)fileSize;
  uint8_t buf[CHUNK + 27];
  uint64_t granule = 0;
  bool found = false;
  while (winEnd > minStart && !found) {
    uint32_t winStart =
        (winEnd > minStart + CHUNK) ? winEnd - CHUNK : minStart;
    uint32_t len = winEnd - winStart;
    uint32_t extra = (uint32_t)fileSize - winEnd;
    if (extra > 27)
      extra = 27;
    if (!f.seek(winStart) ||
        (uint32_t)f.read(buf, len + extra) != len + extra)
      break;
    for (uint32_t i = len; i-- > 0;) {
      if (i + 27 > len + extra)
        continue;
      if (buf[i] == 'O' && buf[i + 1] == 'g' && buf[i + 2] == 'g' &&
          buf[i + 3] == 'S' && buf[i + 4] == 0 && (buf[i + 5] & 0x04)) {
        granule = 0;
        for (int j = 13; j >= 6; j--)
          granule = (granule << 8) | buf[i + j];
        found = true;
        break;
      }
    }
    winEnd = winStart;
  }
  f.close();
  if (!found || granule == 0)
    return 0;
  unsigned long dur = (unsigned long)(granule / 48);
  return (dur > 1000 && dur < 12UL * 3600 * 1000) ? dur : 0;
}

struct OpusPage {
  uint32_t off;
  uint32_t gran;
};
static OpusPage *opusPages = nullptr;
static uint16_t opusPageCount = 0;
static uint16_t opusPageCap = 0;
static bool opusPageFull = false;
static bool opusScanDone = false;
static uint32_t opusScanPos = 0;
static uint32_t opusScanPrevGran = 0;
static uint32_t opusLastOff = 0;
static uint32_t opusCacheFileSize = 0;
static String opusCachePath;

static void clearOpusIndex() {
  free(opusPages);
  opusPages = nullptr;
  opusPageCount = 0;
  opusPageCap = 0;
  opusPageFull = false;
  opusScanDone = false;
  opusScanPos = 0;
  opusScanPrevGran = 0;
  opusLastOff = 0;
  opusCacheFileSize = 0;
  opusCachePath = "";
}

static bool readOggPage(AudioFileSource *src, uint32_t off, uint32_t fileSize,
                        uint32_t &next, uint64_t &gran, uint8_t &flags) {
  uint8_t h[282];
  if (!src->seek((int32_t)off, SEEK_SET))
    return false;
  uint32_t want = fileSize - off;
  if (want > sizeof(h))
    want = sizeof(h);
  uint32_t got = src->read(h, want);
  if (got < 27 || memcmp(h, "OggS", 4) != 0 || h[4] != 0)
    return false;
  uint8_t nseg = h[26];
  if (got < 27u + nseg)
    return false;
  uint64_t g = 0;
  for (int i = 13; i >= 6; i--)
    g = (g << 8) | h[i];
  uint32_t body = 0;
  for (int i = 0; i < nseg; i++)
    body += h[27 + i];
  uint32_t n = off + 27u + nseg + body;
  if (n <= off)
    return false;
  next = n;
  gran = g;
  flags = h[5];
  return true;
}

static void appendOpusPage(uint32_t off, uint32_t gran) {
  if (opusPageFull)
    return;
  if (opusPageCount >= opusPageCap) {
    uint16_t cap = opusPageCap ? (uint16_t)(opusPageCap * 2) : 64;
    if (cap > 4096)
      cap = 4096;
    if (cap <= opusPageCount) {
      opusPageFull = true;
      return;
    }
    OpusPage *p = (OpusPage *)realloc(opusPages, cap * sizeof(OpusPage));
    if (!p) {
      opusPageFull = true;
      return;
    }
    opusPages = p;
    opusPageCap = cap;
  }
  opusPages[opusPageCount].off = off;
  opusPages[opusPageCount].gran = gran;
  opusPageCount++;
  if (opusPageCount >= 4096)
    opusPageFull = true;
}

// Seek to the Ogg page starting at or just before targetMs (cached page index).
static bool seekOpusTo(const String &path, AudioFileSource *src,
                       unsigned long targetMs) {
  uint32_t fileSize = src->getSize();
  if (fileSize < 27)
    return false;
  if (opusCachePath != path || opusCacheFileSize != fileSize) {
    clearOpusIndex();
    opusCachePath = path;
    opusCacheFileSize = fileSize;
  }
  uint64_t target64 = (uint64_t)targetMs * 48ULL;
  uint32_t target =
      target64 > 0xFFFFFFF0ULL ? 0xFFFFFFF0U : (uint32_t)target64;
  uint32_t chosen = 0;
  bool found = false;

  int lo = 0, hi = opusPageCount;
  while (lo < hi) {
    int mid = (lo + hi) >> 1;
    if (opusPages[mid].gran > target)
      hi = mid;
    else
      lo = mid + 1;
  }
  if (lo < opusPageCount) {
    chosen = opusPages[lo].off;
    found = true;
  } else if (!opusScanDone) {
    uint32_t off = opusScanPos;
    while (off + 27 <= fileSize) {
      uint32_t next;
      uint64_t g;
      uint8_t flags;
      if (!readOggPage(src, off, fileSize, next, g, flags)) {
        opusScanDone = true;
        break;
      }
      if (!(flags & 0x02) && g > 0 && g != ~(uint64_t)0 &&
          g <= 0xFFFFFFFFULL) {
        uint32_t gg = (uint32_t)g;
        opusLastOff = off;
        opusScanPrevGran = gg;
        appendOpusPage(off, gg);
        if (gg > target) {
          chosen = off;
          found = true;
          off = next;
          break;
        }
      }
      off = next;
    }
    opusScanPos = off;
    if (off + 27 > fileSize)
      opusScanDone = true;
  }
  if (!found) {
    if (!opusLastOff)
      return false;
    chosen = opusLastOff;
  }
  return src->seek((int32_t)chosen, SEEK_SET);
}

unsigned long readAudioDuration(const String &path, size_t fileSize) {
  String lo = path;
  lo.toLowerCase();
  if (lo.endsWith(".m4a"))
    return readM4ADuration(path.c_str());
  if (lo.endsWith(".mp3"))
    return readMP3Duration(path.c_str(), fileSize);
  if (lo.endsWith(".wav"))
    return readWAVDuration(path.c_str());
  if (lo.endsWith(".opus"))
    return readOpusDuration(path.c_str(), fileSize);
  if (lo.endsWith(".flac"))
    return readFLACDuration(path.c_str());
  return 0;
}

unsigned long estimateDuration(int idx) {
  if (idx < 0 || idx >= (int)items.size() || items[idx].isFolder)
    return 3UL * 60 * 1000;
  if (items[idx].durationMs > 0)
    return items[idx].durationMs;

  unsigned long dur = readAudioDuration(items[idx].path, items[idx].fileSize);

  if (dur > 0) {
    items[idx].durationMs = dur;
    return dur;
  }
  dur = (unsigned long)(((float)items[idx].fileSize * 8.0f) /
                        (192000.0f / 1000.0f));
  return max(5000UL, dur);
}

void startTrack(int idx) {
  stopAudio();
  if (helpVisible)
    helpVisible = false;
  if (idx < 0 || idx >= (int)items.size() || items[idx].isFolder)
    return;

  if (WiFi.getMode() != WIFI_OFF) {
    WiFi.mode(WIFI_OFF);
    wifiConnected = false;
  }

  currentTrack = idx;
  selectedItem = idx;
  trackStartMs = millis();
  pausedElapsedMs = 0;
  isPaused = false;
  trackDurationMs = estimateDuration(idx);

  String path = items[idx].path;
  String lo = path;
  lo.toLowerCase();
  if (lo.endsWith(".m4a")) {
    evictFolderCachesForHeap(80 * 1024);
    m4aSrc = new AudioFileSourceM4A();
    aac = new AudioGeneratorAAC();
    if (m4aSrc->open(path.c_str())) {
      m4aSrc->loadSampleSizes();
      if (!aac->begin(m4aSrc, output)) {
        delete m4aSrc;
        m4aSrc = nullptr;
        delete aac;
        aac = nullptr;
        isPlaying = false;
        showHdrMsg("TRACK ERROR");
        drawAll();
        return;
      }
    } else {
      delete m4aSrc;
      m4aSrc = nullptr;
      delete aac;
      aac = nullptr;
      isPlaying = false;
      drawAll();
      return;
    }
  } else if (lo.endsWith(".wav") || lo.endsWith(".opus") ||
             lo.endsWith(".flac")) {
    bool isOpus = lo.endsWith(".opus");
    bool isFlac = lo.endsWith(".flac");
    evictFolderCachesForHeap(isFlac ? 120 * 1024
                                    : (isOpus ? 80 * 1024 : 60 * 1024));
    if (isRecentView && !SD.exists(path.c_str())) {
      isPlaying = false;
      showHdrMsg("FILE NOT FOUND");
      drawAll();
      return;
    }
    fileSrc = new AudioFileSourceSD(path.c_str());
    bool ok;
    if (isFlac) {
      SeekableFLAC *flac = new SeekableFLAC();
      flacGen = flac;
      ok = flacGen->begin(fileSrc, output);
      if (ok)
        readFLACInfo(path.c_str(), flac->info);
    } else if (isOpus) {
      opusGen = new AudioGeneratorOpus();
      ok = opusGen->begin(fileSrc, output);
    } else {
      wavGen = new AudioGeneratorWAV();
      ok = wavGen->begin(fileSrc, output);
    }
    if (!ok) {
      stopAudio();
      showHdrMsg("TRACK ERROR");
      drawAll();
      return;
    }
  } else {
    evictFolderCachesForHeap(60 * 1024);
    if (isRecentView && !SD.exists(path.c_str())) {
      isPlaying = false;
      showHdrMsg("FILE NOT FOUND");
      drawAll();
      return;
    }
    fileSrc = new AudioFileSourceSD(path.c_str());
    id3Src = new AudioFileSourceID3(fileSrc);
    mp3 = new AudioGeneratorMP3();
    if (!mp3->begin(id3Src, output)) {
      stopAudio();
      showHdrMsg("TRACK ERROR");
      drawAll();
      return;
    }
  }

  isPlaying = true;
  addRecent(path);
  drawAll();
}

int pickNextTrack() {
  std::vector<int> tracks;
  tracks.reserve(items.size());
  for (int i = 0; i < (int)items.size(); i++)
    if (!items[i].isFolder)
      tracks.push_back(i);
  if (tracks.empty())
    return -1;
  if (shuffleOn && tracks.size() > 1) {
    int r;
    do {
      r = tracks[random(tracks.size())];
    } while (r == currentTrack);
    return r;
  }
  int n = currentTrack + 1;
  while (n < (int)items.size() && items[n].isFolder)
    n++;
  if (n < (int)items.size())
    return n;
  if (repeatMode == 2)
    return tracks[0];
  return -1;
}

static void releasePlayback() {
  if (mp3) {
    if (mp3->isRunning())
      mp3->stop();
    delete mp3;
    mp3 = nullptr;
  }
  if (aac) {
    if (aac->isRunning())
      aac->stop();
    delete aac;
    aac = nullptr;
  }
  if (wavGen) {
    if (wavGen->isRunning())
      wavGen->stop();
    delete wavGen;
    wavGen = nullptr;
  }
  if (opusGen) {
    if (opusGen->isRunning())
      opusGen->stop();
    delete opusGen;
    opusGen = nullptr;
  }
  if (flacGen) {
    if (flacGen->isRunning())
      flacGen->stop();
    delete flacGen;
    flacGen = nullptr;
  }
  if (id3Src) {
    delete id3Src;
    id3Src = nullptr;
  }
  if (fileSrc) {
    delete fileSrc;
    fileSrc = nullptr;
  }
  if (m4aSrc) {
    m4aSrc->close();
    delete m4aSrc;
    m4aSrc = nullptr;
  }
}

void stopAudio() {
  releasePlayback();
  if (output)
    output->stop();
  clearOpusIndex();
  isPlaying = false;
  isPaused = false;
}

static void advanceAfterEnd() {
  int next = (repeatMode == 1) ? currentTrack : pickNextTrack();
  if (next >= 0)
    startTrack(next);
  else {
    stopAudio();
    currentTrack = -1;
    drawAll();
  }
}

void pauseAudio() {
  if (!isPlaying || isPaused)
    return;
  pausedElapsedMs += millis() - trackStartMs;
  M5Cardputer.Speaker.stop(0);
  isPlaying = false;
  isPaused = true;
  if (fullPlayerMode) {
    drawFullPlayerTag();
    drawFullPlayerProgress();
  } else {
    drawHeader();
    drawStatus();
  }
}

void resumeAudio() {
  if (!isPaused || (!mp3 && !aac && !wavGen && !opusGen && !flacGen))
    return;
  output->begin();
  trackStartMs = millis();
  isPlaying = true;
  isPaused = false;
  if (fullPlayerMode) {
    drawFullPlayerTag();
    drawFullPlayerProgress();
  } else {
    drawHeader();
    drawStatus();
  }
}

void pumpAudio() {
  if (!isPlaying)
    return;
  AudioGenerator *gen = mp3     ? (AudioGenerator *)mp3
                        : aac   ? (AudioGenerator *)aac
                        : wavGen ? (AudioGenerator *)wavGen
                        : opusGen ? (AudioGenerator *)opusGen
                        : flacGen ? (AudioGenerator *)flacGen
                                  : nullptr;
  if (!gen)
    return;
  if (!gen->isRunning())
    return;
  if (!gen->loop())
    advanceAfterEnd();
}

void saveSettings() {
  File f = SD.open("/Music/settings.cfg", FILE_WRITE);
  if (!f)
    return;
  f.printf("theme=%d\n", themeIdx);
  f.printf("volume=%d\n", volume);
  f.printf("repeat=%d\n", repeatMode);
  f.printf("shuffle=%d\n", shuffleOn ? 1 : 0);
  f.printf("seek=%d\n", seekSeconds);
  f.printf("wifipowersave=%d\n", wifiPowerSave ? 1 : 0);
  f.printf("brightness=%d\n", screenBrightness);
  f.printf("autoscreenoff=%d\n", autoScreenOffSec);
  f.close();
}

void seekTrack(int delta_ms) {
  if (!isPlaying && !isPaused)
    return;
  if (currentTrack < 0 || currentTrack >= (int)items.size() ||
      items[currentTrack].isFolder)
    return;

  String path = items[currentTrack].path;
  unsigned long dur = trackDurationMs;
  if (dur == 0)
    return;

  if (m4aSrc) {
    if (m4aSrc->getSampleCount() == 0)
      return;
    int64_t curSample = m4aSrc->getCurrentSampleIdx();
    int64_t targetSample =
        curSample + ((int64_t)delta_ms * m4aSrc->getSampleCount() / dur);

    if (targetSample >= (int64_t)m4aSrc->getSampleCount()) {
      advanceAfterEnd();
      return;
    }
    if (targetSample < 0)
      targetSample = 0;

    // Rebuild, don't just move the cursor: stale AAC frames and queued
    // speaker samples would otherwise cut in hard (click).
    bool wasPaused = isPaused;
    stopAudio();
    m4aSrc = new AudioFileSourceM4A();
    if (m4aSrc->open(path.c_str())) {
      m4aSrc->loadSampleSizes();
      aac = new AudioGeneratorAAC();
      if (!aac->begin(m4aSrc, output)) {
        delete m4aSrc;
        m4aSrc = nullptr;
        delete aac;
        aac = nullptr;
        isPlaying = false;
        showHdrMsg("TRACK ERROR");
        drawAll();
        return;
      }
      m4aSrc->seekToSample((uint32_t)targetSample);
    } else {
      delete m4aSrc;
      m4aSrc = nullptr;
      delete aac;
      aac = nullptr;
      isPlaying = false;
      drawAll();
      return;
    }
    isPaused = wasPaused;
    isPlaying = !wasPaused;

    if (isPaused) {
      long newElapsed = (long)pausedElapsedMs + delta_ms;
      pausedElapsedMs = (newElapsed < 0) ? 0 : (unsigned long)newElapsed;
    } else {
      unsigned long currentElapsed = millis() - trackStartMs;
      if (delta_ms < 0 && currentElapsed < (unsigned long)(-delta_ms)) {
        trackStartMs = millis(); // Cap at 0:00
      } else {
        trackStartMs -= delta_ms;
      }
    }

    if (fullPlayerMode)
      drawFullPlayerProgress();
    else
      drawStatus();
  } else if (mp3) {
    size_t sz = items[currentTrack].fileSize;
    if (sz == 0 && fileSrc)
      sz = fileSrc->getSize();
    if (sz == 0)
      return;

    uint32_t curPos = fileSrc ? fileSrc->getPos() : 0;
    int64_t delta = ((int64_t)sz * delta_ms / dur);
    int64_t newPos = curPos + delta;

    if (newPos >= (int64_t)sz) {
      advanceAfterEnd();
      return;
    }
    if (newPos < 0)
      newPos = 0;

    output->stop();
    releasePlayback();

    fileSrc = new AudioFileSourceSD(path.c_str());
    bool seekOk = fileSrc->seek((uint32_t)newPos, SEEK_SET);
    id3Src = new AudioFileSourceID3(fileSrc);
    mp3 = new AudioGeneratorMP3();
    if (!seekOk || !mp3->begin(id3Src, output)) {
      stopAudio();
      showHdrMsg("TRACK ERROR");
      drawAll();
      return;
    }
    output->begin();

    if (isPaused) {
      pausedElapsedMs += delta_ms;
      M5Cardputer.Speaker.stop(0);
    } else {
      trackStartMs -= delta_ms;
    }

    if (fullPlayerMode)
      drawFullPlayerProgress();
    else
      drawStatus();
  } else if (wavGen || opusGen || flacGen) {
    bool isOpus = (opusGen != nullptr);
    bool isFlac = (flacGen != nullptr);
    long long cur =
        (long long)pausedElapsedMs +
        (isPaused ? 0LL : (long long)(millis() - trackStartMs));
    long long target = cur + delta_ms;
    if (target >= (long long)dur) {
      advanceAfterEnd();
      return;
    }
    if (target < 0)
      target = 0;

    bool wasPaused = isPaused;
    bool ok = false;
    if (isFlac) {
      output->stop();
      SeekableFLAC *flac = static_cast<SeekableFLAC *>(flacGen);
      ok = flac->seekMs((unsigned long)target);
      if (ok) {
        output->begin();
      } else {
        releasePlayback();
        fileSrc = new AudioFileSourceSD(path.c_str());
        flac = new SeekableFLAC();
        flacGen = flac;
        ok = flacGen->begin(fileSrc, output);
        if (ok)
          readFLACInfo(path.c_str(), flac->info);
        target = 0;
      }
    } else {
      output->stop();
      releasePlayback();
      fileSrc = new AudioFileSourceSD(path.c_str());
      if (isOpus) {
        opusGen = new AudioGeneratorOpus();
        ok = opusGen->begin(fileSrc, output);
        if (ok)
          ok = seekOpusTo(path, fileSrc, (unsigned long)target);
      } else {
        WavInfo info;
        SeekableWAV *w = new SeekableWAV();
        wavGen = w;
        ok = readWAVInfo(path.c_str(), info) && wavGen->begin(fileSrc, output);
        if (ok) {
          uint64_t off = (uint64_t)target * info.byteRate / 1000;
          if (off > info.dataSize)
            off = info.dataSize;
          if (info.blockAlign)
            off -= off % info.blockAlign;
          if (!fileSrc->seek((int32_t)(info.dataOffset + off), SEEK_SET))
            ok = false;
          else
            w->setRemaining((uint32_t)(info.dataSize - off));
        }
      }
    }

    if (!ok) {
      stopAudio();
      showHdrMsg("TRACK ERROR");
      drawAll();
      return;
    }

    isPaused = wasPaused;
    isPlaying = !wasPaused;
    pausedElapsedMs = (unsigned long)target;
    trackStartMs = millis();
    if (isPaused)
      M5Cardputer.Speaker.stop(0);

    if (fullPlayerMode)
      drawFullPlayerProgress();
    else
      drawStatus();
  }
}

void loadSettings() {
  File f = SD.open("/Music/settings.cfg", FILE_READ);
  if (!f)
    return;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    int eq = line.indexOf('=');
    if (eq < 0)
      continue;
    String key = line.substring(0, eq);
    int val = line.substring(eq + 1).toInt();
    if (key == "theme" && val >= 0 && val < THEME_COUNT) {
      themeIdx = val;
      T = THEMES[val];
    }
    if (key == "volume" && val >= 0 && val <= 255) {
      volume = (uint8_t)val;
      M5Cardputer.Speaker.setVolume(volume);
    }
    if (key == "repeat" && val >= 0 && val <= 2)
      repeatMode = (uint8_t)val;
    if (key == "shuffle")
      shuffleOn = (val != 0);
    if (key == "seek" && val >= 5 && val <= 60)
      seekSeconds = (uint8_t)val;
    if (key == "wifipowersave")
      wifiPowerSave = (val != 0);
    if (key == "brightness" && val >= 0 && val <= 255)
      screenBrightness = (uint8_t)val;
    if (key == "autoscreenoff" && val >= 0 && val <= 600)
      autoScreenOffSec = (uint16_t)val;
  }
  f.close();
}