#pragma once
#include <Arduino.h>
#include <Wire.h>
// Minimal SSD1306 128x64 text driver. One 16-byte I2C chunk per loop, not a blocking full-frame write.
class OledStatus {
  uint8_t address=0, pixels[1024]{};
  uint16_t offset=1024;
  bool command(const uint8_t *p,unsigned n) {
    Wire.beginTransmission(address); Wire.write(uint8_t(0));
    for(unsigned i=0;i<n;i++) Wire.write(p[i]);
    return Wire.endTransmission()==0;
  }
  static const uint8_t* glyph(char c) {
    static const uint8_t letters[26][5]={
      {126,17,17,17,126},{127,73,73,73,54},{62,65,65,65,34},{127,65,65,34,28},
      {127,73,73,73,65},{127,9,9,9,1},{62,65,73,73,122},{127,8,8,8,127},
      {0,65,127,65,0},{32,64,65,63,1},{127,8,20,34,65},{127,64,64,64,64},
      {127,2,12,2,127},{127,4,8,16,127},{62,65,65,65,62},{127,9,9,9,6},
      {62,65,81,33,94},{127,9,25,41,70},{70,73,73,73,49},{1,1,127,1,1},
      {63,64,64,64,63},{31,32,64,32,31},{63,64,56,64,63},{99,20,8,20,99},
      {7,8,112,8,7},{97,81,73,69,67}};
    static const uint8_t digits[10][5]={{62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},
      {33,65,69,75,49},{24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},
      {1,113,9,5,3},{54,73,73,73,54},{6,73,73,41,30}};
    static const uint8_t space[5]={},dash[5]={8,8,8,8,8},dot[5]={0,96,96,0,0};
    if(c>='a'&&c<='z') c -= 'a'-'A';
    if(c>='A'&&c<='Z') return letters[c-'A'];
    if(c>='0'&&c<='9') return digits[c-'0'];
    return c=='-'?dash:c=='.'?dot:space;
  }
 public:
  bool ok=false;
  bool begin(uint8_t a) {
    address=a;
    offset=1024;
    const uint8_t init[]={0xAE,0xD5,0x80,0xA8,0x3F,0xD3,0x00,0x40,0x8D,0x14,
      0x20,0x00,0xA1,0xC8,0xDA,0x12,0x81,0x7F,0xD9,0xF1,0xDB,0x40,0xA4,0xA6,0x2E,0xAF};
    ok=command(init,sizeof(init)); return ok;
  }
  bool idle() const { return offset>=1024; }
  void screen(const char *a,const char *b,const char *c,const char *d) {
    if(offset<1024) return;
    memset(pixels,0,sizeof(pixels)); const char* lines[]={a,b,c,d};
    for(unsigned row=0;row<4;row++)for(unsigned col=0;lines[row][col] && col<21;col++){
      const uint8_t* g=glyph(lines[row][col]);
      for(unsigned x=0;x<5;x++)pixels[row*256+col*6+x]=g[x];
    }
    const uint8_t area[]={0x21,0,127,0x22,0,7};
    if(!(ok=command(area,sizeof(area)))) return;
    offset=0;
  }
  void pump() {
    if(!ok || offset>=1024)return;
    Wire.beginTransmission(address);Wire.write(uint8_t(0x40));
    for(unsigned i=0;i<16;i++)Wire.write(pixels[offset+i]);
    ok=Wire.endTransmission()==0;offset+=16;
  }
};
