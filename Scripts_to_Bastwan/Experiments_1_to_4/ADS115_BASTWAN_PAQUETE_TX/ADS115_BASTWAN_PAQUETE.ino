#include <Streaming.h>   
#include<ADS1115_WE.h> 
#include<Wire.h>
#include <SPI.h> //Para el radio LoRa
#include <LoRa.h> //Librería LoRa
#define I2C_ADDRESS 0x48
volatile bool convReady = false;
ADS1115_WE adc = ADS1115_WE(I2C_ADDRESS);

// assume an AVR UNO, MEGA, classic NANO etc
//uint16_t N=1280; //Cantidad de los datos a adquirir/transmitir
uint16_t N=1280; //Cantidad de los datos a adquirir/transmitir
const uint8_t ledPin =  13;
const uint8_t interruptPin = 6;
const uint8_t SW = 9;  
int buttonState = 0;
void convReadyAlert(){
   convReady = true;
}

struct ConvertData {
//  uint32_t cvtTime;
  short    voltage;
  } ;

//ConvertData readData[2700];   
ConvertData readData[1280];
//unsigned long oldTime,currTime;

void setup() {
  Wire.begin();
  Wire.setClock(400000);
 // Serial.begin(9600);
 Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  pinMode(interruptPin, INPUT_PULLUP);
  pinMode(SW, INPUT_PULLUP);
  if(!adc.init()){
    Serial.println("ADS1115 NO conectado!");
  }
  
  adc.setVoltageRange_mV(ADS1115_RANGE_4096); //comment line/change parameter to change range

  /* Set the inputs to be compared */
  adc.setCompareChannels(ADS1115_COMP_0_GND); //comment line/change parameter to change channels

  adc.setAlertPinMode(ADS1115_ASSERT_AFTER_1); //needed in this sketch to enable alert pin (doesn't matter if you choose after 1,2 or 4)

  /* Set the conversion rate in SPS (samples per second)*/
  adc.setConvRate(ADS1115_128_SPS); //128 muestras / segundo

  adc.setMeasureMode(ADS1115_CONTINUOUS); // the conversion ready alert pin also works in continuous mode

  adc.setAlertPinToConversionReady(); //needed for this sketch

  Serial.println("ADS1115 Example Sketch - Continuious, Conversion Ready Alert Pin controlled");
  Serial.println();
  attachInterrupt(digitalPinToInterrupt(interruptPin), convReadyAlert, FALLING);
  //oldTime = micros();
  // Activar Radio LoRa de BastWAN
  Serial.println("LoRa Sender");
  pinMode(RFM_TCX_ON,OUTPUT);
  pinMode(RFM_SWITCH,OUTPUT);
  pinMode(LED_BUILTIN,OUTPUT);
  LoRa.setSignalBandwidth(125E3); // Ancho de Banda
  LoRa.setTxPower(17); //Potencia del Tx
  LoRa.setPins(SS,RFM_RST,RFM_DIO0);
  if (!LoRa.begin(915E6)) {
    Serial.println("Starting LoRa failed!");
    while (1);
  }
}

uint16_t count;
void loop() {
  buttonState = digitalRead(SW);
  count = 0;
  if (buttonState == LOW){
    digitalWrite(ledPin, LOW);
  //count = 0;
  //while(count<2700) {  // Tomamos 5 segundos de la señal ECG
    while(count<N) {  // Tomamos 8 segundos de la señal ECG
    if(convReady){
      //currTime = micros();
      readData[count].voltage = adc.getResult_mV(); // alternative: getResult_mV for Millivolt
      //float voltage = adc.getResult_V();
      //*short voltage = adc.getResult_mV();
      //readData[count].cvtTime = currTime - oldTime;
      count++;                  // get next reading
      //oldTime = currTime;
      convReady = false;  //reset ready indicator
      //Serial << voltage <<endl;
      }
        
  }
  //Serial<<"Time uSec  Voltage"<<endl;
  for (uint16_t i=0;i<N;i++) {  // display 4 readings
//    //Serial <<readData[i].cvtTime <<"  "<< readData[i].voltage <<endl;
    Serial << readData[i].voltage <<endl;
  }
  delay(1000);  // delay to change voltage
  convReady = false;  //reset ready indicator
 // oldTime = micros();
 /*** Preparando TransmisiónLoRa***/
for (uint16_t j=0; j<N;j++) // 30 Segundos Fs = 37 Hz
    {
    //int valor= analogRead(A0); // 427 us 
    //float ECG = valor * (3.3 / 1023.0); 
    LoRa.beginPacket(); // Transmisión modo Explicito 164 us
    digitalWrite(RFM_SWITCH,0); // 5 us
    //LoRa.print(valor); // 134 us
    LoRa.print(readData[j].voltage);
    LoRa.endPacket(); // 26130 us
    //delay(30); // retardo de 15 ms
    /*Cuenta los paquetes enviados*/
  //  num_paquetes= num + 1;
 }
// Serial.println("Los paquetes enviados son: ", num_paquetes);
}
else 
{
  digitalWrite(ledPin, HIGH);
}
}
