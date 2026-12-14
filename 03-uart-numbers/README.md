# 03 - Printing numbers over UART without printf (bare metal)

Turns numbers computed on the NUCLEO-F446RE into text and sends them to a PC serial monitor over USART2, without `printf`, `sprintf`, or `itoa`. Written in C with my own register definitions, with no HAL and no vendor register headers. Builds on the UART setup from [`02-uart-hello`](../02-uart-hello/).

![serial terminal](image-2.png)

- **Status:** Done. Milestones 1, 2, and 3 work: unsigned decimal, hex, and live values (a button press counter and a status register dump).
- **Board:** NUCLEO-F446RE (STM32F446RE, Arm Cortex-M4)
- **Language / toolchain:** C (gnu11), STM32CubeIDE, GCC for Arm
- **PC side:** VS Code Serial Monitor extension, 115200 baud, 8N1

---

## 1. Goal and requirements

1. Print an unsigned 32-bit number as decimal text.
2. Print a 32-bit number as hex, always 8 digits with a `0x` prefix.
3. Use both to show live values: a button press counter, and the contents of a status register on request.
4. Keep the button and the receiver polled on every pass, without waiting for either.

**Constraints I set**
- Plain C only: no `printf`, `sprintf`, `itoa`, or other library conversion.
- No dynamic memory and no variable-length arrays; a small fixed-size local buffer only.
- All hardware access goes through my own register structs and the bit helpers in `bits.h`.

**Out of scope**
- Negative numbers and floating point (possible later).
- Interrupt-driven transfers and receive buffering.

## 2. Hardware

Same as `02-uart-hello`: NUCLEO-F446RE, USART2 on PA2 (TX) and PA3 (RX) through the ST-LINK virtual COM port, LD2 on PA5, B1 on PC13. No external wiring.

Serial settings: 115200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

## 3. Fact sheet

The register addresses, bit positions, and baud rate working are the same as in the [`02-uart-hello` fact sheet](../02-uart-hello/README.md). New facts for this project:

| Fact | Value | Source |
|---|---|---|
| A digit character is the digit plus `'0'` | `'0'` is 48 (`0x30`), so 7 becomes `'7'` (55) | ASCII table |
| Largest `uint32_t` | 4,294,967,295, which has 10 decimal digits | C standard (`<stdint.h>`) |
| The terminal interprets a sent byte as a character | Sending the value 65 shows `A`, not the number 65 | Observed in the serial monitor |
| One hex digit is 4 bits, so a `uint32_t` has 8 hex digits | Digit fields are bits 31:28, 27:24, ..., 3:0 | Binary and hex notation |
| Hex digit characters | Values 0-9 are `'0'`-`'9'`, values 10-15 are `'A'`-`'F'` | ASCII table |
| `USART_SR` status bits | Bit 7 `TXE`, bit 6 `TC`, bit 5 `RXNE`, bit 4 `IDLE`, bits 3:0 error flags (`ORE`, `NF`, `FE`, `PE`) | RM0390, USART `SR` |
| `IDLE` is set after the line has been quiet for one frame | Cleared by reading `SR` and then `DR` | RM0390, USART `SR` |

## 4. Design

### Decimal: `uart_send_uint()`

`uart_send_uint()` peels digits off the number with `n % 10` (the last digit) and `n / 10` (the number without its last digit). The digits come out **last first**, so they are stored in a small `char` array and sent back-to-front, which puts the most significant digit first on the wire. The collecting loop is a `do ... while`, so it runs at least once and `0` still produces the character `'0'`.

Worked example for 407:

| Pass | `n` before | Digit (`n % 10`) | `n` after (`n / 10`) | Stored |
|---|---|---|---|---|
| 1 | 407 | 7 | 40 | `7` |
| 2 | 40 | 0 | 4 | `7 0` |
| 3 | 4 | 4 | 0, stop | `7 0 4` |

Sending the array from the end gives `4`, `0`, `7`.

### Hex: `uart_send_hex()`

A hex digit is a 4-bit field, so a 32-bit number is exactly eight of them. The function sends `0x` and then reads each field with `get_field()` from the bit toolkit, starting with bits 31:28 and ending with bits 3:0. The field value (0 to 15) is used as an index into the string `"0123456789ABCDEF"`, which gives the character. Because the number of digits is fixed, no buffer or reversal is needed.

The loop counts eight iterations and derives the shift from the counter:

| Iteration counter `i` | Shift `(i - 1) * 4` | Field |
|---|---|---|
| 8 | 28 | bits 31:28 |
| 7 | 24 | bits 27:24 |
| ... | ... | ... |
| 1 | 0 | bits 3:0 |

For `0x0000008B` the last two fields are 8 and 11 (`B`), and all the others are 0, which gives `0x0000008B`.

### Live values: the main loop

`main()` initializes the UART, the LED, and the button, and then loops forever. On every pass it does two things, and neither one waits:

1. **Button.** `button_pressed()` returns `true` once per press, by comparing the current level with the previous one. On a press the program toggles LD2, increments `press_count`, and prints `Presses: N`.
2. **Receiver.** `uart_receive()` checks the `RXNE` flag and returns `false` at once if nothing arrived. If the received byte is `r`, the program toggles LD2, reads `USART_SR` **once** into a local variable, and prints `SR: 0x........`.

The status register is copied before printing because sending changes `TXE` and `TC`. Printing the register directly while sending would show values from different moments.

### Reading the status register

Right after receiving `r`, the dump reads `0xC0`:

| Bit | Name | Value | Meaning |
|---|---|---|---|
| 7 | `TXE` | 1 | Transmit register empty |
| 6 | `TC` | 1 | Last transmission complete |
| 5 | `RXNE` | 0 | Nothing waiting (the byte was already read) |
| 4 | `IDLE` | 0 | The line has not been quiet for a full frame yet |

An earlier version printed `0xD0`. It read `SR` after sending `"SR: "`, which takes about 350 us, so one idle frame (about 87 us) had passed and `IDLE` was set. The register is the same hardware, and what changed was when it was read.

### Key design decisions

| Decision | Alternatives | Why this one |
|---|---|---|
| Store digits in a buffer, send in reverse (decimal) | Compute the highest power of ten and go forward | Simple, and no division by a large power |
| `do ... while` for the first loop | `while` | Guarantees one pass, so 0 prints `0` |
| `#define MAX_UINT32_DIGITS 10u` for the buffer size | `const int` size | A `const int` makes the array a variable-length array, whose size is not fixed at compile time |
| Send through `uart_send_char()` | Write `DR` directly | One place handles the wait for `TXE` |
| Lookup string for hex digits | Arithmetic from `'A'` for values above 9 | No branch, and the mapping is visible in one line |
| Always 8 hex digits | Trim leading zeros | Fixed-width output lines up, which is easier to read for register values |
| Loop counts 8 iterations as an unsigned value | Count the shift down to 0 | A loop on an unsigned variable with `>= 0` never ends, because an unsigned value cannot go below 0 |
| Read digits with `get_field()` | Shift and mask inline | Reuses and exercises the toolkit function |
| Copy `USART_SR` once, then print the copy | Print the register directly | Sending changes `TXE` and `TC`, so a direct read would show different moments |
| Check the button and receiver on every pass without waiting | Wait for a byte, then check the button | A blocking receive makes the button presses disappear |
| No `printf` | `printf` with retargeted output | Keeps the code small and shows how the conversion works |

## 5. Code structure

```
03-uart-numbers/
├── Inc/
│   └── bits.h     # copy of the helpers from ../bit-toolkit/ (includes get_field)
├── Src/
│   └── main.c     # register setup, uart_send_uint, uart_send_hex, button_pressed, uart_receive, main loop
├── Startup/       # generated by STM32CubeIDE
└── README.md
```

The master copy of `bits.h` is in [`bit-toolkit/`](../bit-toolkit/). This project has its own copy so it builds on its own.

## 6. Build, flash, and run

1. In STM32CubeIDE: File > Import > Existing Projects into Workspace, select this folder, and **uncheck** "Copy projects into workspace".
2. Build (hammer icon). The only expected warning is the FPU warning from the generated template.
3. Connect the board by USB and click Run.
4. Open a serial monitor on the board's COM port at 115200 baud, 8N1.

**Expected behaviour:**
- Pressing the blue button (B1) prints `Presses: N` once per press and toggles LD2.
- Typing `r` prints the status register and toggles LD2.

Example session:

```
Presses: 1
Presses: 2
SR: 0x000000C0
Presses: 3
```

## 7. Testing and verification

| Test | How | Expected | Result |
|---|---|---|---|
| Decimal: zero | `uart_send_uint(0)` | `0` | Pass |
| Decimal: one digit | `uart_send_uint(7)` | `7` | Pass |
| Decimal: trailing zero | `uart_send_uint(10)` | `10` | Pass |
| Decimal: zeros after a digit | `uart_send_uint(100)` | `100` | Pass |
| Decimal: several digits | `uart_send_uint(12345)` | `12345` | Pass |
| Decimal: largest `uint32_t` | `uart_send_uint(4294967295u)` | `4294967295` | Pass |
| Decimal: zero in the middle | `uart_send_uint(1005)` | `1005` | Pass |
| Decimal: ten digits, trailing zeros | `uart_send_uint(1000000000u)` | `1000000000` | Pass |
| Hex: small value | `uart_send_hex(0x8B)` | `0x0000008B` | Pass |
| Hex: mixed digits | `uart_send_hex(0xDEADBEEF)` | `0xDEADBEEF` | Pass |
| Hex: zero | `uart_send_hex(0)` | `0x00000000` | Pass |
| Hex: all different digits (checks the order) | `uart_send_hex(0x12345678)` | `0x12345678` | Pass |
| Hex: all ones | `uart_send_hex(0xFFFFFFFF)` | `0xFFFFFFFF` | Pass |
| Hex: top bit only | `uart_send_hex(0x80000000)` | `0x80000000` | Pass |
| Press counter | Press B1 four times | `Presses: 1` to `Presses: 4` | Pass |
| Register dump | Type `r` | `SR: 0x000000C0` | Pass |
| Two dumps in a row | Type `rr` | Two `SR:` lines | Pass |
| Other keys are ignored | Type `a` and `b` | No output | Pass |
| Held button | Hold B1 for several seconds | Counter goes up by one | Pass |
| Button and typing together | Press B1 while typing | Neither is missed | Pass |

The decimal and hex rows were checked with earlier versions of the test loop in `main()`, which printed fixed values.

## 8. Results and limitations

- Decimal output works for the full `uint32_t` range, and hex output always prints exactly 8 digits.
- The button counter and the register dump both work, and neither blocks the other.
- Unsigned only. A negative value would be misread as a very large number.
- Hex digits are uppercase and leading zeros are not removed.
- **Received bytes can be lost while text is being sent.** The USART holds one received byte, and a message like `Presses: 12` takes about 1 ms to send. The proper fix is an interrupt-driven receive buffer.
- The `SR` value depends on when it is read, as the `IDLE` bit showed.
- LD2 toggles on both a button press and an `r`, which acts as an activity indicator.

## 9. What went wrong (debugging log)

| Symptom | Cause | Fix | What I learned |
|---|---|---|---|
| Only the last digit of a number printed | The first version sent `(n % 10) + '0'` once and never repeated on the rest of the number | Looped on `n / 10` until it reached 0 | `%` reads one digit and `/` removes it, so both are needed |
| Digits would have come out in the wrong order (caught in review) | `n % 10` yields the last digit first | Stored the digits and sent them in reverse | The conversion produces digits in the opposite order to the one the terminal needs |
| Array became a variable-length array (caught in review) | Used `const int` as the array size, which is not a compile-time constant in C | Replaced it with a `#define` | A `const` variable is not a constant expression in C |
| Hex loop did 32 passes to print 8 digits (worked, but wasteful; caught in review) | The loop counted every bit and used `if (i % 4 == 0)` to pick the digits | Counted 8 iterations and derived the shift from the counter | Change how the loop steps instead of filtering inside it |
| Risk of an endless loop (caught in review) | Counting an unsigned variable down while testing `>= 0` is always true | Counted the iterations, which stops at 0, and computed the shift from them | An unsigned value wraps around instead of going negative |
| `SR` printed `0xD0` in one version and `0xC0` in the next | `IDLE` is set only after a quiet frame. The first version read `SR` after sending `"SR: "`, the second read it right after receiving the byte | Not a bug. I copy `SR` once into a local variable and print the copy | A status register shows the state at the moment it is read, and printing it directly while sending would mix moments |

## 10. What I would do next

- Signed numbers (`uart_send_int`), including the most negative value.
- A hardware timer (SysTick) to replace busy-wait delays.
- Interrupt-driven receive with a ring buffer, which fixes the lost-byte limitation.
- Use these functions as the debug output for the timer and ADC projects.

## 11. Resources used

- RM0390: STM32F446xx reference manual (USART registers, status register)
- UM1724: STM32 Nucleo-64 boards user manual
- Beej's Guide to C (arrays, strings, integer types, bitwise operations)