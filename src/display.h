#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include "pins.h"

class RadarDisplay : public lgfx::LGFX_Device {
  lgfx::Panel_GC9A01 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;

 public:
  RadarDisplay() {
    {
      auto c = bus_.config();
      c.spi_host = VSPI_HOST;
      c.spi_mode = 0;
      c.freq_write = 80000000;  // use 40000000 if long wires cause glitches
      c.spi_3wire = true;       // the module has no data-out pin
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = PIN_TFT_SCL;
      c.pin_mosi = PIN_TFT_SDA;
      c.pin_miso = -1;
      c.pin_dc = PIN_TFT_DC;
      bus_.config(c);
      panel_.setBus(&bus_);
    }
    {
      auto c = panel_.config();
      c.pin_cs = PIN_TFT_CS;
      c.pin_rst = PIN_TFT_RES;
      c.pin_busy = -1;
      c.panel_width = 240;
      c.panel_height = 240;
      c.readable = false;
      c.invert = true;      // if the colours look like a negative, flip this
      c.rgb_order = false;  // if red and blue are swapped, flip this
      c.bus_shared = false;
      panel_.config(c);
    }
    {
      auto c = light_.config();
      c.pin_bl = PIN_TFT_BLK;
      c.invert = false;
      c.freq = 12000;
      c.pwm_channel = 7;
      light_.config(c);
      panel_.setLight(&light_);
    }
    setPanel(&panel_);
  }
};
