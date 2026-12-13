# 03 - Printing numbers over UART without printf (bare metal)

Turns numbers computed on the NUCLEO-F446RE into text and sends them to a PC serial monitor over USART2, without `printf`, `sprintf`, or `itoa`. Written in C with my own register definitions, with no HAL and no vendor register headers. Builds on the UART setup from [`02-uart-hello`](../02-uart-hello/).

![serial terminal](image-1.png)

- **Status:** In progress. Milestones 1 and 2 work (unsigned decimal and hex). Milestone 3 (use them to show a press counter and a register value) is next.
- **Board:** NUCLEO-F446RE (STM32F446RE, Arm Cortex-M4)
- **Language / toolchain:** C (gnu11), STM32CubeIDE, GCC for Arm
- **PC side:** VS Code Serial Monitor extension, 115200 baud, 8N1

---

## 1. Goal and requirements

1. Print an unsigned 32-bit number as decimal text.
2. Print a 32-bit number as hex, always 8 digits with a `0x` prefix.
3. Use both to show live values: a button press counter, and the contents of a status register on request.

**Constraints I set**
- Plain C only: no `printf`, `sprintf`, `itoa`, or other library conversion.
- No dynamic memory and no variable-length arrays; a small fixed-size local buffer only.
- All hardware access goes through my own register structs and the bit helpers in `bits.h`.

**Out of scope**
- Negative numbers and floating point (possible later).
- Interrupt-driven output.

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
| No `printf` | `printf` with retargeted output | Keeps the code small and shows how the conversion works |

## 5. Code structure

```
03-uart-numbers/
├── Inc/
│   └── bits.h     # copy of the helpers from ../bit-toolkit/ (includes get_field)
├── Src/
│   └── main.c     # register setup from 02, uart_send_uint, uart_send_hex, and a test loop
├── Startup/       # generated by STM32CubeIDE
└── README.md
```

The master copy of `bits.h` is in [`bit-toolkit/`](../bit-toolkit/). This project has its own copy so it builds on its own.

## 6. Build, flash, and run

1. In STM32CubeIDE: File > Import > Existing Projects into Workspace, select this folder, and **uncheck** "Copy projects into workspace".
2. Build (hammer icon). Expect warnings that `button_pressed`, `uart_receive`, and possibly `uart_send_uint` are unused, because the current test loop does not call them yet, plus the FPU warning from the generated template.
3. Connect the board by USB and click Run.
4. Open a serial monitor on the board's COM port at 115200 baud, 8N1.

**Expected behaviour (current test loop):** each round prints these six lines and toggles LD2:

```
0x0000008B
0xDEADBEEF
0x00000000
0x12345678
0xFFFFFFFF
0x80000000
```

The decimal test values (0, 7, 10, 100, 12345, 4294967295) printed correctly in the earlier version of the test loop.

## 7. Testing and verification

| Test | How | Expected | Result |
|---|---|---|---|
| Decimal: zero | `uart_send_uint(0)` | `0` | Pass |
| Decimal: one digit | `uart_send_uint(7)` | `7` | Pass |
| Decimal: trailing zero | `uart_send_uint(10)` | `10` | Pass |
| Decimal: zeros after a digit | `uart_send_uint(100)` | `100` | Pass |
| Decimal: several digits | `uart_send_uint(12345)` | `12345` | Pass |
| Decimal: largest `uint32_t` | `uart_send_uint(4294967295u)` | `4294967295` | Pass |
| Decimal: zero in the middle | `uart_send_uint(1005)` | `1005` | TODO |
| Decimal: ten digits, trailing zeros | `uart_send_uint(1000000000u)` | `1000000000` | TODO |
| Hex: small value | `uart_send_hex(0x8B)` | `0x0000008B` | Pass |
| Hex: mixed digits | `uart_send_hex(0xDEADBEEF)` | `0xDEADBEEF` | Pass |
| Hex: zero | `uart_send_hex(0)` | `0x00000000` | Pass |
| Hex: all different digits (checks the order) | `uart_send_hex(0x12345678)` | `0x12345678` | Pass |
| Hex: all ones | `uart_send_hex(0xFFFFFFFF)` | `0xFFFFFFFF` | Pass |
| Hex: top bit only | `uart_send_hex(0x80000000)` | `0x80000000` | Pass |
| Press counter and register dump | See Milestone 3 | | TODO |

## 8. Results and limitations

- Decimal output works for the full `uint32_t` range, and hex output always prints exactly 8 digits.
- Unsigned only. A negative value would be misread as a very large number.
- Hex digits are uppercase and leading zeros are not removed.
- Output blocks the CPU while sending (about 87 us per character at 115200 baud).
- The test values are printed in a loop with a busy-wait pause, so the repeat rate is not a precise time.

## 9. What went wrong (debugging log)

| Symptom | Cause | Fix | What I learned |
|---|---|---|---|
| Only the last digit of a number printed | The first version sent `(n % 10) + '0'` once and never repeated on the rest of the number | Looped on `n / 10` until it reached 0 | `%` reads one digit and `/` removes it, so both are needed |
| Digits would have come out in the wrong order (caught in review) | `n % 10` yields the last digit first | Stored the digits and sent them in reverse | The conversion produces digits in the opposite order to the one the terminal needs |
| Array became a variable-length array (caught in review) | Used `const int` as the array size, which is not a compile-time constant in C | Replaced it with a `#define` | A `const` variable is not a constant expression in C |
| Hex loop did 32 passes to print 8 digits (worked, but wasteful; caught in review) | The loop counted every bit and used `if (i % 4 == 0)` to pick the digits | Counted 8 iterations and derived the shift from the counter | Change how the loop steps instead of filtering inside it |
| Risk of an endless loop (caught in review) | Counting an unsigned variable down while testing `>= 0` is always true | Counted the iterations, which stops at 0, and computed the shift from them | An unsigned value wraps around instead of going negative |

## 10. What I would do next

- Print a button press counter, and the value of `USART_SR` when I type `r`.
- Signed numbers (`uart_send_int`), including the most negative value.
- Use these functions as the debug output for the timer and ADC projects.

## 11. Resources used

- RM0390: STM32F446xx reference manual (USART registers)
- UM1724: STM32 Nucleo-64 boards user manual
- Beej's Guide to C (arrays, strings, integer types, bitwise operations)