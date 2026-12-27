#ifndef ONEHOME_UART_H
#define ONEHOME_UART_H
#include <Arduino.h>

// Request/response at the configured UART baud rate, short ASCII frames.
// @ + type + 4 hex sequence digits + 2 hex mask + 2 hex CRC8 + newline.
// CRC detects transmission errors; it is not cryptographic authentication.
namespace OHUart {
struct Packet {char kind;uint16_t seq;uint8_t mask;};
static uint8_t crc8(const Packet& p){
  uint8_t c=0;
  const uint8_t bytes[]={uint8_t(p.kind),uint8_t(p.seq>>8),uint8_t(p.seq),p.mask};
  for(uint8_t b:bytes){c^=b;for(uint8_t i=0;i<8;i++)c=(c&0x80)?uint8_t((c<<1)^7):uint8_t(c<<1);}
  return c;
}
static char hex(uint8_t n){return "0123456789ABCDEF"[n&15];}
static int digit(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;}
static void encode(const Packet& p,char (&out)[12]){
  out[0]='@';out[1]=p.kind;
  for(uint8_t i=0;i<4;i++)out[2+i]=hex(uint8_t(p.seq>>(12-4*i)));
  out[6]=hex(p.mask>>4);out[7]=hex(p.mask);
  uint8_t check=crc8(p);out[8]=hex(check>>4);out[9]=hex(check);
  out[10]='\n';out[11]=0;
}
template<class Port> static void send(Port& port,const Packet& p){
  char out[12];encode(p,out);port.write(reinterpret_cast<const uint8_t*>(out),11);
}
class Parser {
  char b[10];
  uint8_t n=0;
public:
  void reset(){n=0;}
  bool feed(char c,Packet& p){
    if(c=='@'){b[0]=c;n=1;return false;}
    if(!n)return false;
    if(c=='\n'){
      if(n!=10){n=0;return false;}n=0;
      uint32_t v=0;
      for(uint8_t i=2;i<10;i++){int d=digit(b[i]);if(d<0)return false;v=(v<<4)|uint32_t(d);}
      Packet tmp={b[1],uint16_t(v>>16),uint8_t(v>>8)};
      if(crc8(tmp)!=uint8_t(v))return false;
      p=tmp;return true;
    }
    if(n>=sizeof(b)){n=0;return false;}
    b[n++]=c;return false;
  }
};
}

#endif // ONEHOME_UART_H
