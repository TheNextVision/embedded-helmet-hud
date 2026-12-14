// =============================================================================
// Iron Man Helmet HUD — TFT_eSPI setup: classic ESP32 (esp32doit-devkit-v1)
//
// Pins carried over from the older docs/archive/tft-config/User_Setups/
// User_Setup_ESP32_ST7789_135x240.h, which was used with this panel before the
// S3 board. They are a starting point, not a verified harness.
//
// platformio.ini force-includes this file and defines USER_SETUP_LOADED, so the
// registry copy of TFT_eSPI never loads its own User_Setup.h.
// =============================================================================
#define USER_SETUP_INFO "mask_esp32"

// Panel driver and geometry (portrait; tft.setRotation(1) turns it landscape).
#define ST7789_DRIVER
#define TFT_WIDTH 135
#define TFT_HEIGHT 240
#define CGRAM_OFFSET

// Hardware SPI on the default VSPI port, so USE_HSPI_PORT stays undefined.
// TFT_CS = -1 means the display's CS is tied low on the module; TFT_eSPI then
// does not toggle a chip-select pin.
#define TFT_MOSI 23
#define TFT_SCLK 18
#define TFT_CS -1
#define TFT_DC 16
#define TFT_RST 17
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
