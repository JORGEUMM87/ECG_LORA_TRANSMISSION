#include <SPI.h>
#include <LoRa.h>
#include <string.h>

const uint16_t EXPECTED_SAMPLES = 1280;
const uint8_t MSG_DATA = 0x01;
const uint8_t MSG_END = 0x02;
const uint32_t RX_TIMEOUT_MS = 3000;

struct __attribute__((packed)) LoRaPacket {
  uint8_t type;
  uint16_t runID;
  uint16_t sampleID;
  int16_t ecg_mV;
};

LoRaPacket packet;
uint8_t receivedMap[EXPECTED_SAMPLES];

bool runActive = false;
bool summaryPrinted = false;
uint16_t activeRunID = 0;

uint32_t uniqueReceived = 0;
uint32_t duplicatePackets = 0;
uint32_t outOfOrderPackets = 0;
uint32_t invalidSequencePackets = 0;
uint32_t dataPacketsReceived = 0;

bool haveHighestID = false;
uint16_t highestSampleID = 0;
uint32_t firstRxMillis = 0;
uint32_t lastRxMillis = 0;
uint32_t lastActivityMillis = 0;

void resetRun(uint16_t newRunID) {
  memset(receivedMap, 0, sizeof(receivedMap));
  activeRunID = newRunID;
  runActive = true;
  summaryPrinted = false;

  uniqueReceived = 0;
  duplicatePackets = 0;
  outOfOrderPackets = 0;
  invalidSequencePackets = 0;
  dataPacketsReceived = 0;

  haveHighestID = false;
  highestSampleID = 0;
  firstRxMillis = 0;
  lastRxMillis = 0;
  lastActivityMillis = millis();
}

void printSummary(const char *reason) {
  if (!runActive || summaryPrinted) return;

  uint32_t missing = EXPECTED_SAMPLES - uniqueReceived;
  float pdr = 100.0f * (float)uniqueReceived / EXPECTED_SAMPLES;
  float plr = 100.0f * (float)missing / EXPECTED_SAMPLES;

  Serial.print(F("#SUMMARY,"));
  Serial.print(activeRunID); Serial.print(',');
  Serial.print(reason); Serial.print(',');
  Serial.print(EXPECTED_SAMPLES); Serial.print(',');
  Serial.print(dataPacketsReceived); Serial.print(',');
  Serial.print(uniqueReceived); Serial.print(',');
  Serial.print(duplicatePackets); Serial.print(',');
  Serial.print(outOfOrderPackets); Serial.print(',');
  Serial.print(invalidSequencePackets); Serial.print(',');
  Serial.print(missing); Serial.print(',');
  Serial.print(pdr, 4); Serial.print(',');
  Serial.print(plr, 4); Serial.print(',');
  Serial.print(firstRxMillis); Serial.print(',');
  Serial.println(lastRxMillis);

  summaryPrinted = true;
}

void processDataPacket() {
  dataPacketsReceived++;

  if (packet.sampleID >= EXPECTED_SAMPLES) {
    invalidSequencePackets++;
    return;
  }

  uint32_t now = millis();
  lastActivityMillis = now;
  lastRxMillis = now;

  if (receivedMap[packet.sampleID]) {
    duplicatePackets++;
    return;
  }

  receivedMap[packet.sampleID] = 1;
  uniqueReceived++;

  if (!haveHighestID) {
    haveHighestID = true;
    highestSampleID = packet.sampleID;
    firstRxMillis = now;
  } else if (packet.sampleID < highestSampleID) {
    outOfOrderPackets++;
  } else if (packet.sampleID > highestSampleID) {
    highestSampleID = packet.sampleID;
  }

  // Formato compacto: runID,sampleID,ecg_mV
  Serial.print(activeRunID); Serial.print(',');
  Serial.print(packet.sampleID); Serial.print(',');
  Serial.println(packet.ecg_mV);
}

void setup() {
  Serial.begin(115200);

  pinMode(RFM_TCX_ON, OUTPUT);
  pinMode(RFM_SWITCH, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);

  LoRa.setPins(SS, RFM_RST, RFM_DIO0);
  if (!LoRa.begin(915E6)) {
    Serial.println(F("#ERROR,LORA_INIT_FAILED"));
    while (1) {}
  }

  LoRa.setSignalBandwidth(125E3);
  LoRa.setSpreadingFactor(7);
  LoRa.setCodingRate4(5);
  LoRa.setPreambleLength(8);
  LoRa.setSyncWord(0x12);
  LoRa.enableCrc();

  Serial.println(F("#RX_READY,runID,sampleID,ecg_mV"));
}

void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize > 0) {
    if (packetSize != (int)sizeof(LoRaPacket)) {
      while (LoRa.available()) LoRa.read();
      return;
    }

    uint8_t *destination = (uint8_t *)&packet;
    int bytesRead = 0;
    while (LoRa.available() && bytesRead < (int)sizeof(LoRaPacket)) {
      int value = LoRa.read();
      if (value >= 0) destination[bytesRead++] = (uint8_t)value;
    }
    if (bytesRead != (int)sizeof(LoRaPacket)) return;

    if (packet.type != MSG_DATA && packet.type != MSG_END) return;

    if (!runActive) {
      resetRun(packet.runID);
    } else if (packet.runID != activeRunID) {
      if (!summaryPrinted) printSummary("NEW_RUN");
      resetRun(packet.runID);
    } else if (packet.type == MSG_DATA && summaryPrinted) {
      // Nueva transmision con el MISMO runID: reiniciar contadores
      // al recibir el primer DATA posterior a END o TIMEOUT.
      resetRun(packet.runID);
    }

    lastActivityMillis = millis();

    if (packet.type == MSG_DATA) {
      processDataPacket();
      digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
    } else {
      printSummary(packet.sampleID == EXPECTED_SAMPLES
                   ? "END_RECEIVED" : "END_COUNT_MISMATCH");
    }
  }

  if (runActive && !summaryPrinted &&
      (uint32_t)(millis() - lastActivityMillis) >= RX_TIMEOUT_MS) {
    printSummary("TIMEOUT");
  }
}
