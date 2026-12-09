#include <SPI.h>
#include <LoRa.h>

int contador = 0; // Contador
String LoRaData;

void setup() {
  //Serial.begin(9600);
  Serial.begin(115200);
  while (!Serial);

  pinMode(RFM_TCX_ON, OUTPUT);
  pinMode(RFM_SWITCH, OUTPUT);

  // RF switch 1 to Rx
  digitalWrite(RFM_SWITCH, 1);

  Serial.println("LoRa Receiver - ECG only");

  // LoRa configuration: 915 MHz, 125 kHz bandwidth
  LoRa.setSignalBandwidth(125E3);
  LoRa.setPins(SS, RFM_RST, RFM_DIO0);

  if (!LoRa.begin(915E6)) {
    Serial.println("Starting LoRa failed!");
    while (1);
  }

  contador = 0; // Inicializa el contador
}

void loop() {
  // Try to parse packet
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    // Read packet payload
    LoRaData = "";
    while (LoRa.available()) {
      LoRaData = LoRa.readString();
    }

    // Convert received string to integer
    uint16_t d = LoRaData.toInt();

    // Print only the received ECG value (no RSSI)
    Serial.println(d);
  }
}
