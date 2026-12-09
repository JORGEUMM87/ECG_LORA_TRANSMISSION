#include <Streaming.h>
#include <ADS1115_WE.h>
#include <Wire.h>
#include <SPI.h>
#include <LoRa.h>

#define I2C_ADDRESS 0x48

// ============================================================
// CONFIGURACION DEL EXPERIMENTO
// ============================================================
const uint16_t N = 1280;       // 10 s a 128 muestras/s
const uint16_t RUN_ID = 104;   // CAMBIAR en cada nueva ejecucion

const uint8_t ledPin = 13;
const uint8_t interruptPin = 6;
const uint8_t SW = 9;

// ============================================================
// ADS1115
// ============================================================
volatile bool convReady = false;
ADS1115_WE adc = ADS1115_WE(I2C_ADDRESS);

struct ConvertData {
  int16_t voltage;
};

ConvertData readData[N];

void convReadyAlert() {
  convReady = true;
}

// ============================================================
// PROTOCOLO LoRa
// DATA y END utilizan el mismo formato fijo de 7 bytes.
// type: 0x01 = DATA; 0x02 = END
// DATA: sampleID = 0 ... N-1
// END:  sampleID = N
// ============================================================
const uint8_t MSG_DATA = 0x01;
const uint8_t MSG_END  = 0x02;

struct __attribute__((packed)) LoRaPacket {
  uint8_t type;          // 1 byte
  uint16_t runID;        // 2 bytes
  uint16_t sampleID;     // 2 bytes
  int16_t ecg_mV;        // 2 bytes
};

LoRaPacket packet;

uint32_t totalToA_us = 0;
uint32_t txLoop_us = 0;

// ============================================================
// FUNCIONES
// ============================================================
void printTxReference() {
  Serial.println(F("TX_REFERENCE_BEGIN"));
  Serial.println(F("runID,sampleID,ecg_mV"));

  for (uint16_t i = 0; i < N; i++) {
    Serial.print(RUN_ID);
    Serial.print(',');
    Serial.print(i);
    Serial.print(',');
    Serial.println(readData[i].voltage);
  }

  Serial.println(F("TX_REFERENCE_END"));
}

void sendPacket(uint8_t type, uint16_t sampleID, int16_t value) {
  packet.type = type;
  packet.runID = RUN_ID;
  packet.sampleID = sampleID;
  packet.ecg_mV = value;

  LoRa.beginPacket();
  digitalWrite(RFM_SWITCH, LOW);
  LoRa.write((uint8_t *)&packet, sizeof(packet));

  uint32_t t0 = micros();
  LoRa.endPacket();  // Bloqueante: espera TxDone
  uint32_t t1 = micros();

  totalToA_us += (uint32_t)(t1 - t0);
}

void setup() {
  Wire.begin();
  Wire.setClock(400000);
  Serial.begin(115200);

  pinMode(ledPin, OUTPUT);
  pinMode(interruptPin, INPUT_PULLUP);
  pinMode(SW, INPUT_PULLUP);

  if (!adc.init()) {
    Serial.println(F("ERROR: ADS1115 no conectado"));
    while (1) {}
  }

  adc.setVoltageRange_mV(ADS1115_RANGE_4096);
  adc.setCompareChannels(ADS1115_COMP_0_GND);
  adc.setAlertPinMode(ADS1115_ASSERT_AFTER_1);
  adc.setConvRate(ADS1115_128_SPS);
  adc.setMeasureMode(ADS1115_CONTINUOUS);
  adc.setAlertPinToConversionReady();

  attachInterrupt(
    digitalPinToInterrupt(interruptPin),
    convReadyAlert,
    FALLING
  );

  // Inicializacion LoRa / RAK4260 BastWAN
  pinMode(RFM_TCX_ON, OUTPUT);
  pinMode(RFM_SWITCH, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);

  LoRa.setPins(SS, RFM_RST, RFM_DIO0);

  if (!LoRa.begin(915E6)) {
    Serial.println(F("ERROR: inicio LoRa fallido"));
    while (1) {}
  }

  LoRa.setSignalBandwidth(125E3);
  LoRa.setSpreadingFactor(7);
  LoRa.setCodingRate4(5);
  LoRa.setPreambleLength(8);
  LoRa.setSyncWord(0x12);
  LoRa.setTxPower(17);
  LoRa.enableCrc();

  Serial.println(F("TX_READY"));
  Serial.print(F("RUN_ID="));
  Serial.println(RUN_ID);
  Serial.print(F("EXPECTED_SAMPLES="));
  Serial.println(N);
  Serial.print(F("PACKET_BYTES="));
  Serial.println(sizeof(LoRaPacket));
  Serial.println(F("PROTOCOL=DATA plus three END control packets"));
}

void loop() {
  // El pulsador debe estar conectado a GND para iniciar.
  if (digitalRead(SW) != LOW) {
    digitalWrite(ledPin, HIGH);
    return;
  }

  digitalWrite(ledPin, LOW);
  convReady = false;

  // ----------------------------------------------------------
  // 1. ADQUISICION: reunir N muestras antes de transmitir
  // ----------------------------------------------------------
  uint16_t count = 0;

  while (count < N) {
    bool ready = false;

    noInterrupts();
    if (convReady) {
      convReady = false;
      ready = true;
    }
    interrupts();

    if (ready) {
      readData[count].voltage = (int16_t)adc.getResult_mV();
      count++;
    }
  }

  // ----------------------------------------------------------
  // 2. GUARDAR REFERENCIA TX POR SERIAL
  // ----------------------------------------------------------
  printTxReference();
  Serial.flush();
  delay(500);

  // ----------------------------------------------------------
  // 3. TRANSMITIR UN PAQUETE DATA POR MUESTRA
  // ----------------------------------------------------------
  totalToA_us = 0;
  uint32_t transmissionStart = micros();

  for (uint16_t i = 0; i < N; i++) {
    sendPacket(MSG_DATA, i, readData[i].voltage);
    digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
  }

  // ----------------------------------------------------------
  // 4. PAQUETE END: repetir tres veces para reducir la
  //    probabilidad de que el receptor no reciba el cierre.
  //    END.sampleID = N indica cuantas muestras se esperaban.
  // ----------------------------------------------------------
  for (uint8_t k = 0; k < 3; k++) {
    sendPacket(MSG_END, N, 0);
    delay(50);
  }

  uint32_t transmissionEnd = micros();
  txLoop_us = transmissionEnd - transmissionStart;

  // ----------------------------------------------------------
  // 5. RESUMEN TX
  // ----------------------------------------------------------
  Serial.println(F("TX_SUMMARY"));
  Serial.print(F("RUN_ID="));
  Serial.println(RUN_ID);
  Serial.print(F("EXPECTED_SAMPLES="));
  Serial.println(N);
  Serial.print(F("DATA_PACKETS_SENT="));
  Serial.println(N);
  Serial.println(F("END_PACKETS_SENT=3"));
  Serial.print(F("PACKET_BYTES="));
  Serial.println(sizeof(LoRaPacket));
  Serial.print(F("TX_RADIO_TIME_us="));
  Serial.println(totalToA_us);
  Serial.print(F("TX_LOOP_TIME_us="));
  Serial.println(txLoop_us);
  Serial.print(F("MEAN_RADIO_TIME_us="));
  Serial.println((float)totalToA_us / (float)(N + 3), 2);
  Serial.println(F("TX_COMPLETE"));

  // Evitar que mantener presionado el pulsador dispare otra corrida.
  while (digitalRead(SW) == LOW) {
    delay(10);
  }
}
