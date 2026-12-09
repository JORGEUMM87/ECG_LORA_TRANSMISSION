#include <Streaming.h>
#include <ADS1115_WE.h>
#include <Wire.h>
#include <SPI.h>
#include <LoRa.h>

#define I2C_ADDRESS 0x48

volatile bool convReady = false;
ADS1115_WE adc = ADS1115_WE(I2C_ADDRESS);

// 7 s at 128 samples/s = 896 ECG samples
const uint16_t N = 896;

const uint8_t ledPin = 13;
const uint8_t interruptPin = 6;
const uint8_t SW = 9;

int buttonState = 0;
uint16_t count = 0;

// Accumulate measured durations without storing or printing per-packet records.
uint32_t totalToA = 0;
uint32_t totalTransmissionTime = 0;

void convReadyAlert() {
  convReady = true;
}

struct ConvertData {
  short voltage;
};

ConvertData readData[N];

void setup() {
  Wire.begin();
  Wire.setClock(400000);

  Serial.begin(115200);

  pinMode(ledPin, OUTPUT);
  pinMode(interruptPin, INPUT_PULLUP);
  pinMode(SW, INPUT_PULLUP);

  if (!adc.init()) {
    Serial.println("ADS1115 NO conectado!");
    while (1);
  }

  adc.setVoltageRange_mV(ADS1115_RANGE_4096);
  adc.setCompareChannels(ADS1115_COMP_0_GND);
  adc.setAlertPinMode(ADS1115_ASSERT_AFTER_1);
  adc.setConvRate(ADS1115_128_SPS);
  adc.setMeasureMode(ADS1115_CONTINUOUS);
  adc.setAlertPinToConversionReady();

  attachInterrupt(digitalPinToInterrupt(interruptPin), convReadyAlert, FALLING);

  // Activate the BastWAN LoRa radio circuitry.
  pinMode(RFM_TCX_ON, OUTPUT);
  pinMode(RFM_SWITCH, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);

  LoRa.setPins(SS, RFM_RST, RFM_DIO0);

  if (!LoRa.begin(915E6)) {
    Serial.println("Starting LoRa failed!");
    while (1);
  }

  // Apply the agreed bandwidth AFTER LoRa initialization.
  LoRa.setSignalBandwidth(125E3);
  LoRa.setTxPower(17);

  // Minimal serial output: ECG samples before transmission, summary after transmission.
}

void loop() {
  buttonState = digitalRead(SW);

  if (buttonState == LOW) {
    digitalWrite(ledPin, LOW);
    count = 0;
    convReady = false;

    // Acquire exactly 896 ECG samples at the configured 128 SPS rate.
    while (count < N) {
      if (convReady) {
        readData[count].voltage = adc.getResult_mV();
        count++;
        convReady = false;
      }
    }

    // Output the acquired ECG samples only: one value per serial line.
    // This block is not part of the LoRa packet payload.
    for (uint16_t i = 0; i < N; i++) {
      Serial.println(readData[i].voltage);
    }

    delay(1000);  // Keep the original pause between acquisition and transmission.
    convReady = false;

    // Transmit one ECG sample per LoRa packet and measure each blocking send.
    totalToA = 0;
    uint32_t transmissionStart = micros();

    for (uint16_t j = 0; j < N; j++) {
      LoRa.beginPacket();
      digitalWrite(RFM_SWITCH, 0);
      LoRa.print(readData[j].voltage);  // ECG value only; decimal ASCII payload.

      uint32_t packetStart = micros();
      LoRa.endPacket();                // Blocking call: waits for TxDone.
      uint32_t packetEnd = micros();

      // Unsigned subtraction handles micros() rollover.
      totalToA += packetEnd - packetStart;
    }

    uint32_t transmissionEnd = micros();
    totalTransmissionTime = transmissionEnd - transmissionStart;

    // Print only compact summary values AFTER all packets have been transmitted.
    // No per-packet text is printed, avoiding unnecessary serial traffic.
    Serial.print("N=");
    Serial.println(N);
    Serial.print("ToA_sum_us=");
    Serial.println(totalToA);
    Serial.print("TX_loop_us=");
    Serial.println(totalTransmissionTime);
    Serial.print("ToA_mean_us=");
    Serial.println((float)totalToA / (float)N, 2);

    // Prevent an immediate second acquisition while the switch remains pressed.
    while (digitalRead(SW) == LOW) {
      delay(10);
    }
  } else {
    digitalWrite(ledPin, HIGH);
  }
}
