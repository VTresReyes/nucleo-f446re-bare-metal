# stm32-bare-metal

Bare-metal C on the STM32 NUCLEO-F446RE. My code uses no HAL and no vendor register headers; the register definitions are my own, with each address and bit position checked against the reference manual (RM0390) and the device datasheet.

- **Board:** NUCLEO-F446RE (STM32F446RE, Arm Cortex-M4)
- **Language:** C11 (gnu11 for firmware)
- **Tools:** STM32CubeIDE (firmware), VS Code + GCC (host-side tests)

## Projects

| Folder | What it is | Status |
|---|---|---|
| [`bit-toolkit/`](bit-toolkit/) | Header-only helpers to set, clear, toggle, and test bits and insert bit fields, with tests that run on a PC | Done |
| [`fake-peripheral/`](fake-peripheral/) | A register-block driver tested against a fake device in RAM | Done |
| [`01-led-button-blink/`](01-led-button-blink/) | Blinks LD2 at three speeds chosen with the B1 button, using polling and edge detection | Done |
| [`02-uart-hello/`](02-uart-hello/) | Sends and receives text between the NUCLEO-F446RE and a PC serial monitor over the board's USB cable, using USART2 | Done |
| [`03-uart-numbers/`](03-uart-numbers/) | Prints numbers over UART as decimal and hexadecial texts, without `printf` | In Progress |

## How to build

- **Host-side tests:** in `bit-toolkit/` or `fake-peripheral/`, run
  `gcc -Wall -Wextra -Werror main.c -o main`.
- **Firmware:** import `01-led-button-blink/`, `02-uart-hello/`, or `03-uart-numbers/`
  into STM32CubeIDE (File > Import > Existing Projects into Workspace, with
  "Copy projects into workspace" unchecked) and run it on the board.
- **UART projects (02 and 03):** open a serial monitor on the board's COM port at
+  115200 baud, 8N1.

## What I'm learning

- C for embedded work
- Reading reference manuals
- Register-level programming, including mapping register structs onto hardware addresses
- Debugging with the ST-LINK
- Writing code that can be tested
- Serial communication over UART, and designing polled loops that never block
- Converting numbers to text (digit extraction and ASCII)

## Roadmap

- UART: print numbers in decimal and hex without `printf`, `sprintf`, or `itoa`
- SysTick timer: millisecond tick, non-blocking delays, reaction-time game
- Interrupts: button (EXTI) and UART receive with a ring buffer
- ADC and DMA: oscilloscope with data streaming to a PC
- FreeRTOS: tasks, queues, and mutexes
- One specialization: CAN bus, bootloader, or PID motor control
