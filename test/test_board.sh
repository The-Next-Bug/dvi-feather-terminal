#!/usr/bin/env bash
# src/board/board.h's compile-time checks: every boards/*.h (and
# boards/experimental/*.h) passes them,
# and pin mistakes stop the build with the right message. board.h only
# needs pico.h for the board header, so a stub stands in for the SDK.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CC="${CC:-cc}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
failures=0

# check NAME EXPECT [LINE...]: board.h with the stub pico.h, whose last
# lines are LINE...; EXPECT is "" to pass, else part of the #error text.
# $after: lines after board.h (checks on what it derives).
after=""
check() {
  local name=$1 expect=$2 out
  shift 2
  {
    echo '#define pico_board_cmake_set(var, value)'
    echo '#define pico_board_cmake_set_default(var, value)'
    printf '%s\n' "$@"
    echo '#if PICO_RP2350A'
    echo '#define NUM_BANK0_GPIOS 30u'
    echo '#else'
    echo '#define NUM_BANK0_GPIOS 48u'
    echo '#endif'
  } > "$work/pico.h"
  printf '#include "%s"\n%s\n' "$ROOT/src/board/board.h" "$after" > "$work/test.c"
  if out="$("$CC" -fsyntax-only -I"$work" -I"$ROOT/lib/pico-sdk/src/boards/include" \
      "$work/test.c" 2>&1)"; then
    [[ -z "$expect" ]] && return
    echo "FAIL $name: built, expected: $expect"
  else
    [[ -n "$expect" && "$out" == *"$expect"* ]] && return
    echo "FAIL $name: expected ${expect:-success}, got:"
    echo "$out"
  fi
  failures=$((failures + 1))
}

# has_cts BOARD: the header names a CTS pin.
has_cts() {
  printf '%s\n' '#define pico_board_cmake_set(var, value)' '#define pico_board_cmake_set_default(var, value)' \
    "#include \"$1\"" '#ifndef BOARD_UART_CTS_PIN' '#error no CTS' '#endif' |
    "$CC" -fsyntax-only -I"$ROOT/lib/pico-sdk/src/boards/include" -x c - 2>/dev/null
}

# has_modem BOARD: the header names a modem chip.
has_modem() {
  printf '%s\n' '#define pico_board_cmake_set(var, value)' '#define pico_board_cmake_set_default(var, value)' \
    "#include \"$1\"" '#if !defined(BOARD_MODEM_ESP8266) && !defined(BOARD_MODEM_ESP32C3)' '#error no modem' '#endif' |
    "$CC" -fsyntax-only -I"$ROOT/lib/pico-sdk/src/boards/include" -x c - 2>/dev/null
}

# Every board passes; one with CTS/RTS pins offers RTS/CTS (the Flow
# control setting), one without (their pins have another job: the
# Adalogger's RTC) does not; one naming a modem has BOARD_HAS_MODEM.
for board in "$ROOT"/boards/*.h "$ROOT"/boards/experimental/*.h; do
  rtscts=0
  if has_cts "$board"; then
    rtscts=1
  fi
  modem=0
  if has_modem "$board"; then
    modem=1
  fi
  after="#if BOARD_HAS_RTSCTS != $rtscts
#error BOARD_HAS_RTSCTS is not $rtscts
#endif
#if BOARD_HAS_MODEM != $modem
#error BOARD_HAS_MODEM is not $modem
#endif"
  check "$(basename "$board")" "" "#include \"$board\""
done
after=""

# The DVI Sock's pins, to change one or two at a time.
sock='#include "'"$ROOT"'/boards/pico2-dvi-sock.h"'
set_pin() { echo "#undef $1"; echo "#define $1 $2"; }

check "clock pair swapped" "" "$sock" "$(set_pin BOARD_DVI_CLK_P_PIN 15)" "$(set_pin BOARD_DVI_CLK_N_PIN 14)"
check "lanes reordered" "" "$sock" "$(set_pin BOARD_DVI_D0_P_PIN 18)" "$(set_pin BOARD_DVI_D0_N_PIN 19)" \
  "$(set_pin BOARD_DVI_D1_P_PIN 12)" "$(set_pin BOARD_DVI_D1_N_PIN 13)"
check "DVI pin twice" "each of GP12-19" "$sock" "$(set_pin BOARD_DVI_D1_N_PIN 12)"
check "DVI pin off the HSTX" "each of GP12-19" "$sock" "$(set_pin BOARD_DVI_D1_N_PIN 20)"
check "UART1" "" "$sock" "$(set_pin BOARD_UART 1)" "$(set_pin BOARD_UART_TX_PIN 8)" \
  "$(set_pin BOARD_UART_RX_PIN 9)" "$(set_pin BOARD_UART_CTS_PIN 10)" "$(set_pin BOARD_UART_RTS_PIN 11)"
check "UART aux TX/RX" "" "$sock" "#undef BOARD_UART_CTS_PIN" "#undef BOARD_UART_RTS_PIN" \
  "$(set_pin BOARD_UART_TX_PIN 2)" "$(set_pin BOARD_UART_RX_PIN 3)"
check "TX of the other UART" "not a TX pin" "$sock" "$(set_pin BOARD_UART_TX_PIN 4)"
check "RX on a TX pin" "not an RX pin" "$sock" "$(set_pin BOARD_UART_RX_PIN 28)"
check "RTS on a CTS pin" "not an RTS pin" "$sock" "$(set_pin BOARD_UART_RTS_PIN 2)"
check "UART 2" "must be 0 or 1" "$sock" "$(set_pin BOARD_UART 2)"
check "no UART" "must set BOARD_UART" "$sock" "#undef BOARD_UART"
check "SDK UART differs" "PICO_DEFAULT_UART and its pins differ" "$sock" "$(set_pin PICO_DEFAULT_UART_TX_PIN 16)"
check "no flow control pins" "" "$sock" "#undef BOARD_UART_CTS_PIN" "#undef BOARD_UART_RTS_PIN"
check "SD on SPI1" "" "$sock" "$(set_pin BOARD_SD_SPI 1)" "$(set_pin BOARD_SD_MISO_PIN 8)" \
  "$(set_pin BOARD_SD_CS_PIN 9)" "$(set_pin BOARD_SD_SCK_PIN 10)" "$(set_pin BOARD_SD_MOSI_PIN 11)"
check "SCK of the other SPI" "not an SCK pin" "$sock" "$(set_pin BOARD_SD_SCK_PIN 10)"
check "MOSI on MISO" "not a TX pin" "$sock" "$(set_pin BOARD_SD_MOSI_PIN 4)"
check "CS on UART TX" "uses a pin twice" "$sock" "$(set_pin BOARD_SD_CS_PIN 0)"
check "CS on a DVI pin" "DVI pin (GP12-19) another job" "$sock" "$(set_pin BOARD_SD_CS_PIN 13)"
check "core at 1.35 V" "" "$sock" "#define BOARD_CORE_MV 1350"
check "core at 1.65 V" "must be 1300 or 1350" "$sock" "#define BOARD_CORE_MV 1650"
check "VBUS enable" "" "$sock" "#define BOARD_USB_VBUS_EN_PIN 22"
check "VBUS enable on the LED" "uses a pin twice" "$sock" "#define BOARD_USB_VBUS_EN_PIN 25"
check "GPIO 33 on an RP2350A" "does not have" "$sock" "#define BOARD_USB_VBUS_EN_PIN 33"
check "PSRAM CS1 on GP8" "" "$sock" "#define BOARD_PSRAM_CS_PIN 8"
check "PSRAM CS1 not an XIP_CS1 pin" "not an XIP_CS1 pin" "$sock" "#define BOARD_PSRAM_CS_PIN 9"
check "PSRAM CS1 on the UART" "uses a pin twice" "$sock" "#define BOARD_PSRAM_CS_PIN 0"
check "PSRAM CS1 on a DVI pin" "DVI pin" "$sock" "#define BOARD_PSRAM_CS_PIN 19"
rtc() { echo "#define BOARD_RTC_DS3231 1"; echo "#define BOARD_RTC_I2C $1"; echo "#define BOARD_RTC_SDA_PIN $2"
  echo "#define BOARD_RTC_SCL_PIN $3"; }
check "RTC on I2C1" "" "$sock" "$(rtc 1 10 11)" "#define BOARD_RTC_SQW_PIN 8"
check "RTC on I2C0" "" "$sock" "$(rtc 0 8 9)"
check "RTC SDA of the other I2C" "not an SDA pin" "$sock" "$(rtc 1 8 11)"
check "RTC SDA on an SCL pin" "not an SDA pin" "$sock" "$(rtc 1 11 10)"
check "RTC SCL of the other I2C" "not an SCL pin" "$sock" "$(rtc 1 10 9)"
check "RTC I2C 2" "must be 0 or 1" "$sock" "$(rtc 2 10 11)"
check "RTC without its pins" "needs BOARD_RTC_I2C" "$sock" "#define BOARD_RTC_DS3231 1"
check "RTC pins without a chip" "need a chip" "$sock" "#define BOARD_RTC_I2C 1"
check "RTC on the SD card" "uses a pin twice" "$sock" "$(rtc 0 4 5)"
check "RTC SQW on the LED" "uses a pin twice" "$sock" "$(rtc 1 10 11)" "#define BOARD_RTC_SQW_PIN 25"
pcf() { echo "#define BOARD_RTC_PCF8523 1"; echo "#define BOARD_RTC_I2C $1"; echo "#define BOARD_RTC_SDA_PIN $2"
  echo "#define BOARD_RTC_SCL_PIN $3"; }
check "PCF8523 on I2C1 GP2/3" "" "$sock" "#undef BOARD_UART_CTS_PIN" "#undef BOARD_UART_RTS_PIN" "$(pcf 1 2 3)"
check "PCF8523 on the CTS/RTS pins" "uses a pin twice" "$sock" "$(pcf 1 2 3)"
check "PCF8523 without its pins" "needs BOARD_RTC_I2C" "$sock" "#define BOARD_RTC_PCF8523 1"
check "PCF8523 SCL on an SDA pin" "not an SCL pin" "$sock" "$(pcf 1 10 10)"
check "PCF8523 with a 1 Hz pin" "not supported yet" "$sock" "$(pcf 1 10 11)" "#define BOARD_RTC_SQW_PIN 8"
check "two RTC chips" "two RTC chips" "$sock" "$(rtc 1 10 11)" "#define BOARD_RTC_PCF8523 1"
check "RTC SQW without a chip" "need a chip" "$sock" "#define BOARD_RTC_SQW_PIN 8"
i2s() { echo "#define BOARD_AUDIO_I2S_BCK_PIN $1"; echo "#define BOARD_AUDIO_I2S_WS_PIN $2"
  echo "#define BOARD_AUDIO_I2S_DATA_PIN $3"; }
check "I2S DAC" "" "$sock" "$(i2s 9 10 11)"
check "I2S WS not after BCK" "must be BOARD_AUDIO_I2S_BCK_PIN + 1" "$sock" "$(i2s 9 11 10)"
check "I2S without DATA" "needs BOARD_AUDIO_I2S_BCK_PIN" "$sock" "#define BOARD_AUDIO_I2S_BCK_PIN 9" \
  "#define BOARD_AUDIO_I2S_WS_PIN 10"
check "I2S on the SD card" "uses a pin twice" "$sock" "$(i2s 4 5 8)"
for pin in BUZZER SD_CD BUTTON BATTERY_ADC CHARGER_STAT NEOPIXEL; do
  check "dropped BOARD_${pin}_PIN" "were dropped" "$sock" "#define BOARD_${pin}_PIN 9"
done
modem() { echo "#define BOARD_MODEM_ESP8266 1"; echo "#define BOARD_MODEM_DCD_PIN $1"
  echo "#define BOARD_MODEM_DTR_PIN $2"; echo "#define BOARD_MODEM_RST_PIN $3"
  echo "#define BOARD_MODEM_BOOT_PIN $4"; echo '#define BOARD_MODEM_ESP8266_NAME "esp12f"'
  echo "#define BOARD_MODEM_BAUD 921600"; echo "#define BOARD_MODEM_ESP8266_FLASH_KB 4096"; }
c3() { echo "#define BOARD_MODEM_ESP32C3 1"; echo '#define BOARD_MODEM_ESP32C3_NAME "xhc3f"'
  echo "#define BOARD_MODEM_ESP32C3_FLASH_KB 4096"; }
check "modem" "" "$sock" "$(modem 26 27 28 8)"
check "modem, either chip" "" "$sock" "$(modem 26 27 28 8)" "$(c3)"
check "modem, the C3 only" "" "$sock" "$(modem 26 27 28 8)" "#undef BOARD_MODEM_ESP8266" \
  "#undef BOARD_MODEM_ESP8266_NAME" "#undef BOARD_MODEM_ESP8266_FLASH_KB" "$(c3)"
check "modem without RST" "needs BOARD_MODEM_DCD_PIN" "$sock" "$(modem 26 27 28 8)" "#undef BOARD_MODEM_RST_PIN"
check "modem without a name" "needs BOARD_MODEM_ESP8266_NAME" "$sock" "$(modem 26 27 28 8)" \
  "#undef BOARD_MODEM_ESP8266_NAME"
check "C3 without a name" "needs BOARD_MODEM_ESP32C3_NAME" "$sock" "$(modem 26 27 28 8)" "$(c3)" \
  "#undef BOARD_MODEM_ESP32C3_NAME"
check "the old BOARD_MODEM_NAME" "now per chip" "$sock" "$(modem 26 27 28 8)" '#define BOARD_MODEM_NAME "esp12f"'
check "a C3 name without the chip" "without BOARD_MODEM_ESP32C3" "$sock" "$(modem 26 27 28 8)" \
  '#define BOARD_MODEM_ESP32C3_NAME "xhc3f"'
check "modem without CTS/RTS" "needs the terminal UART's" "$sock" "$(modem 26 27 28 8)" \
  "#undef BOARD_UART_CTS_PIN" "#undef BOARD_UART_RTS_PIN"
check "modem without its flash size" "needs BOARD_MODEM_ESP8266_NAME and BOARD_MODEM_ESP8266_FLASH_KB" "$sock" \
  "$(modem 26 27 28 8)" "#undef BOARD_MODEM_ESP8266_FLASH_KB"
check "modem flash too big" "from 512 to 16384" "$sock" "$(modem 26 27 28 8)" \
  "$(set_pin BOARD_MODEM_ESP8266_FLASH_KB 32768)"
check "C3 flash too big" "from 512 to 16384" "$sock" "$(modem 26 27 28 8)" "$(c3)" \
  "$(set_pin BOARD_MODEM_ESP32C3_FLASH_KB 32768)"
check "modem rate too high" "from 1200 to 921600" "$sock" "$(modem 26 27 28 8)" "$(set_pin BOARD_MODEM_BAUD 1843200)"
check "modem pins without a chip" "need a chip" "$sock" "#define BOARD_MODEM_DCD_PIN 26"
check "WiFi modem mode" "" "$sock" "$(modem 26 27 28 8)" "#define WIFI_MODEM 1"
check "WiFi modem mode without a modem" "WIFI_MODEM needs a modem" "$sock" "#define WIFI_MODEM 1"
check "modem DCD on the LED" "uses a pin twice" "$sock" "$(modem 25 27 28 8)"
check "modem DTR on RTS" "uses a pin twice" "$sock" "$(modem 26 3 28 8)"
check "modem RST on a DVI pin" "DVI pin" "$sock" "$(modem 26 27 12 8)"
check "no LED" "" "$sock" "#undef PICO_DEFAULT_LED_PIN"
check "DVI drive 8 mA" "" "$sock" "#define BOARD_DVI_DRIVE_MA 8"
check "DVI drive 6 mA" "must be 2, 4, 8 or 12" "$sock" "#define BOARD_DVI_DRIVE_MA 6"
check "a TRS-80 with 64 KB" "" "$sock" "#define BOARD_TRS80_RAM_KB 64"
check "a TRS-80 with 48 KB" "must be 128 or 64" "$sock" "#define BOARD_TRS80_RAM_KB 48"
check "no SD pins" "must set BOARD_SD_SPI" "$sock" "#undef BOARD_SD_SPI"
check "no DVI pins" "must set every BOARD_DVI" "$sock" "#undef BOARD_DVI_D2_N_PIN"

if ((failures)); then
  echo "$failures board check(s) failed"
  exit 1
fi
echo "board checks passed"
