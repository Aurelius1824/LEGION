# Initial Communication Interface Firmware

Run one check at a time on the CC1354P10. The default is the LP-EM-CC1354P10-1. You can try `PING`, `ECHO` and `SPI` with just the LaunchPad and a USB cable.

1. Import `Initial_Communication_Interface_Firmware.projectspec` into Code Composer Studio. Use the SimpleLink Low Power F2 SDK 8.33.00.16, TI Arm Clang and SysConfig. The project uses FreeRTOS.
2. Check the target in [interfaces.syscfg](interfaces.syscfg), build and run it with the debugger.
3. Open the XDS110 application UART at **115200 8N1**, no flow control. Send one command per line and wait for the reply. Close the terminal before using [usb.ps1](usb.ps1) on the same port.

| Send | Expected reply | Code |
| --- | --- | --- |
| `PING` | `PONG` | [main.c](main.c) |
| `ECHO Hello World` | `Hello World` | [uart.c](uart.c) |
| `HDC` | `HDC2080 OK` | [i2c.c](i2c.c) |
| `INA` | `INA226 OK` | [i2c.c](i2c.c) |
| `I2C` | Both ID results on one line | [i2c.c](i2c.c) |
| `SPI` | `SPI OK C22814` onboard or `SPI OK 684017` external | [spi.c](spi.c) |

On Windows, run `.\usb.ps1` to list COM ports. Replace COM5 below with your board's port.

```powershell
.\usb.ps1 -Port COM5 -Command PING
.\usb.ps1 -Port COM5 -Command ECHO -Message "Hello World"
.\usb.ps1 -Port COM5 -Command SPI
```

## Switching boards

Open `interfaces.syscfg` **as text**. Replace the arguments on line 1 with the LaunchPad or PCB line shown just below it. Edit the DIO numbers in the matching row if the wiring changes, then clean and rebuild. The target selects both the package and the pin map.

| MCU signals | LaunchPad | AJ's PCB |
| --- | --- | --- |
| UART TX / RX | 13 / 12 via XDS110 | 24 / 25 via FT230XS |
| I2C SCL / SDA | 4 / 5 | 18 / 20 |
| SPI clock / MOSI / MISO / CS | 39 / 36 / 37 / 38 onboard | 10 / 9 / 8 / 11 proposed |

For I2C, use 3.3 V pull-ups, a shared ground, HDC2080 ADDR high (0x41) and INA226 A0/A1 low (0x40). The checks read IDs only. For measurements, use the [HDC2080](../hdc2080) or [INA226](../ina226_current) project.

For a BY25Q64ES on the LaunchPad header, set `useHeaderFlash = true` and rebuild. Use DIO10 / 9 / 8 / 11 in the order above. SPI is enabled in every build. The test wakes the flash and reads its JEDEC ID without programming or erasing it.

**PCB status.** The 12-12-2026 design leaves DIO8-11 unconnected. External flash needs physical wiring before its test can pass. Check clocks, supply configuration and the debug connection before programming the custom board. The FT230XS handles USB and the MCU handles UART. Verify MCU power separately before connecting USB.
