# 02 - UART output over the ST-LINK virtual COM port (bare metal)

Sends text from the NUCLEO-F446RE to a PC serial monitor over the board's USB cable, using USART2. Written in C with my own register definitions for GPIO, RCC, and USART, with no HAL and no vendor register headers.

![serial terminal](image-1.png)

- **Status:** In progress. Milestones 1 and 2 work (single characters and strings). Milestone 3 (receive and react) is next.
- **Board:** NUCLEO-F446RE (STM32F446RE, Arm Cortex-M4)
- **Language / toolchain:** C (gnu11), STM32CubeIDE, GCC for Arm
- **PC side:** VS Code Serial Monitor extension, 115200 baud, 8N1

---

## 1. Goal and requirements

1. Send characters from the board to a serial terminal on the PC.
2. Send whole strings, for example one message per second.
3. Receive characters and react to them (echo, toggle an LED, report a button press).

**Constraints I set**
- All hardware access goes through my own register structs and the bit helpers in `bits.h`.
- No HAL, no interrupts, no timers (polling the status flags only).
- Every constant has a name and a source.

**Out of scope**
- Accurate timing, since delays are busy-wait loops.
- Interrupt- or DMA-driven transfers.

## 2. Hardware

| Item | Detail |
|---|---|
| Microcontroller | STM32F446RE, default clock after reset (HSI, 16 MHz) |
| Board | NUCLEO-F446RE |
| Extra components | None |
| Power and data | One USB cable to the ST-LINK connector |

### Pin map

| Function | Pin | Mode | Notes |
|---|---|---|---|
| USART2_TX | PA2 | Alternate function, AF7 | Goes to the ST-LINK virtual COM port |
| USART2_RX | PA3 | Alternate function, AF7 | Configured, not used until Milestone 3 |

No external wiring. The ST-LINK chip on the board forwards these two pins to the PC as a virtual COM port.

### Serial settings

115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

## 3. Fact sheet

Every address and bit position used in the code, with where it came from.

| Fact | Value | Source |
|---|---|---|
| USART2 and its pins on the virtual COM port | USART2, PA2 (TX) and PA3 (RX) | UM1724 |
| USART2 base address | `0x4000 4400` | RM0390, memory map |
| USART2 clock enable | `RCC_APB1ENR` bit 17 (`USART2EN`) | RM0390, RCC registers |
| GPIOA clock enable | `RCC_AHB1ENR` bit 0 | RM0390, RCC registers |
| Alternate function number for USART2 on PA2 and PA3 | AF7 | STM32F446 datasheet, alternate function table |
| PA2 alternate function field | `GPIOA_AFRL` bits 11:8 = 7 | RM0390, GPIO registers |
| PA3 alternate function field | `GPIOA_AFRL` bits 15:12 = 7 | RM0390, GPIO registers |
| Alternate function mode | `GPIOA_MODER` = `10` (PA2 at bits 5:4, PA3 at bits 7:6) | RM0390, GPIO registers |
| Clock feeding USART2 after reset | PCLK1 = 16 MHz (HSI, AHB and APB1 prescalers not dividing) | RM0390, RCC registers; confirmed because 115200 baud works |
| Baud rate register | `BRR` = `0x8B` for 115200 baud (working below) | RM0390, USART registers |
| USART enable, transmitter enable | `USART_CR1` bit 13 (`UE`), bit 3 (`TE`) | RM0390, USART `CR1` |
| Receiver enable | `USART_CR1` bit 2 (`RE`) | RM0390, USART `CR1` |
| Transmit-empty flag | `USART_SR` bit 7 (`TXE`) | RM0390, USART `SR` |
| Transmission-complete flag | `USART_SR` bit 6 (`TC`) | RM0390, USART `SR` |
| Receive-not-empty flag | `USART_SR` bit 5 (`RXNE`) | RM0390, USART `SR` |
| Data register | `USART_DR`, offset `0x04` | RM0390, USART registers |

### Baud rate working

With `OVER8` = 0 (its reset value):

```
USARTDIV = 16,000,000 / (16 x 115,200) = 8.6806
mantissa = 8
fraction = 0.6806 x 16 = 10.89, rounded to 11
BRR      = (8 << 4) | 11 = 0x8B

actual baud = 16,000,000 / (16 x 8.6875) = 115,108
error       = (115,108 - 115,200) / 115,200 = about -0.08 %
```

An error well under 1% is comfortable for UART.

## 4. Design

### How it works

`uart_init()` enables the GPIOA and USART2 clocks, switches PA2 and PA3 to alternate function mode with AF7, writes the baud rate register, and sets the `UE` and `TE` bits in `CR1`. `uart_send_char()` waits in a loop until the `TXE` flag says the transmit register is empty, and then writes the byte to `DR`.

`uart_send_string()` walks through a C string with `uart_send_char()` until it reaches the `'\0'` terminator. After the last character it waits for the `TC` flag, so the final byte has fully left the chip before the function returns. The main loop sends `"Hello, world!\r\n"` and then waits in a busy-wait delay, which gives roughly one message per second.

### Key design decisions

| Decision | Alternatives | Why this one |
|---|---|---|
| Wait for `TXE` before writing `DR` | Write without checking | A character written while the register is full gets lost |
| Wait for `TC` once after the last byte | Wait after every byte | `TC` only matters when the data must be fully out, and waiting after every byte adds gaps |
| Polling the status flags | Interrupts or DMA | Simplest thing that works, and it keeps the project about the peripheral setup |
| Own register structs with `_Static_assert` on offsets | Vendor headers | Keeps every address and offset visible, and checked at compile time |
| `BRR` calculated from the clock | Copying a value from an example | Lets me state the baud error, and I can recompute it if the clock changes |
| `unsigned char` for the byte sent, `const char *` for strings | `char`, `char *` | Avoids sign extension of values above 127, and the compiler can catch writes to the string |
| Line ending `\r\n` | `\n` only | Works in terminals that would otherwise show a staircase |

## 5. Code structure

```
02-uart-hello/
├── Inc/
│   └── bits.h     # copy of the helpers from ../bit-toolkit/
├── Src/
│   └── main.c     # register structs, uart_init, uart_send_char, uart_send_string, main loop
├── Startup/       # generated by STM32CubeIDE
└── README.md
```

The master copy of `bits.h` is in `bit-toolkit/`. This project has its own copy so it builds on its own.

## 6. Build, flash, and run

1. In STM32CubeIDE: File > Import > Existing Projects into Workspace, select this folder, and **uncheck** "Copy projects into workspace".
2. Build (hammer icon). The only expected warning is the FPU warning from the generated template.
3. Connect the board by USB and click Run.
4. Open a serial monitor on the board's COM port (the one listed as "STMicroelectronics STLink Virtual COM Port" in Windows Device Manager) at 115200 baud, 8N1. Close it before flashing if the IDE reports that the port is busy.

**Expected behaviour (Milestone 2):** the line `Hello, world!` appears in the serial monitor about once per second, each on its own line.

## 7. Testing and verification

| Test | How | Expected | Result |
|---|---|---|---|
| Struct layout matches the manual | `_Static_assert` on `offsetof` of `CR1` | Build passes | Pass |
| Character reaches the PC | Serial monitor at 115200 8N1 | Stream of `A` | Pass |
| Baud rate is right | Text readable, not garbage | No corrupted characters | Pass |
| String output | Print a message once per second | One clean line per second | Pass |
| Receive and echo | Type in the monitor | Characters come back | TODO |
| Button press message | Press B1 | One message per press | TODO |

## 8. Results and limitations

- Milestones 1 and 2 work: the board sends characters and whole strings to the PC over the USB cable.
- The message interval is about one second, judged by watching the monitor. It is set by a busy-wait loop, so it is not a precise time and changes with the clock speed and the optimization level.
- Transmit only so far. The receive pin is configured but not used yet.

## 9. What went wrong (debugging log)

| Symptom | Cause | Fix | What I learned |
|---|---|---|---|
| Nothing would have been sent (caught in review) | Used alternate function number 2 where the fact sheet says AF7 | Changed both pins to 7 | The AF number comes from the datasheet table, and a wrong one routes the pin to a different peripheral |
| Nothing would have been sent (caught in review) | Wrote `uart_send_char;` without parentheses, so the function was never called | Called it with an argument | A function name alone is not a call |
| Terminal stayed empty | The `DR` write was inside the `while` loop that waits for `TXE`, so it ran only while the register was not ready, which is never after reset | Moved the write after the loop | A wait loop only waits, and the action goes after it |
| Board dropped off USB as soon as I pressed Run or Debug, even on a project that had worked | The ST-LINK firmware update after an IDE update had failed without my noticing | Reran the firmware upgrade | When the connection misbehaves after an IDE update, check the ST-LINK firmware first |
| `set_field` would have cleared far too many bits (caught in review) | Passed a mask (`0x3`, `0xF`) as the field width, but the function takes a bit count | Used widths of 2 and 4 | The width is how many bits the field has, not a mask |
| Small gap between every character (caught in review) | Waited for `TC` after each byte | Waited once, after the last byte | `TC` matters only when the data must be fully out |
| A byte above 127 could have been corrupted (caught in review) | A signed `char` is sign-extended when converted to 32 bits | Took the byte as `unsigned char` | Use unsigned types for raw bytes |

## 10. What I would do next

- Receive and echo characters, and react to commands (Milestone 3).
- Print numbers in decimal without `printf`.
- Interrupt-driven receive, then a hardware timer for the delays.
- Use the UART for debug messages in the earlier projects.

## 11. Resources used

- RM0390: STM32F446xx reference manual (USART, RCC, GPIO)
- STM32F446RE datasheet (alternate function mapping)
- UM1724: STM32 Nucleo-64 boards user manual
- Beej's Guide to C