// Radio stream ring buffer. Based on ESP8266Audio's AudioFileSourceBuffer
// (GPLv3).
#pragma once
#include <Arduino.h>
#include <AudioFileSource.h>

class RadioStreamBuffer : public AudioFileSource {
public:
  RadioStreamBuffer(AudioFileSource *source, uint32_t buffSizeBytes) {
    src = source;
    buffSize = buffSizeBytes;
    buffer = (uint8_t *)malloc(buffSize);
    deallocateBuffer = true;
    writePtr = 0;
    readPtr = 0;
    length = 0;
    filled = false;
  }

  virtual ~RadioStreamBuffer() {
    if (deallocateBuffer && buffer)
      free(buffer);
    buffer = nullptr;
  }

  bool seek(int32_t pos, int dir) override {
    if (dir == SEEK_CUR && (readPtr + pos) < length) {
      readPtr += pos;
      return true;
    }
    // Invalidate
    readPtr = 0;
    writePtr = 0;
    length = 0;
    return src->seek(pos, dir);
  }

  bool close() override {
    if (deallocateBuffer && buffer) {
      free(buffer);
      buffer = nullptr;
    }
    return src->close();
  }

  bool isOpen() override { return src->isOpen(); }

  uint32_t getSize() override { return src->getSize(); }

  uint32_t getPos() override { return src->getPos(); }

  uint32_t getFillLevel() { return length; }

  uint32_t read(void *data, uint32_t len) override {
    if (!buffer)
      return src->read(data, len);

    uint32_t bytes = 0;
    if (!filled) {
      // Fill up completely before returning any data at all
      cb.st(STATUS_FILLING, PSTR("Refilling buffer"));
      length = src->read(buffer, buffSize);
      writePtr = length % buffSize;
      filled = true;
    }

    // serve from the ring first
    uint8_t *ptr = reinterpret_cast<uint8_t *>(data);
    uint32_t toReadFromBuffer = (len < length) ? len : length;
    if ((toReadFromBuffer > 0) && (readPtr >= writePtr)) {
      uint32_t toReadToEnd = (toReadFromBuffer < (buffSize - readPtr))
                                 ? toReadFromBuffer
                                 : (buffSize - readPtr);
      memcpy(ptr, &buffer[readPtr], toReadToEnd);
      readPtr = (readPtr + toReadToEnd) % buffSize;
      len -= toReadToEnd;
      length -= toReadToEnd;
      ptr += toReadToEnd;
      bytes += toReadToEnd;
      toReadFromBuffer -= toReadToEnd;
    }
    if (toReadFromBuffer > 0) {
      memcpy(ptr, &buffer[readPtr], toReadFromBuffer);
      readPtr = (readPtr + toReadFromBuffer) % buffSize;
      len -= toReadFromBuffer;
      length -= toReadFromBuffer;
      ptr += toReadFromBuffer;
      bytes += toReadFromBuffer;
      toReadFromBuffer -= toReadFromBuffer;
    }

    if (len) { // ring is dry, read straight from the source
      bytes += src->read(ptr, len);
      // keep the ring (the lib wipes it here); fill() tops up again
      cb.st(STATUS_UNDERFLOW, PSTR("Buffer underflow"));
    }

    fill();
    return bytes;
  }

  bool loop() override {
    if (!src->loop())
      return false;
    fill();
    return true;
  }

  enum { STATUS_FILLING = 2, STATUS_UNDERFLOW };

private:
  void fill() {
    if (!buffer)
      return;

    if (length < buffSize) {
      // top up whatever fits (non-blocking)
      if (readPtr > writePtr) {
        if (readPtr == writePtr + 1)
          return;
        uint32_t bytesAvailMid = readPtr - writePtr - 1;
        int cnt = src->readNonBlock(&buffer[writePtr], bytesAvailMid);
        length += cnt;
        writePtr = (writePtr + cnt) % buffSize;
        return;
      }

      if (buffSize > writePtr) {
        uint32_t bytesAvailEnd = buffSize - writePtr;
        int cnt = src->readNonBlock(&buffer[writePtr], bytesAvailEnd);
        length += cnt;
        writePtr = (writePtr + cnt) % buffSize;
        if (cnt != (int)bytesAvailEnd)
          return;
      }

      if (readPtr > 1) {
        uint32_t bytesAvailStart = readPtr - 1;
        int cnt = src->readNonBlock(&buffer[writePtr], bytesAvailStart);
        length += cnt;
        writePtr = (writePtr + cnt) % buffSize;
      }
    }
  }

  AudioFileSource *src;
  uint32_t buffSize;
  uint8_t *buffer;
  bool deallocateBuffer;
  uint32_t writePtr;
  uint32_t readPtr;
  uint32_t length;
  bool filled;
};