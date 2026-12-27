#include <WiFi.h>
#include <esp_random.h>
#include <HardwareSerial.h>
#include "OneHomeUart.h"
#include "OneHomeLocalConfig.h"
#include <HTTPClient.h>
#include <Preferences.h>
#include <ESPmDNS.h>

const char* AP_SSID="OneHome-Setup";
const char* AP_PASSWORD=ONEHOME_AP_PASSWORD;
const char* NODE_KEY=ONEHOME_NODE_KEY;
static_assert(sizeof(ONEHOME_AP_PASSWORD)>=9 && sizeof(ONEHOME_AP_PASSWORD)<=64, "Configure local AP password (8-63 characters)");
static_assert(sizeof(ONEHOME_NODE_KEY)>=25 && sizeof(ONEHOME_NODE_KEY)<=64, "Configure local node key (24-63 characters)");
char nodeId[24], lanSSID[33]="",lanPass[65]="",lanIP[24]="";
// OneHome v0.4.1 - Wi-Fi to UART bridge (XIAO ESP32S3).
// Native USB CDC must be enabled for Serial logs; UART1 pins are set in OneHomeLocalConfig.h.
HardwareSerial relayPort(1);
static uint16_t sequence=0;
static uint32_t sessionNonce=0;
static char bootToken[9];
static bool unoReady=false,logLinkDown=false;
static uint8_t confirmedMask=0;
bool usingLAN=false, wasConnected=false, mdns=false;
enum BeatResult {BeatOK,BeatNetworkError,BeatLinkDown};
BeatResult heartbeat();
void renewSession(){
  uint32_t n=esp_random();if(!n||n==sessionNonce)n=sessionNonce+1;
  if(!n)n=1;sessionNonce=n;
  snprintf(bootToken,sizeof(bootToken),"%08lX",(unsigned long)n);
}
void linkDown(){
  unoReady=false;digitalWrite(LED_BUILTIN,HIGH);
  if(!logLinkDown){Serial.println("OneHome: UNO offline / check UART");logLinkDown=true;}
}
bool exchange(const OHUart::Packet& request,OHUart::Packet& answer,bool query){
  while(relayPort.available())relayPort.read();
  OHUart::Parser parser;
  OHUart::send(relayPort,request);
  uint32_t start=millis();
  while(uint32_t(millis()-start)<450){
    while(relayPort.available()){
      OHUart::Packet p;
      if(parser.feed(char(relayPort.read()),p)&&p.seq==request.seq&&
          (query?(p.kind=='R'||p.kind=='B'):p.kind=='A')){
        answer=p;return true;
      }
    }
    delay(1);
  }
  return false;
}
bool queryUno(uint16_t& seq,uint8_t& mask){
  seq=++sequence;OHUart::Packet reply;
  if(!exchange({'Q',seq,0},reply,true)){linkDown();return false;}
  if(!unoReady||reply.kind=='B')renewSession();
  if(!unoReady)Serial.println("OneHome: UNO online");
  unoReady=true;logLinkDown=false;mask=reply.mask;confirmedMask=mask;
  digitalWrite(LED_BUILTIN,(mask&1)?LOW:HIGH);
  return true;
}
bool parseCommands(const String& command,uint8_t oldMask,uint8_t& result){
  if(command.length()!=10||command[0]!='8'||command[1]!=':')return false;
  for(uint8_t i=0;i<8;i++)if(command[i+2]!='K'&&command[i+2]!='0'&&command[i+2]!='1')return false;
  result=oldMask;
  for(uint8_t i=0;i<8;i++){
    if(command[i+2]=='1')result|=uint8_t(1U<<i);
    else if(command[i+2]=='0')result&=uint8_t(~(1U<<i));
  }
  return true;
}
bool setUno(uint16_t seq,uint8_t mask){
  OHUart::Packet reply;
  if(!exchange({'S',seq,mask},reply,false)||reply.mask!=mask){linkDown();return false;}
  if(confirmedMask!=reply.mask)Serial.printf("[OneHome] UNO mask: %02X\n",reply.mask);
  confirmedMask=reply.mask;digitalWrite(LED_BUILTIN,(mask&1)?LOW:HIGH);return true;
}

uint32_t attemptAt=0,lastBeat=0;
uint8_t failed=0;
Preferences prefs;

void copyText(char* out,size_t cap,const char* in){snprintf(out,cap,"%s",in);}
int hexDigit(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:c>='a'&&c<='f'?c-'a'+10:-1;}
bool decode(const String& in,char* out,size_t cap){
  if(in.length()%2||in.length()/2>=cap)return false;
  size_t len=in.length()/2;
  for(size_t i=0;i<len;++i){int hi=hexDigit(in[i*2]),lo=hexDigit(in[i*2+1]);if(hi<0||lo<0)return false;out[i]=char(hi*16+lo);if(!out[i])return false;}
  out[len]=0;return true;
}
void connectMode(bool lan){
  if(mdns){MDNS.end();mdns=false;}
  usingLAN=lan&&lanSSID[0];wasConnected=false;failed=0;attemptAt=millis();
  WiFi.disconnect(false,false);
  WiFi.begin(usingLAN?lanSSID:AP_SSID,usingLAN?lanPass:AP_PASSWORD);
  Serial.println(usingLAN?"OneHome: router":"OneHome: AP");
}
void receiveProfile(const String& reply){
  if(usingLAN)return;
  int p1=reply.indexOf('\n');if(p1<0)return;
  int p2=reply.indexOf('\n',p1+1);if(p2<0)return;
  int p3=reply.indexOf('\n',p2+1);if(p3<0)return;
  char ssid[33]={},pass[65]={};
  String ipStr=reply.substring(p3+1);IPAddress ip;
  if(!decode(reply.substring(p1+1,p2),ssid,sizeof(ssid))||!ssid[0]||
     !decode(reply.substring(p2+1,p3),pass,sizeof(pass))||
     !ip.fromString(ipStr.c_str())||ipStr.length()>=sizeof(lanIP))return;
  if(strcmp(lanSSID,ssid)||strcmp(lanPass,pass)||strcmp(lanIP,ipStr.c_str())){
    copyText(lanSSID,sizeof(lanSSID),ssid);copyText(lanPass,sizeof(lanPass),pass);copyText(lanIP,sizeof(lanIP),ipStr.c_str());
    prefs.putString("ssid",lanSSID);prefs.putString("pass",lanPass);prefs.putString("ip",lanIP);
    Serial.println("OneHome: zapisano profil LAN");
  }
}
BeatResult heartbeat(){
  uint8_t mask;uint16_t seq;
  // Do not advertise virtual states or mark channels online without UNO.
  if(!queryUno(seq,mask))return BeatLinkDown;
  WiFiClient client;HTTPClient http;
  String address=usingLAN?String(lanIP):String("192.168.4.1");
  if(!address.length())return BeatNetworkError;
  String url=String("http://")+address+"/api/node8";
  http.setConnectTimeout(1000);http.setTimeout(1000);
  if(!http.begin(client,url))return BeatNetworkError;
  http.setAuthorization("onehome-node",NODE_KEY);http.addHeader("Content-Type","application/x-www-form-urlencoded");
  String state;for(int i=0;i<8;++i)state+=(mask&(1U<<i))?'1':'0';
  String form=String("id=")+nodeId+"&state="+state+"&boot="+bootToken+"&mode=gpio";
  if(http.POST(form)!=200){http.end();return BeatNetworkError;}
  String reply=http.getString();http.end();
  int p=reply.indexOf('\n');String command=p<0?reply:reply.substring(0,p);
  uint8_t next;
  if(!parseCommands(command,mask,next))return BeatNetworkError;
  // Only a valid panel response renews UNO's 15-second safety timer.
  if(!setUno(seq,next))return BeatLinkDown;
  receiveProfile(reply);return BeatOK;
}
void setup(){
  Serial.begin(115200);pinMode(LED_BUILTIN,OUTPUT);digitalWrite(LED_BUILTIN,HIGH);
  relayPort.begin(ONEHOME_UART_BAUD,SERIAL_8N1,ONEHOME_XIAO_RX,ONEHOME_XIAO_TX);
  renewSession();sequence=(uint16_t)esp_random();
  snprintf(nodeId,sizeof(nodeId),"XIAO-%012llX",(unsigned long long)(ESP.getEfuseMac()&0xFFFFFFFFFFFFULL));
  prefs.begin("onehome-node",false);
  copyText(lanSSID,sizeof(lanSSID),prefs.getString("ssid","").c_str());
  copyText(lanPass,sizeof(lanPass),prefs.getString("pass","").c_str());
  copyText(lanIP,sizeof(lanIP),prefs.getString("ip","").c_str());
  Serial.println(nodeId);WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(false);connectMode(false);
}
void loop(){
  uint32_t now=millis();bool connected=WiFi.status()==WL_CONNECTED;
  if(!connected){
    if(wasConnected){wasConnected=false;attemptAt=now;if(mdns){MDNS.end();mdns=false;}}
    if(uint32_t(now-attemptAt)>12000)connectMode(!usingLAN);
    delay(50);return;
  }
  if(!wasConnected){
    wasConnected=true;failed=0;lastBeat=now-1000;
    if(usingLAN)mdns=MDNS.begin(nodeId);
  }
  if(uint32_t(now-lastBeat)>=1000){
    lastBeat=now;
    BeatResult result=heartbeat();
    if(result==BeatOK||result==BeatLinkDown)failed=0;
    else if(++failed>=3&&usingLAN&&mdns){
      char host[]="onehome";IPAddress ip=MDNS.queryHost(host,1100);
      String found=ip.toString();
      if(found!="0.0.0.0"&&found.length()<sizeof(lanIP)&&found!=lanIP){copyText(lanIP,sizeof(lanIP),found.c_str());prefs.putString("ip",lanIP);failed=0;}
    }
    if(failed>=12)connectMode(!usingLAN);
  }delay(20);
}
