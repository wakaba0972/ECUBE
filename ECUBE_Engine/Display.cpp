#include "Animation.h"
#include <driver/spi_master.h>
#include <string.h>
namespace { constexpr int PIN_MOSI=23,PIN_SCLK=18,PIN_DC=2,PIN_RST=4,BL_PIN=5,SPI_HZ=40000000,SCREEN_W=240,STRIP_H=16; constexpr size_t STRIP_BYTES=240*16*2; spi_device_handle_t lcd; uint16_t* dmaBuffer[2];
void sendBytes(bool data, const uint8_t *bytes, size_t len) {
  digitalWrite(PIN_DC, data ? HIGH : LOW);
  spi_transaction_t tr = {};
  tr.length = len * 8;
  if (len <= 4) {
    tr.flags = SPI_TRANS_USE_TXDATA;
    memcpy(tr.tx_data, bytes, len);
  } else tr.tx_buffer = bytes;
  ESP_ERROR_CHECK(spi_device_transmit(lcd, &tr));
}
void cmd(uint8_t c, const uint8_t *data, size_t len) {
  sendBytes(false, &c, 1);
  if (data && len) sendBytes(true, data, len);
}
void setWindow(int x, int y, int w, int h) {
  int x1 = x+w-1, y1 = y+h-1;
  uint8_t cols[] = {uint8_t(x>>8),uint8_t(x),uint8_t(x1>>8),uint8_t(x1)};
  uint8_t rows[] = {uint8_t(y>>8),uint8_t(y),uint8_t(y1>>8),uint8_t(y1)};
  cmd(0x2A, cols, 4); cmd(0x2B, rows, 4); cmd(0x2C, nullptr, 0);
}
uint8_t backlightLevel=100;
bool backlightEnabled=true, pwmReady=false;
void applyBacklight(){
  uint8_t level=backlightEnabled?backlightLevel:0;
  if(pwmReady) ledcWrite(BL_PIN, 255-(uint32_t(level)*255+50)/100);
  else digitalWrite(BL_PIN,level?LOW:HIGH);
}
void initLCD() {
  pinMode(PIN_DC, OUTPUT); pinMode(PIN_RST, OUTPUT);
  pinMode(BL_PIN, OUTPUT); digitalWrite(BL_PIN, LOW);
  pwmReady=ledcAttach(BL_PIN,5000,8);
  if(!pwmReady) Serial.println("Backlight PWM unavailable; using on/off");
  applyBacklight();
  spi_bus_config_t bus = {};
  bus.mosi_io_num = PIN_MOSI; bus.miso_io_num = -1; bus.sclk_io_num = PIN_SCLK;
  bus.quadwp_io_num = -1; bus.quadhd_io_num = -1;
  bus.max_transfer_sz = STRIP_BYTES;
  ESP_ERROR_CHECK(spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO));
  spi_device_interface_config_t dev = {};
  dev.clock_speed_hz = SPI_HZ; dev.mode = 3; dev.spics_io_num = -1;
  dev.queue_size = 1; dev.flags = SPI_DEVICE_HALFDUPLEX;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI3_HOST, &dev, &lcd));
  for (int i=0;i<2;++i) {
    dmaBuffer[i] = (uint16_t*)heap_caps_malloc(STRIP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!dmaBuffer[i]) { Serial.println("DMA allocation failed"); while(true) delay(1000); }
  }
  digitalWrite(PIN_RST,HIGH); delay(10); digitalWrite(PIN_RST,LOW); delay(20);
  digitalWrite(PIN_RST,HIGH); delay(150);
  cmd(0x01, nullptr, 0); delay(150); cmd(0x11, nullptr, 0); delay(120);
  uint8_t colmod=0x55, madctl=0x00;
  cmd(0x3A,&colmod,1); cmd(0x36,&madctl,1);
  cmd(0x21, nullptr, 0); cmd(0x13, nullptr, 0); cmd(0x29, nullptr, 0); delay(120);
  Serial.println("Native SPI DMA initialized");
}
 }
void displayBegin(){initLCD();}
void displayFrame(Animation& a){
 setWindow(0,0,240,240);digitalWrite(PIN_DC,HIGH);spi_transaction_t tr={};bool pending=false;int current=0;
 for(int y=0;y<240;y+=16){auto* buf=dmaBuffer[current];a.renderStrip(buf,y);for(int i=0;i<240*16;++i)buf[i]=__builtin_bswap16(buf[i]);
 if(pending){spi_transaction_t* done;ESP_ERROR_CHECK(spi_device_get_trans_result(lcd,&done,portMAX_DELAY));}
 tr={};tr.length=STRIP_BYTES*8;tr.tx_buffer=buf;ESP_ERROR_CHECK(spi_device_queue_trans(lcd,&tr,portMAX_DELAY));pending=true;current^=1;}
 if(pending){spi_transaction_t* done;ESP_ERROR_CHECK(spi_device_get_trans_result(lcd,&done,portMAX_DELAY));}
}

void displayBacklight(bool on){backlightEnabled=on;applyBacklight();}
void displayBrightness(uint8_t percent){backlightLevel=percent>100?100:percent;applyBacklight();}
