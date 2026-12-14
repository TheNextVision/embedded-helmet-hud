# ESP32-C3 mask wiring example

**Alternative reference:** the selected mask now uses an [S3-N16R8 module](s3-module-wiring.md).
This C3 example remains available for comparison.

A proposed wiring plan for **the small USB-C board in the supplied pinout**, with
an ESP32-C3FN4 according to the product description. This is an example for that
board, not an unchanged DevKitM-1 wiring plan, and has not been tested on the helmet.

![ESP32-C3 mask wiring example: display, shared RGBW eyes, UART and I2C IMU](../assets/wiring/esp32c3-mask-wiring.png)

## Pin assignment

Read the board with its USB connector at the top, as in the illustration. The
pinout shows **13 header GPIOs**: GPIO0–10 and GPIO20/21. GPIO18/19 are reserved
for native USB, rather than counted as spare header pins. The listing's phrase
"11xGPIO (PWM)" does not mean 11 independent LEDC PWM channels; the C3 has six.

| Function | Board pin | Connection |
| --- | --- | --- |
| Display clock | GPIO4 | ST7789 SCLK / SCL |
| Display data | GPIO6 | ST7789 MOSI / SDA; this label means SPI data on the display |
| Display command/data | GPIO5 | ST7789 DC |
| Display reset | GPIO10 | ST7789 RST / RES |
| Display chip select | **GND** | ST7789 CS; `TFT_CS=-1`, no CS GPIO |
| Eyes: red | GPIO0 | R driver control inputs for both eyes |
| Eyes: green | GPIO1 | G driver control inputs for both eyes |
| Eyes: blue | GPIO3 | B driver control inputs for both eyes |
| Eyes: white | GPIO7 | W driver control inputs for both eyes |
| Mask UART receive | GPIO20 | Main-controller **TX** |
| Mask UART transmit | GPIO21 | Main-controller **RX** |
| IMU I2C data | GPIO2 | IMU SDA, with pull-up to 3.3 V |
| IMU I2C clock | GPIO9 | IMU SCL, with pull-up to 3.3 V |
| Shared reference | GND | Main-controller, display, IMU and eye-driver grounds |
| Reserved | GPIO8 | On-board LED; not used for the mask peripherals |

The application consumes **12 header GPIOs**, leaving GPIO8 unused for external
connections. Native USB remains available through the board's USB connector. There
is no allocated IMU interrupt or backlight PWM pin; the IMU example assumes polling.
Display MISO is not connected. Backlight power and IMU VCC must follow the actual
module specifications; they are not additional GPIO assignments in this example.

## Boot pins and the on-board LED

The first pinout labels GPIO8 as a WS2812 data input; the accompanying listing
instead says "blue light: GPIO8". This plan deliberately leaves GPIO8 alone, so
neither LED variant loads the I2C bus.

GPIO2 and GPIO9 are strapping pins. Use pull-ups on SDA/SCL to **3.3 V**, accounting
for any resistors already fitted on the IMU module. A typical starting value is
4.7 kΩ, to be checked against the actual bus capacitance and speed; see
[Espressif's I2C pull-up guidance](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/i2c.html). GPIO9 must be
HIGH for normal flash boot. Espressif also recommends pulling GPIO2 HIGH. An IMU
that holds either line LOW during reset requires further investigation before
this pin plan is used. GPIO8 must be HIGH when GPIO9 is deliberately LOW to enter
download mode; verify that the actual board's LED/reset circuit permits this.

GPIO9 is also the BOOT button: pressing it pulls the example's SCL line LOW. Do
not use BOOT as a normal application button while communicating with the IMU.
After resetting into download mode, program the board without running the I2C bus.

See Espressif's [boot configuration table](https://documentation.espressif.com/esp32-c3_datasheet_en.html)
and [GPIO restrictions](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-reference/peripherals/gpio.html).

## Eye driver wiring

The four GPIOs carry control signals, not LED load current. Each signal controls
the corresponding left and right low-side transistor stages. Keep individual
current limiting for each LED branch and gate/base components for each driver.
See [Eye lighting](eyes.md#wiring-shared-control-separate-led-branches) for the circuit;
the shared-control concept applies even though its active ESP32/S3 pin tables differ.

## Power: check before connecting

The supplied listing specifies external supply through the **5V and GND** pins,
claims a 3.3–5.6 V input range, and explicitly prohibits simultaneous USB and
external supply. Its voltage-range claim does not establish that the 3.3 V rail
will remain regulated at the lower end of that range.

The helmet currently plans a regulated **3.3 V feed from the main controller**.
The exact regulator circuit of this board is not available, so this illustration
does **not** approve feeding that rail into either the 5V pin or the 3V3 pin.
Before using the example, establish whether the 3V3 pin can safely accept regulated
3.3 V and whether reverse current through the regulator/USB path is prevented.
Otherwise the board's power arrangement needs to change. Do not connect both USB
power and the external supply together; follow the listing's restriction. For
USB-powered debugging, disconnect the external supply and prevent backfeeding
through powered peripherals.

All UART and I2C logic signals in this example are **3.3 V**.

## Firmware status

The active `mask_esp32c3` environment still identifies the **DevKitM-1** and has
`MASK_ENABLE_EYES=0`. The display assignment already matches this example,
including CS tied to GND. The eye, UART and IMU assignments above are a proposed
wiring example, not newly enabled peripherals.

Before using the complete wiring:

1. Confirm the actual board's pin labels, native USB connection and power circuit.
2. Configure debug output for **native USB CDC**, so startup logs do not appear on
   the main-controller UART. In this project's Arduino core, this involves
   `ARDUINO_USB_MODE=1` and `ARDUINO_USB_CDC_ON_BOOT=1`.
3. Assign the four C3 eye pins, confirm the driver circuit, and enable the eyes.
4. Implement the main-controller link on a dedicated UART (for example UART1 mapped
   to RX20/TX21) and the IMU on `Wire` with SDA2/SCL9.
5. Verify power-up, reset, download mode, display operation and IMU communication
   with the connected peripherals. ROM boot messages can still appear on UART0
   TX21 before the application starts; the main-controller frame parser must
   ignore this boot output and resynchronise on valid protocol frames.

Do not attach another transmitter to GPIO20 on a DevKitM-1: its USB-UART bridge
already drives that input. This example assumes a native-USB board without that
bridge connection. See [USB Serial/JTAG documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32c3/api-guides/usb-serial-jtag-console.html).

## Illustration provenance

AI-assisted annotation of a user-supplied board pinout using the built-in Imagegen
tool. The retailer description is reference material, not a verified board
schematic. The pin table and constraints above are the source of truth for this
example. [Generation and correction prompts](../assets/wiring/esp32c3-mask-wiring.prompt.txt)
are retained alongside the final illustration.
