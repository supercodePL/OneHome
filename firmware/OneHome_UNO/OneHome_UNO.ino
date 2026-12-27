// OneHome v0.4.1 - Arduino UNO R3 (ATmega328P).
// Active LOW relay module. Initial test: leave relay module disconnected.
#include <SoftwareSerial.h>
#include "OneHomeUart.h"
#include "OneHomeLocalConfig.h"

const uint8_t RX_PIN=10,TX_PIN=11;
const uint8_t RELAY_PINS[8]={2,3,4,5,6,7,8,9};
const uint32_t FAILSAFE_MS=15000,QUERY_WINDOW_MS=5000;
SoftwareSerial linkPort(RX_PIN,TX_PIN);
OHUart::Parser parser;
uint8_t relayMask=0;
bool armed=false,queryValid=false;
uint16_t querySeq=0;
uint32_t lastSet=0,queryAt=0;

void applyMask(uint8_t mask){
  for(uint8_t i=0;i<8;i++)digitalWrite(RELAY_PINS[i],(mask&(1U<<i))?LOW:HIGH);
  digitalWrite(LED_BUILTIN,(mask&1)?HIGH:LOW);
  if(mask!=relayMask){
    for(uint8_t i=0;i<8;i++)if((mask^relayMask)&(1U<<i)){
      Serial.print(F("R"));Serial.print(i+1);Serial.println((mask&(1U<<i))?F(" ON"):F(" OFF"));
    }
  }
  relayMask=mask;
}
void safetyTick(){
  uint32_t now=millis();
  if(armed&&uint32_t(now-lastSet)>=FAILSAFE_MS){
    applyMask(0);armed=false;queryValid=false;
    Serial.println(F("OneHome: timeout - all OFF"));
  }
  if(queryValid&&uint32_t(now-queryAt)>QUERY_WINDOW_MS)queryValid=false;
}
void handlePacket(const OHUart::Packet& p){
  safetyTick();
  if(p.kind=='Q'&&p.mask==0){
    querySeq=p.seq;queryAt=millis();queryValid=true;
    OHUart::send(linkPort,{armed?'R':'B',p.seq,relayMask});
  }else if(p.kind=='S'&&queryValid&&p.seq==querySeq){
    // A SET is accepted only following a fresh query with the same sequence.
    // After reboot/timeout, stale SET messages cannot energise outputs.
    queryValid=false;applyMask(p.mask);lastSet=millis();armed=true;
    OHUart::send(linkPort,{'A',p.seq,relayMask});
  }
}
void setup(){
  // On AVR, pre-load HIGH before configuring a pin as an output.
  // Hardware pull-ups hold the low-trigger inputs off during reset.
  for(uint8_t pin:RELAY_PINS){digitalWrite(pin,HIGH);pinMode(pin,OUTPUT);}
  pinMode(LED_BUILTIN,OUTPUT);digitalWrite(LED_BUILTIN,LOW);
  Serial.begin(115200);linkPort.begin(ONEHOME_UART_BAUD);
  // SoftwareSerial enables the RX pull-up by default. Disable its 5 V pull-up.
  pinMode(RX_PIN,INPUT);digitalWrite(RX_PIN,LOW);
  Serial.println(F("OneHome UNO: ready, all OFF"));
}
void loop(){
  safetyTick();
  while(linkPort.available()){
    OHUart::Packet p;
    if(parser.feed(char(linkPort.read()),p))handlePacket(p);
  }
}
