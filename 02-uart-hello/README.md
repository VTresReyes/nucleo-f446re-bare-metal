# 02 - UART output over the ST-LINK virtual COM port (bare metal)

Sends and receives text between the NUCLEO-F446RE and a PC serial monitor over the board's USB cable, using USART2. Written in C with my own register definitions for GPIO, RCC, and USART, with no HAL and no vendor register headers.

![serial terminal](image-3.png)

- **Status:** Done. Milestones 1, 2, and 3 work: single characters, strings, and receive-and-react (echo, LED command, button message).
- **Board:** NUCLEO-F446RE (STM32F446RE, Arm Cortex-M4)
- **Language / toolchain:** C (gnu11), STM32CubeIDE, GCC for Arm
- **PC side:** VS Code Serial Monitor extension, 115200 baud, 8N1

---

## 1. Goal and requirements

1. Send characters from the board to a serial terminal on the PC.
2. Send whole strings.
3. Receive characters and react to them: echo each one back, toggle an LED on a chosen letter, and report a button press.
4. Do all of it at the same time, without any one task blocking the others.

**Constraints I set**
- All hardware access goes through my own register structs and the bit helpers in `bits.h`.
- No HAL, no interrupts, no timers (polling the status flags only).
- Every constant has a name and a source.

**Out of scope**
- Interrupt- or DMA-driven transfers.
- Buffering received bytes.
- Accurate timing.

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
| USART2_RX | PA3 | Alternate function, AF7 | Receives what I type in the serial monitor |
| User LED LD2 | PA5 | Output | Lit when the pin is high |
| User button B1 | PC13 | Input | Reads 0 when pressed (active-low, external pull-up) |

No external wiring. The ST-LINK chip on the board forwards PA2 and PA3 to the PC as a virtual COM port.

### Serial settings

115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

## 3. Fact sheet

Every address and bit position used in the code, with where it came from.

| Fact | Value | Source |
|---|---|---|
| USART2 and its pins on the virtual COM port | USART2, PA2 (TX) and PA3 (RX) | UM1724 |
| LD2 and B1 pins | LD2 on PA5, B1 on PC13 | UM1724 |
| USART2 base address | `0x4000 4400` | RM0390, memory map |
| GPIOA, GPIOC, RCC base addresses | `0x4002 0000`, `0x4002 0800`, `0x4002 3800` | RM0390, memory map |
| USART2 clock enable | `RCC_APB1ENR` bit 17 (`USART2EN`) | RM0390, RCC registers |
| GPIOA, GPIOC clock enable | `RCC_AHB1ENR` bit 0, bit 2 | RM0390, RCC registers |
| Alternate function number for USART2 on PA2 and PA3 | AF7 | STM32F446 datasheet, alternate function table |
| PA2 alternate function field | `GPIOA_AFRL` bits 11:8 = 7 | RM0390, GPIO registers |
| PA3 alternate function field | `GPIOA_AFRL` bits 15:12 = 7 | RM0390, GPIO registers |
| Alternate function mode | `GPIOA_MODER` = `10` (PA2 at bits 5:4, PA3 at bits 7:6) | RM0390, GPIO registers |
| LED pin mode | `GPIOA_MODER` bits 11:10 = `01` (output) | RM0390, GPIO registers |
| Button pin mode | `GPIOC_MODER` bits 27:26 = `00` (input) | RM0390, GPIO registers |
| LED output bit, button input bit | `GPIOA_ODR` bit 5, `GPIOC_IDR` bit 13 | RM0390, GPIO registers |
| B1 polarity | Reads 0 when pressed | Measured on my board |
| Clock feeding USART2 after reset | PCLK1 = 16 MHz (HSI, AHB and APB1 prescalers not dividing) | RM0390, RCC registers; confirmed because 115200 baud works |
| Baud rate register | `BRR` = `0x8B` for 115200 baud (working below) | RM0390, USART registers |
| USART enable, transmitter enable, receiver enable | `USART_CR1` bit 13 (`UE`), bit 3 (`TE`), bit 2 (`RE`) | RM0390, USART `CR1` |
| Transmit-empty flag | `USART_SR` bit 7 (`TXE`) | RM0390, USART `SR` |
| Transmission-complete flag | `USART_SR` bit 6 (`TC`) | RM0390, USART `SR` |
| Receive-not-empty flag | `USART_SR` bit 5 (`RXNE`) | RM0390, USART `SR` |
| Data register | `USART_DR`, offset `0x04`; reading it clears `RXNE` | RM0390, USART registers |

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

`uart_init()` enables the GPIOA and USART2 clocks, switches PA2 and PA3 to alternate function mode with AF7, writes the baud rate register, and sets the `TE`, `RE`, and `UE` bits in `CR1`. `led_init()` and `button_init()` set PA5 as an output and PC13 as an input.

**Sending.** `uart_send_char()` waits until the `TXE` flag says the transmit register is empty, then writes the byte to `DR`. `uart_send_string()` sends a C string one character at a time until it reaches the `'\0'` terminator, then waits once for the `TC` flag, so the last byte has fully left the chip before it returns.

**Receiving.** `uart_receive()` checks the `RXNE` flag. If a byte is waiting it stores it through a pointer and returns `true`, and if not it returns `false` immediately. It reports status instead of returning the byte because every value from 0 to 255 is a valid character. Reading `DR` clears `RXNE`.

**Button.** `button_pressed()` returns `true` once per press. It compares the current level with the previous level, kept in a `static` variable that is updated on every call, so a held button does not repeat.

**Main loop.** Each pass checks the button and the receiver and never waits for either. If the button was just pressed it sends `"Button pressed."`. If a byte arrived it echoes it back, and if that byte is `t` it also toggles LD2.

### Key design decisions

| Decision | Alternatives | Why this one |
|---|---|---|
| Wait for `TXE` before writing `DR` | Write without checking | A character written while the register is full gets lost |
| Wait for `TC` once after the last byte | Wait after every byte | `TC` only matters when the data must be fully out, and waiting after every byte adds gaps |
| Non-blocking receive that returns a status | Wait inside the function until a byte arrives | Waiting stops the loop from checking the button, so presses are missed |
| Button edge detection in its own function | Check the button inside the send function | One job per function, and the saved state is updated on every pass |
| Polling the status flags | Interrupts or DMA | Simplest thing that works, and it keeps the project about the peripheral setup |
| Own register structs with `_Static_assert` on offsets | Vendor headers | Keeps every address and offset visible, and checked at compile time |
| `BRR` calculated from the clock | Copying a value from an example | Lets me state the baud error, and I can recompute it if the clock changes |
| `unsigned char` for bytes, `const char *` for strings | `char`, `char *` | Avoids sign extension of values above 127, and the compiler can catch writes to the string |
| Line ending `\r\n` | `\n` only | Works in terminals that would otherwise show a staircase |

## 5. Code structure

```
02-uart-hello/
├── Inc/
│   └── bits.h     # copy of the helpers from ../bit-toolkit/
├── Src/
│   └── main.c     # register structs, init functions, UART send/receive, button, main loop
├── Startup/       # generated by STM32CubeIDE
└── README.md
```

The master copy of `bits.h` is in `bit-toolkit/`. This project has its own copy so it builds on its own.

## 6. Build, flash, and run

1. In STM32CubeIDE: File > Import > Existing Projects into Workspace, select this folder, and **uncheck** "Copy projects into workspace".
2. Build (hammer icon). The only expected warning is the FPU warning from the generated template.
3. Connect the board by USB and click Run.
4. Open a serial monitor on the board's COM port (the one listed as "STMicroelectronics STLink Virtual COM Port" in Windows Device Manager) at 115200 baud, 8N1. Close it before flashing if the IDE reports that the port is busy.

**Expected behaviour:**
- Every character typed in the monitor is echoed back.
- Typing `t` also toggles LD2.
- Pressing the blue button (B1) prints `Button pressed.` once per press.
- All three work at the same time.

## 7. Testing and verification

| Test | How | Expected | Result |
|---|---|---|---|
| Struct layout matches the manual | `_Static_assert` on `offsetof` of key registers | Build passes | Pass |
| Character reaches the PC | Serial monitor at 115200 8N1 | Stream of `A` (Milestone 1) | Pass |
| Baud rate is right | Text readable, not garbage | No corrupted characters | Pass |
| String output | Print a message once per second (Milestone 2) | One clean line per second | Pass |
| Receive and echo | Type in the monitor | Characters come back | Pass |
| LED command | Type `t` | LD2 toggles | Pass |
| Button press message | Press B1 | `Button pressed.` printed | Pass |
| Typing and button together | Press B1 while typing | Neither is missed | Pass |
| Held button | Hold B1 for several seconds | One message only | Pass |

## 8. Results and limitations

- All three milestones work: the board sends characters and strings, echoes what I type, reacts to `t`, and reports button presses, all at the same time.
- **Received bytes can be lost while a string is being sent.** The USART holds one received byte. Sending `"Button pressed.\r\n"` takes about 1.5 ms (17 characters at about 87 us each), so a fast typist or pasted text can overrun the receiver. The hardware flags this with the `ORE` bit. The proper fix is an interrupt-driven receive buffer.
- Only lowercase `t` toggles the LED.
- Everything is polled, so the CPU does nothing else useful, and the loop speed is not tied to real time.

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
| Echo worked but the button message did not, once both were in the same loop | `uart_receive()` waited inside a `while` for a character, so the loop never reached the button check unless a character arrived | Made receive non-blocking (returns `false` if nothing is waiting) and moved the button check into its own function | One blocking call stops everything else in a polled loop |

## 10. What I would do next

- Print numbers in decimal without `printf`.
- Receive with interrupts and a small buffer, which fixes the lost-byte limitation.
- Replace the busy-wait style with a hardware timer.
- Use the UART for debug messages in the earlier projects.

## 11. Resources used

- RM0390: STM32F446xx reference manual (USART, RCC, GPIO)
- STM32F446RE datasheet (alternate function mapping)
- UM1724: STM32 Nucleo-64 boards user manual
- Beej's Guide to C