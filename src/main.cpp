#include <Arduino.h>
#include <M5Unified.h>
#include <Wire.h>

#include <array>

namespace {

constexpr uint8_t kSensorAddr = 0x40;

constexpr int kI2cSdaPin = 43;
constexpr int kI2cSclPin = 44;
constexpr int kAnalogPin = 8;

constexpr uint8_t kRegCommand = 0x3F;
constexpr uint8_t kRegDistanceMsb = 0x5E;
constexpr uint8_t kRegAccumulation = 0xA8;

constexpr uint8_t kCmdNoOpMedian1 = 0x30;
constexpr uint8_t kCmdSingleMedian1 = 0x34;
constexpr uint8_t kCmdBurstMedian1 = 0x38;

constexpr uint8_t kAccumulationFast = 0x00;      // N=1
constexpr uint8_t kAccumulationAccurate = 0x09;  // N=10

constexpr uint32_t kStatusPrintIntervalMs = 500;
constexpr uint32_t kI2cFastPollIntervalMs = 2;
constexpr uint32_t kI2cAccuratePollIntervalMs = 20;
constexpr size_t kBatchSize = 10;
constexpr size_t kHistorySize = 120;
constexpr uint32_t kDisplayRefreshBatchCount = 10;

struct Sample {
  uint32_t timestampMs = 0;
  uint16_t distance = 0;
  uint8_t status = 0;
  uint8_t rawMsb = 0;
  uint8_t rawLsb = 0;
  uint16_t analogRaw = 0;
  uint32_t analogMv = 0;
  bool i2cOk = false;
  bool i2cValueValid = false;
};

constexpr uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

constexpr uint16_t kColorBg = color565(0, 0, 0);
constexpr uint16_t kColorGrid = color565(48, 48, 48);
constexpr uint16_t kColorText = color565(240, 240, 240);
constexpr uint16_t kColorI2c = color565(0, 220, 120);
constexpr uint16_t kColorAnalog = color565(255, 180, 0);
constexpr uint16_t kColorInvalid = color565(220, 60, 60);

bool gI2cDetected = false;
uint8_t gAccumulationSetting = kAccumulationFast;
bool gBatchSerialEnabled = true;
bool gDisplayEnabled = true;

uint32_t gLastStatusPrintMs = 0;
uint32_t gLastLoopUs = 0;
uint32_t gLastSamplePollMs = 0;

uint32_t gLoopCount = 0;
uint32_t gI2cReadCount = 0;
uint32_t gAnalogReadCount = 0;

uint32_t gLastLoopCount = 0;
uint32_t gLastI2cReadCount = 0;
uint32_t gLastAnalogReadCount = 0;

Sample gLatestSample;
std::array<Sample, kBatchSize> gBatchSamples = {};
size_t gBatchCount = 0;
std::array<Sample, kHistorySize> gHistorySamples = {};
size_t gHistoryHead = 0;
size_t gHistoryCount = 0;
uint32_t gDisplayDirtySamples = 0;

uint32_t currentSampleIntervalMs() {
  return (gAccumulationSetting == kAccumulationFast) ? kI2cFastPollIntervalMs : kI2cAccuratePollIntervalMs;
}

bool writeRegister8(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(kSensorAddr);
  Wire.write(reg);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool readRegisters(uint8_t startReg, uint8_t *buffer, size_t len) {
  Wire.beginTransmission(kSensorAddr);
  Wire.write(startReg);
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  const size_t readLen = Wire.requestFrom(static_cast<int>(kSensorAddr), static_cast<int>(len));
  if (readLen != len) {
    while (Wire.available()) {
      Wire.read();
    }
    return false;
  }

  for (size_t i = 0; i < len; ++i) {
    buffer[i] = static_cast<uint8_t>(Wire.read());
  }
  return true;
}

bool configureSensor(uint8_t accumulationSetting, uint8_t command) {
  if (!writeRegister8(kRegAccumulation, accumulationSetting)) {
    return false;
  }
  delay(2);
  if (!writeRegister8(kRegCommand, command)) {
    return false;
  }
  delay(2);
  gAccumulationSetting = accumulationSetting;
  return true;
}

bool probeSensor() {
  Wire.beginTransmission(kSensorAddr);
  return Wire.endTransmission() == 0;
}

Sample acquireSample() {
  Sample sample;
  sample.timestampMs = millis();

  sample.analogRaw = analogRead(kAnalogPin);
  sample.analogMv = analogReadMilliVolts(kAnalogPin);
  ++gAnalogReadCount;

  if (gI2cDetected) {
    uint8_t buffer[2] = {0, 0};
    if (readRegisters(kRegDistanceMsb, buffer, sizeof(buffer))) {
      sample.rawMsb = buffer[0];
      sample.rawLsb = buffer[1];
      sample.distance = static_cast<uint16_t>((buffer[0] << 4) | (buffer[1] >> 4));
      sample.status = static_cast<uint8_t>(buffer[1] & 0x0F);
      sample.i2cOk = true;
      sample.i2cValueValid = !(buffer[0] == 0xFF && buffer[1] == 0xFF);
      ++gI2cReadCount;
    }
  }

  return sample;
}

void appendHistory(const Sample &sample) {
  const size_t index = (gHistoryHead + gHistoryCount) % kHistorySize;
  gHistorySamples[index] = sample;
  if (gHistoryCount < kHistorySize) {
    ++gHistoryCount;
  } else {
    gHistoryHead = (gHistoryHead + 1) % kHistorySize;
  }
}

void appendBatch(const Sample &sample) {
  if (gBatchCount < kBatchSize) {
    gBatchSamples[gBatchCount++] = sample;
  }
}

void printHelp() {
  Serial.println();
  Serial.println("Commands:");
  Serial.println("  h : help");
  Serial.println("  f : fast mode (N=1, burst)");
  Serial.println("  a : accurate mode (N=10, burst)");
  Serial.println("  s : single measurement command");
  Serial.println("  b : burst measurement command");
  Serial.println("  p : probe sensor and print status");
  Serial.println("  r : print latest sample");
  Serial.println("  l : toggle batched serial list output");
  Serial.println("  d : toggle display graph");
  Serial.println();
}

void printSampleCsvHeader() {
  Serial.println("millis,i2c_ok,distance,status,raw_msb,raw_lsb,i2c_valid,analog_raw,analog_mv");
}

void printSampleCsv(const Sample &sample) {
  Serial.print(sample.timestampMs);
  Serial.print(',');
  Serial.print(sample.i2cOk ? "1" : "0");
  Serial.print(',');
  Serial.print(sample.distance);
  Serial.print(',');
  Serial.print(sample.status);
  Serial.print(',');
  Serial.print(sample.rawMsb, HEX);
  Serial.print(',');
  Serial.print(sample.rawLsb, HEX);
  Serial.print(',');
  Serial.print(sample.i2cValueValid ? "1" : "0");
  Serial.print(',');
  Serial.print(sample.analogRaw);
  Serial.print(',');
  Serial.println(sample.analogMv);
}

void flushBatchToSerial() {
  if (!gBatchSerialEnabled || gBatchCount == 0) {
    gBatchCount = 0;
    return;
  }

  Serial.print("batch mode=");
  Serial.print(gAccumulationSetting == kAccumulationFast ? "fast" : "accurate");
  Serial.print(" count=");
  Serial.print(gBatchCount);
  Serial.print(" intervalMs=");
  Serial.print(currentSampleIntervalMs());
  Serial.print(" samples=");

  for (size_t i = 0; i < gBatchCount; ++i) {
    const Sample &sample = gBatchSamples[i];
    if (i > 0) {
      Serial.print('|');
    }
    Serial.print(sample.timestampMs);
    Serial.print(':');
    Serial.print(sample.distance);
    Serial.print(':');
    Serial.print(sample.status);
    Serial.print(':');
    Serial.print(sample.analogMv);
    Serial.print(':');
    Serial.print(sample.i2cValueValid ? 'Y' : 'N');
  }
  Serial.println();
  gBatchCount = 0;
}

void drawGraphPanel(int32_t x, int32_t y, int32_t w, int32_t h, bool drawI2c) {
  M5.Display.drawRect(x, y, w, h, kColorGrid);

  if (gHistoryCount < 2) {
    return;
  }

  uint32_t minValue = UINT32_MAX;
  uint32_t maxValue = 0;

  for (size_t i = 0; i < gHistoryCount; ++i) {
    const Sample &sample = gHistorySamples[(gHistoryHead + i) % kHistorySize];
    const bool valid = drawI2c ? sample.i2cValueValid : true;
    if (!valid) {
      continue;
    }
    const uint32_t value = drawI2c ? sample.distance : sample.analogMv;
    minValue = min(minValue, value);
    maxValue = max(maxValue, value);
  }

  if (minValue == UINT32_MAX) {
    return;
  }
  if (minValue == maxValue) {
    maxValue = minValue + 1;
  }

  const uint16_t color = drawI2c ? kColorI2c : kColorAnalog;
  const int32_t innerX = x + 1;
  const int32_t innerY = y + 1;
  const int32_t innerW = w - 2;
  const int32_t innerH = h - 2;

  for (size_t i = 1; i < gHistoryCount; ++i) {
    const Sample &prev = gHistorySamples[(gHistoryHead + i - 1) % kHistorySize];
    const Sample &curr = gHistorySamples[(gHistoryHead + i) % kHistorySize];
    const bool prevValid = drawI2c ? prev.i2cValueValid : true;
    const bool currValid = drawI2c ? curr.i2cValueValid : true;
    if (!prevValid || !currValid) {
      continue;
    }

    const uint32_t prevValue = drawI2c ? prev.distance : prev.analogMv;
    const uint32_t currValue = drawI2c ? curr.distance : curr.analogMv;

    const int32_t x0 = innerX + static_cast<int32_t>(((i - 1) * (innerW - 1)) / max<size_t>(1, gHistoryCount - 1));
    const int32_t x1 = innerX + static_cast<int32_t>((i * (innerW - 1)) / max<size_t>(1, gHistoryCount - 1));
    const int32_t y0 =
        innerY + innerH - 1 - static_cast<int32_t>(((prevValue - minValue) * (innerH - 1)) / (maxValue - minValue));
    const int32_t y1 =
        innerY + innerH - 1 - static_cast<int32_t>(((currValue - minValue) * (innerH - 1)) / (maxValue - minValue));
    M5.Display.drawLine(x0, y0, x1, y1, color);
  }

  M5.Display.setTextColor(kColorText, kColorBg);
  M5.Display.setTextDatum(top_left);
  M5.Display.setCursor(x + 3, y + 2);
  M5.Display.printf("%s %lu-%lu", drawI2c ? "I2C" : "ANL", static_cast<unsigned long>(minValue),
                    static_cast<unsigned long>(maxValue));
}

void updateDisplay() {
  if (!gDisplayEnabled || gDisplayDirtySamples < kDisplayRefreshBatchCount) {
    return;
  }

  gDisplayDirtySamples = 0;

  M5.Display.startWrite();
  M5.Display.fillScreen(kColorBg);
  M5.Display.setTextColor(kColorText, kColorBg);
  M5.Display.setTextDatum(top_left);
  M5.Display.setCursor(0, 0);
  M5.Display.printf("mode:%s  int:%lums  hist:%u\n", gAccumulationSetting == kAccumulationFast ? "fast" : "accurate",
                    static_cast<unsigned long>(currentSampleIntervalMs()), static_cast<unsigned>(gHistoryCount));
  M5.Display.printf("dist:%u st:%u valid:%s\n", gLatestSample.distance, gLatestSample.status,
                    gLatestSample.i2cValueValid ? "yes" : "no");
  M5.Display.printf("analog:%umV raw:%u\n", static_cast<unsigned>(gLatestSample.analogMv), gLatestSample.analogRaw);

  const int32_t graphY = 36;
  const int32_t graphH = (M5.Display.height() - graphY) / 2;
  drawGraphPanel(0, graphY, M5.Display.width(), graphH, true);
  drawGraphPanel(0, graphY + graphH, M5.Display.width(), M5.Display.height() - graphY - graphH, false);
  M5.Display.endWrite();
}

void printStatus(const Sample &sample) {
  const uint32_t nowMs = millis();
  const uint32_t elapsedMs = max<uint32_t>(1, nowMs - gLastStatusPrintMs);

  const uint32_t loopDelta = gLoopCount - gLastLoopCount;
  const uint32_t i2cDelta = gI2cReadCount - gLastI2cReadCount;
  const uint32_t analogDelta = gAnalogReadCount - gLastAnalogReadCount;

  const float loopsPerSec = (1000.0f * loopDelta) / elapsedMs;
  const float i2cPerSec = (1000.0f * i2cDelta) / elapsedMs;
  const float analogPerSec = (1000.0f * analogDelta) / elapsedMs;

  Serial.print("mode=");
  Serial.print(gAccumulationSetting == kAccumulationFast ? "fast" : "accurate");
  Serial.print(" i2c=");
  Serial.print(gI2cDetected ? "detected" : "missing");
  Serial.print(" dist=");
  Serial.print(sample.distance);
  Serial.print(" status=");
  Serial.print(sample.status);
  Serial.print(" raw=0x");
  if (sample.rawMsb < 0x10) {
    Serial.print('0');
  }
  Serial.print(sample.rawMsb, HEX);
  Serial.print('_');
  if (sample.rawLsb < 0x10) {
    Serial.print('0');
  }
  Serial.print(sample.rawLsb, HEX);
  Serial.print(" valid=");
  Serial.print(sample.i2cValueValid ? "yes" : "no");
  Serial.print(" analogRaw=");
  Serial.print(sample.analogRaw);
  Serial.print(" analogMv=");
  Serial.print(sample.analogMv);
  Serial.print(" loopHz=");
  Serial.print(loopsPerSec, 1);
  Serial.print(" i2cHz=");
  Serial.print(i2cPerSec, 1);
  Serial.print(" adcHz=");
  Serial.print(analogPerSec, 1);
  Serial.print(" loopUs=");
  Serial.println(gLastLoopUs);

  gLastStatusPrintMs = nowMs;
  gLastLoopCount = gLoopCount;
  gLastI2cReadCount = gI2cReadCount;
  gLastAnalogReadCount = gAnalogReadCount;
}

void handleCommand(char command, const Sample &latestSample) {
  switch (command) {
    case 'h':
    case '?':
      printHelp();
      break;
    case 'f':
      if (configureSensor(kAccumulationFast, kCmdBurstMedian1)) {
        Serial.println("sensor set to fast mode (N=1, burst)");
      } else {
        Serial.println("failed to set fast mode");
      }
      break;
    case 'a':
      if (configureSensor(kAccumulationAccurate, kCmdBurstMedian1)) {
        Serial.println("sensor set to accurate mode (N=10, burst)");
      } else {
        Serial.println("failed to set accurate mode");
      }
      break;
    case 's':
      if (writeRegister8(kRegCommand, kCmdSingleMedian1)) {
        Serial.println("single measurement command sent");
      } else {
        Serial.println("failed to send single measurement command");
      }
      break;
    case 'b':
      if (writeRegister8(kRegCommand, kCmdBurstMedian1)) {
        Serial.println("burst measurement command sent");
      } else {
        Serial.println("failed to send burst measurement command");
      }
      break;
    case 'p':
      gI2cDetected = probeSensor();
      Serial.print("sensor ");
      Serial.println(gI2cDetected ? "detected" : "not detected");
      break;
    case 'r':
      printSampleCsvHeader();
      printSampleCsv(latestSample);
      break;
    case 'l':
      gBatchSerialEnabled = !gBatchSerialEnabled;
      Serial.print("batch_serial=");
      Serial.println(gBatchSerialEnabled ? "on" : "off");
      break;
    case 'd':
      gDisplayEnabled = !gDisplayEnabled;
      Serial.print("display=");
      Serial.println(gDisplayEnabled ? "on" : "off");
      if (!gDisplayEnabled) {
        M5.Display.fillScreen(kColorBg);
      } else {
        gDisplayDirtySamples = kDisplayRefreshBatchCount;
      }
      break;
    default:
      break;
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
  M5.Display.setRotation(1);
  M5.Display.setTextSize(1);
  M5.Display.fillScreen(kColorBg);

  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("GP2Y0E03 test starting");
  Serial.println("pins: SDA=43 SCL=44 ANALOG=8");

  analogReadResolution(12);
  analogSetPinAttenuation(kAnalogPin, ADC_11db);

  Wire.begin(kI2cSdaPin, kI2cSclPin, 400000U);
  Wire.setTimeOut(20);

  gI2cDetected = probeSensor();
  Serial.print("sensor ");
  Serial.println(gI2cDetected ? "detected at 0x40" : "not detected at 0x40");

  if (gI2cDetected) {
    if (configureSensor(kAccumulationFast, kCmdBurstMedian1)) {
      Serial.println("configured fast mode: N=1, burst");
    } else {
      Serial.println("warning: initial sensor configuration failed");
    }
  }

  printHelp();
  printSampleCsvHeader();
}

void loop() {
  M5.update();

  const uint32_t loopStartUs = micros();
  ++gLoopCount;

  while (Serial.available() > 0) {
    const char command = static_cast<char>(Serial.read());
    if (command == '\n' || command == '\r') {
      continue;
    }
    handleCommand(command, gLatestSample);
  }

  const uint32_t nowMs = millis();
  if (nowMs - gLastSamplePollMs >= currentSampleIntervalMs()) {
    gLastSamplePollMs = nowMs;
    gLatestSample = acquireSample();
    appendHistory(gLatestSample);
    appendBatch(gLatestSample);
    ++gDisplayDirtySamples;

    if (gBatchCount >= kBatchSize) {
      flushBatchToSerial();
    }
  }

  if (nowMs - gLastStatusPrintMs >= kStatusPrintIntervalMs) {
    printStatus(gLatestSample);
  }

  updateDisplay();
  gLastLoopUs = micros() - loopStartUs;
}
