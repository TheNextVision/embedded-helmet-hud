// =============================================================================
// Iron Man Helmet HUD — TFT_eSPI setup: ESP32-C3 (esp32-c3-devkitm-1)
//
// PROVISIONAL PIN ASSIGNMENT — the C3 is the current test board and none of
// these pins has been verified on real hardware yet.
//
// platformio.ini force-includes this file and defines USER_SETUP_LOADED, so the
// registry copy of TFT_eSPI never loads its own User_Setup.h. Keep the file
// self-contained: every option TFT_eSPI needs must be defined here.
// =============================================================================
#define USER_SETUP_INFO "mask_esp32c3"

// Panel driver and geometry (portrait; tft.setRotation(1) turns it landscape).
#define ST7789_DRIVER
#define TFT_WIDTH 135
#define TFT_HEIGHT 240
#define CGRAM_OFFSET

// Hardware SPI. On the C3 this is FSPI, so USE_HSPI_PORT must NOT be defined.
// Chosen pins avoid the USB pins (18/19), UART0 (20/21), the strapping pins
// (2/8/9) and the SPI flash pins (12..17).
#define TFT_MOSI 6
#define TFT_SCLK 4
// Only one SPI device: wire the display CS directly to GND.
// TFT_eSPI must not toggle a CS GPIO; GPIO7 is now available for other use.
#define TFT_CS -1
#define TFT_DC 5
#define TFT_RST 10
#define TOUCH_CS -1

// Fonts used by TFT_eSPI's own text API (LVGL provides its own fonts).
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
