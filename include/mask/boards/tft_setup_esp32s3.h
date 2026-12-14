// =============================================================================
// ESP32-S3-WROOM-1/1U-N16R8 mask: ST7789 display, single-device SPI bus.
// NEW WIRING: GPIO35/36/37 belong to the module's Octal PSRAM and must not be used.
// Previous verified panel setup is archived under docs/archive/tft-config/.
// This pin assignment still needs testing on the assembled N16R8 module.
// Force-included by PlatformIO with USER_SETUP_LOADED=1.
// =============================================================================
#define USER_SETUP_INFO "mask_esp32s3_n16r8"

#define ST7789_DRIVER
#define TFT_WIDTH 135
#define TFT_HEIGHT 240
#define CGRAM_OFFSET

// Default SPI2/FSPI; SPI0/1 stay reserved for module flash/PSRAM.
#define TFT_MOSI 11
#define TFT_SCLK 12
#define TFT_DC 13
#define TFT_RST 14
// Backlight (BLK, module pad 23): active HIGH via the display's on-board transistor.
#define TFT_BL 21
#define TFT_BACKLIGHT_ON HIGH
// Wire the display CS to GND: it is the only SPI device on this bus.
#define TFT_CS -1
#define TOUCH_CS -1

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY 40000000
#define SPI_READ_FREQUENCY 20000000
#define SPI_TOUCH_FREQUENCY 2500000
