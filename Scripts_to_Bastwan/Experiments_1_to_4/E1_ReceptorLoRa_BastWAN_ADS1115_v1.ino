#include <SPI.h>
#include <LoRa.h>
int contador = 0; // Contador
String LoRaData;
String LoRaRSSI;
void setup() {
  //Serial.begin(9600);
  Serial.begin(115200);
  while (!Serial);
  pinMode(RFM_TCX_ON,OUTPUT);
  pinMode(RFM_SWITCH,OUTPUT);
  // RF switch 1 to Rx
  digitalWrite(RFM_SWITCH,1);  
  Serial.println("LoRa Receiver");
  LoRa.setSignalBandwidth(125E3); // Ancho de Banda
  LoRa.setPins(SS, RFM_RST, RFM_DIO0);
  if (!LoRa.begin(915E6)) {
    Serial.println("Starting LoRa failed!");
    while (1);
  }
  contador = 0; // Inicializa el contador
}
void loop() {
     //contador++; //Incrementamos el contador
  // try to parse packet
  int packetSize = LoRa.parsePacket();
  if (packetSize) {
    // received a packet
   //* Serial.print("Received packet '");

    // read packet
    while (LoRa.available()) {
      //*Serial.print((char)LoRa.read());
      LoRaData = LoRa.readString();
      LoRaRSSI = LoRa.packetRssi();// Toma RSSI del dato
    // LoRaRSSI = LoRa.rssi();// Toma RSSI del dato
    }
     uint16_t d = LoRaData.toInt(); // Convierte cadena a entero
     //uint16_t rss = LoRaRSSI.toInt();// Convierte cadena RSSI a entero
    // print RSSI of packet
    //*Serial.print("' with RSSI ");
   // Serial.print(contador);
   Serial.print(d);
  // Serial.print(LoRaData);
   //Serial.println();
   Serial.print(",");
   Serial.println(LoRaRSSI);//RSSI
   //contador++;
   //Serial.println(contador);
//   Serial.print(",");
   //Serial.println(LoRa.packetRssi());
  }
}
