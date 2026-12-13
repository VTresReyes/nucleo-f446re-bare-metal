/**
 * 03-uart-numbers: print numbers over UART without printf (bare metal, no HAL)
 *
 * Board:   NUCLEO-F446RE (STM32F446RE, Cortex-M4, 16 MHz HSI after reset)
 * Link:    USART2 on PA2 (TX) / PA3 (RX), routed by the on-board ST-LINK to a
 *          virtual COM port on the PC. Serial settings: 115200 baud, 8N1.
 *
 * Behaviour (current):
 *   - Prints a set of test values as hex ("0x" + 8 digits), one per line,
 *     then toggles the user LED (LD2, PA5) once per round.
 *
 * Functions:
 *   - uart_send_uint(): unsigned number as decimal text.
 *   - uart_send_hex():  32-bit number as 8 hex digits, using get_field().
 *   - button_pressed() and uart_receive() come from 02-uart-hello. They are not
 *     called yet; they are kept for the next step (press counter and register
 *     dump), so the compiler warns that they are unused.
 *
 * Design: everything is polled and blocking while text is being sent.
 *
 * Sources: RM0390 (memory map, RCC, GPIO, USART), STM32F446 datasheet
 * (alternate function table), UM1724 (which pins the LED, button and
 * virtual COM port use).
 */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "bits.h"   /* set_bit, clear_bit, toggle_bit, test_bit, set_field, get_field */

/* ---------------------------------------------------------------------------
 * Register block layouts
 * Each struct mirrors the hardware: members are in address order, and the
 * offsets in the comments come from the RM0390 register maps. Accessed only
 * through pointers to the peripheral base addresses (see below).
 * ------------------------------------------------------------------------ */

/* GPIO port (same layout for GPIOA, GPIOC, ...). */
typedef struct {
	volatile uint32_t GPIO_MODER;		// 0x00
	volatile uint32_t GPIO_OTYPER;		// 0x04
	volatile uint32_t GPIO_OSPEEDR;		// 0x08
	volatile uint32_t GPIO_PUPDR;		// 0x0C
	volatile uint32_t GPIO_IDR;			// 0x10
	volatile uint32_t GPIO_ODR;			// 0x14
	volatile uint32_t GPIO_BSRR;		// 0x18
	volatile uint32_t GPIO_LCKR;		// 0x1C
	volatile uint32_t GPIO_AFRL;		// 0x20
	volatile uint32_t GPIO_AFRH;		// 0x24
} MY_GPIO_TypeDef;

/* Reset and clock control. The RESERVEDn members are gaps in the hardware map;
 * they keep the later registers at their correct offsets. */
typedef struct {
	volatile uint32_t RCC_CR;			// 0x00
	volatile uint32_t RCC_PLLCFGR;  	// 0x04
	volatile uint32_t RCC_CFGR;			// 0x08
	volatile uint32_t RCC_CIR;			// 0x0C
	volatile uint32_t RCC_AHB1RSTR;		// 0x10
	volatile uint32_t RCC_AHB2RSTR;		// 0x14
	volatile uint32_t RCC_AHB3RSTR;		// 0x18
	volatile uint32_t RESERVED0;		// 0x1C
	volatile uint32_t RCC_APB1RSTR;		// 0x20
	volatile uint32_t RCC_APB2RSTR;		// 0x24
	volatile uint32_t RESERVED1;		// 0x28
	volatile uint32_t RESERVED2;		// 0x2C
	volatile uint32_t RCC_AHB1ENR;		// 0x30
	volatile uint32_t RCC_AHB2ENR;		// 0x34
	volatile uint32_t RCC_AHB3ENR;		// 0x38
	volatile uint32_t RESERVED3;		// 0x3C
	volatile uint32_t RCC_APB1ENR;		// 0x40
	volatile uint32_t RCC_APB2ENR;		// 0x44
	volatile uint32_t RESERVED4;		// 0x48
	volatile uint32_t RESERVED5;		// 0x4C
	volatile uint32_t RCC_AHB1LPENR;	// 0x50
	volatile uint32_t RCC_AHB2LPENR;	// 0x54
	volatile uint32_t RCC_AHB3LPENR;	// 0x58
	volatile uint32_t RESERVED6;		// 0x5C
	volatile uint32_t RCC_APB1LPENR;	// 0x60
	volatile uint32_t RCC_APB2LPENR;	// 0x64
	volatile uint32_t RESERVED7;		// 0x68
	volatile uint32_t RESERVED8;		// 0x6C
	volatile uint32_t RCC_BDCR;			// 0x70
	volatile uint32_t RCC_CSR;			// 0x74
	volatile uint32_t RESERVED9;		// 0x78
	volatile uint32_t RESERVED10;		// 0x7C
	volatile uint32_t RCC_SSCGR;		// 0x80
	volatile uint32_t RCC_PLLI2SCFGR;	// 0x84
	volatile uint32_t RCC_PLLSAICFGR;	// 0x88
	volatile uint32_t RCC_DCKCFGR;		// 0x8C
	volatile uint32_t RCC_CKGATENR;		// 0x90
	volatile uint32_t RCC_DCKCFGR2;		// 0x94
} MY_RCC_TypeDef;

/* USART (same layout for USART1/2/3/6). */
typedef struct {
	volatile uint32_t USART_SR;			// 0x00 status
	volatile uint32_t USART_DR;			// 0x04 data (write = transmit, read = receive)
	volatile uint32_t USART_BRR;		// 0x08 baud rate
	volatile uint32_t USART_CR1;		// 0x0C control 1
	volatile uint32_t USART_CR2;		// 0x10
	volatile uint32_t USART_CR3;		// 0x14
	volatile uint32_t USART_GTPR;		// 0x18
} MY_USART_TypeDef;

/* Compile-time layout checks: the build fails if a struct does not match the
 * offsets written in the manual. */
_Static_assert(offsetof(MY_RCC_TypeDef, RCC_AHB1ENR) == 0x30u, "AHB1ENR offset");
_Static_assert(offsetof(MY_GPIO_TypeDef, GPIO_IDR) == 0x10u, "IDR offset");
_Static_assert(offsetof(MY_GPIO_TypeDef, GPIO_ODR) == 0x14u, "ODR offset");
_Static_assert(offsetof(MY_RCC_TypeDef, RCC_DCKCFGR2) == 0x94u, "DCKCFGR2 offset");
_Static_assert(offsetof(MY_USART_TypeDef, USART_CR1) == 0x0Cu, "CR1 offset");

/* ---------------------------------------------------------------------------
 * Peripheral base addresses (RM0390, memory map)
 * ------------------------------------------------------------------------ */
#define MY_GPIOA  ((MY_GPIO_TypeDef *)0x40020000u)
#define MY_GPIOC  ((MY_GPIO_TypeDef *)0x40020800u)
#define MY_RCC    ((MY_RCC_TypeDef *)0x40023800u)
#define MY_USART2 ((MY_USART_TypeDef *)0x40004400u)   /* on the APB1 bus */

/* ---------------------------------------------------------------------------
 * Bit positions and field values
 * ------------------------------------------------------------------------ */

/* Clock enable bits: RCC_AHB1ENR (GPIO ports) and RCC_APB1ENR (USART2). */
#define GPIOAEN  0u
#define GPIOCEN  2u
#define USART2EN 17u

/* Field widths (in bits): MODER uses 2 bits per pin, AFRL/AFRH use 4. */
#define GPIO_MODER_WIDTH 2u
#define GPIO_AFR_WIDTH   4u

/* LED LD2 on PA5. MODER field starts at bit 2 * pin; value 01 = output.
 * (LED_MODER is the VALUE to write, not a register.) */
#define LED_PIN        5u
#define LED_MODER_POS  (LED_PIN * 2u)
#define LED_MODER      1u

/* Button B1 on PC13. Value 00 = input. B1 has an external pull-up, so it
 * reads 0 while pressed (active-low, confirmed on my board). */
#define B1_PIN            13u
#define B1_MODER_POS      (B1_PIN * 2u)
#define B1_MODER          0u
#define B1_PRESSED_LEVEL  0u
#define B1_RELEASED_LEVEL (1u - B1_PRESSED_LEVEL)

/* USART2 pins: value 10 = alternate function mode, then AF7 selects USART2.
 * Both pins are in AFRL (pins 0-7); each pin has a 4-bit field. */
#define PA2_MODER_POS 4u     /* MODER bits 5:4   */
#define PA2_MODER     0x2u
#define PA2_AFRL_POS  8u     /* AFRL bits 11:8   */
#define PA2_AFRL      0x7u

#define PA3_MODER_POS 6u     /* MODER bits 7:6   */
#define PA3_MODER     0x2u
#define PA3_AFRL_POS  12u    /* AFRL bits 15:12  */
#define PA3_AFRL      0x7u

/* 115200 baud from PCLK1 = 16 MHz with OVER8 = 0:
 *   USARTDIV = 16e6 / (16 * 115200) = 8.6806
 *   mantissa 8, fraction 0.6806 * 16 = 10.89 -> 11
 *   BRR = (8 << 4) | 11 = 0x8B  (actual baud about 115108, error -0.08 %) */
#define USART2_BRR_115200 0x8Bu

/* USART_CR1 bits */
#define USART2_TE 3u     /* transmitter enable */
#define USART2_RE 2u     /* receiver enable    */
#define USART2_UE 13u    /* USART enable       */

/* USART_SR bits */
#define TXE_POS  7u      /* transmit data register empty (OK to write DR) */
#define TC_POS   6u      /* transmission complete (last byte fully sent)  */
#define RXNE_POS 5u      /* receive data register not empty (a byte is waiting) */

/* A uint32_t has at most 10 decimal digits (4294967295). */
#define MAX_UINT32_DIGITS 10u

/* ---------------------------------------------------------------------------
 * Initialization
 * ------------------------------------------------------------------------ */

/* Set up USART2 on PA2/PA3 at 115200 8N1. Must run before led_init(): it also
 * turns on the GPIOA clock, which led_init() relies on. */
static void uart_init(void) {
	// Clocks first: peripherals ignore register writes until their clock is on
	MY_RCC->RCC_AHB1ENR = set_bit(MY_RCC->RCC_AHB1ENR, GPIOAEN);
	MY_RCC->RCC_APB1ENR = set_bit(MY_RCC->RCC_APB1ENR, USART2EN);
	// PA2 (TX): alternate function mode, AF7
	MY_GPIOA->GPIO_MODER = set_field(MY_GPIOA->GPIO_MODER, PA2_MODER, PA2_MODER_POS, GPIO_MODER_WIDTH);
	MY_GPIOA->GPIO_AFRL = set_field(MY_GPIOA->GPIO_AFRL, PA2_AFRL, PA2_AFRL_POS, GPIO_AFR_WIDTH);
	// PA3 (RX): alternate function mode, AF7
	MY_GPIOA->GPIO_MODER = set_field(MY_GPIOA->GPIO_MODER, PA3_MODER, PA3_MODER_POS, GPIO_MODER_WIDTH);
	MY_GPIOA->GPIO_AFRL = set_field(MY_GPIOA->GPIO_AFRL, PA3_AFRL, PA3_AFRL_POS, GPIO_AFR_WIDTH);
	// Baud rate (see the calculation above)
	MY_USART2->USART_BRR = USART2_BRR_115200;
	// Enable transmitter, receiver, then the USART itself
	MY_USART2->USART_CR1 = set_bit(MY_USART2->USART_CR1, USART2_TE);
	MY_USART2->USART_CR1 = set_bit(MY_USART2->USART_CR1, USART2_RE);
	MY_USART2->USART_CR1 = set_bit(MY_USART2->USART_CR1, USART2_UE);
}

/* PA5 as a general-purpose output. Uses the GPIOA clock enabled in uart_init(). */
static void led_init(void) {
	MY_GPIOA->GPIO_MODER = set_field(MY_GPIOA->GPIO_MODER, LED_MODER, LED_MODER_POS, GPIO_MODER_WIDTH);
}

/* PC13 as an input (needs its own port clock, GPIOC). */
static void button_init(void) {
	MY_RCC->RCC_AHB1ENR = set_bit(MY_RCC->RCC_AHB1ENR, GPIOCEN);
	MY_GPIOC->GPIO_MODER = set_field(MY_GPIOC->GPIO_MODER, B1_MODER, B1_MODER_POS, GPIO_MODER_WIDTH);
}

/* ---------------------------------------------------------------------------
 * LED and button
 * ------------------------------------------------------------------------ */

static void toggle_led(void) {
	MY_GPIOA->GPIO_ODR = toggle_bit(MY_GPIOA->GPIO_ODR, LED_PIN);
}

/* Returns true ONCE per press: only on the pass where the button went from
 * released to pressed. Call it on every pass of the main loop. A held button
 * does not repeat, because the previous level is remembered between calls.
 * (Not called yet in this project; kept for the press counter.) */
static bool button_pressed(void) {
	static unsigned prev = B1_RELEASED_LEVEL;   // starts "released", so a button held at power-up is not a press
	const unsigned now = test_bit(MY_GPIOC->GPIO_IDR, B1_PIN);
	const bool pressed = (now == B1_PRESSED_LEVEL) && (prev == B1_RELEASED_LEVEL);
	prev = now;                                  // update on EVERY call, not only on a press
	return pressed;
}

/* ---------------------------------------------------------------------------
 * UART
 * ------------------------------------------------------------------------ */

/* Send one byte. Blocks until the transmit register is free, then writes it. */
static void uart_send_char(unsigned char c) {
	while(!test_bit(MY_USART2->USART_SR, TXE_POS)) {}   // wait for TXE
	MY_USART2->USART_DR = (uint32_t)c;                  // writing DR starts the transmission
}

/* Send a NUL-terminated string. Blocks for about 87 us per character at
 * 115200 baud. After the last character it waits for TC, so the final byte
 * has fully left the chip when this returns. */
static void uart_send_string(const char *c) {
    unsigned int i = 0;
    while(c[i] != '\0') {
    	uart_send_char(c[i]);
    	i++;
    }
    while(!test_bit(MY_USART2->USART_SR, TC_POS)) {}
}

/* Non-blocking receive. If a byte is waiting, stores it in *out and returns
 * true; otherwise returns false immediately. Returns a status instead of the
 * byte because every value 0-255 is a valid character.
 * (Not called yet in this project; kept for the register-dump command.) */
static bool uart_receive(unsigned char *out) {
	if(!test_bit(MY_USART2->USART_SR, RXNE_POS)) {
		return false;                                // nothing arrived
	}
	*out = (unsigned char)MY_USART2->USART_DR;       // reading DR also clears RXNE
	return true;
}

/* Send an unsigned number as decimal text, e.g. 407 -> "407".
 * Dividing by 10 peels off the last digit first, so the digits are stored
 * in reverse and then sent back-to-front. A do-while runs the first loop at
 * least once, so 0 still produces the character '0'.
 * Does not print a newline. */
static void uart_send_uint(uint32_t n) {
	unsigned count = 0;
	char digits[MAX_UINT32_DIGITS];

	// Collect digits, last digit first
	do {
		digits[count] = (char)((n % 10) + '0');   // 0-9 -> '0'-'9'
		count++;
		n = n / 10;                                // drop the digit just taken
	} while(n != 0);

	// Send them in reverse so the most significant digit goes first
	while (count != 0) {
		count--;
		uart_send_char((unsigned char)digits[count]);
	}
}

/* Send a 32-bit number as hex text with a "0x" prefix and exactly 8 digits,
 * e.g. 0x8B -> "0x0000008B". Most significant digit first. No newline.
 * A hex digit is a 4-bit field, so a 32-bit number is eight fields: bits 31:28
 * down to bits 3:0. get_field() returns each one as a value 0-15, which indexes
 * the lookup string below. The loop counts iterations (8 down to 1) as an
 * unsigned number and derives the shift from it; counting the shift itself down
 * to 0 with an unsigned variable would never end. */
static void uart_send_hex(uint32_t n) {
	const char *hexadecimals = "0123456789ABCDEF";   // index = digit value
	const unsigned width = 4u;                        // bits per hex digit

	uart_send_string("0x");

	for(unsigned i = 8; i > 0; i--) {
		unsigned shift = (i - 1) * width;             // 28, 24, ..., 0
		uart_send_char(hexadecimals[get_field(n, shift, width)]);
	}
}

/* ---------------------------------------------------------------------------
 * Main
 * ------------------------------------------------------------------------ */
int main(void) {
	uart_init();     // must come before led_init() (enables the GPIOA clock)
	led_init();
	button_init();
	for(;;) {
		// Test values for uart_send_hex. Expected lines on the terminal:
		//   0x0000008B  0xDEADBEEF  0x00000000
		//   0x12345678  0xFFFFFFFF  0x80000000
		uart_send_hex(0x8B);
		uart_send_string("\r\n");
		uart_send_hex(0xDEADBEEF);
		uart_send_string("\r\n");
		uart_send_hex(0);
		uart_send_string("\r\n");
		uart_send_hex(0x12345678);
		uart_send_string("\r\n");
		uart_send_hex(0xFFFFFFFF);
		uart_send_string("\r\n");
		uart_send_hex(0x80000000);
		uart_send_string("\r\n");
		toggle_led();                           // LED flips once per round
		for (volatile uint32_t i = 0; i < 2000000u; i++) {}   // crude pause between rounds
	}
}
