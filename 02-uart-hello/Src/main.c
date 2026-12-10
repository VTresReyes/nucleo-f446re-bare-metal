#include <stdint.h>
#include <stddef.h>
#include "bits.h"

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

typedef struct {
	volatile uint32_t USART_SR;			// 0x00
	volatile uint32_t USART_DR;			// 0x04
	volatile uint32_t USART_BRR;		// 0x08
	volatile uint32_t USART_CR1;		// 0x0C
	volatile uint32_t USART_CR2;		// 0x10
	volatile uint32_t USART_CR3;		// 0x14
	volatile uint32_t USART_GTPR;		// 0x18
} MY_USART_TypeDef;

_Static_assert(offsetof(MY_RCC_TypeDef, RCC_AHB1ENR) == 0x30u, "AHB1ENR offset");
_Static_assert(offsetof(MY_GPIO_TypeDef, GPIO_IDR) == 0x10u, "IDR offset");
_Static_assert(offsetof(MY_GPIO_TypeDef, GPIO_ODR) == 0x14u, "ODR offset");
_Static_assert(offsetof(MY_RCC_TypeDef, RCC_DCKCFGR2) == 0x94u, "DCKCFGR2 offset");
_Static_assert(offsetof(MY_USART_TypeDef, USART_CR1) == 0x0Cu, "CR1 offset");

#define MY_GPIOA ((MY_GPIO_TypeDef *)0x40020000u)
#define MY_RCC ((MY_RCC_TypeDef *)0x40023800u)
#define MY_USART2 ((MY_USART_TypeDef *)0x40004400u)

#define GPIOAEN 0u
#define USART2EN 17u

#define PA2_MODER_POS 4u
#define PA2_MODER 0x2u
#define PA2_AFRL_POS 8u
#define PA2_AFRL 0x7u

#define PA3_MODER_POS 6u
#define PA3_MODER 0x2u
#define PA3_AFRL_POS 12u
#define PA3_AFRL 0x7u

#define GPIO_MODER_WIDTH 2u
#define GPIO_AFR_WIDTH 4u

#define USART2_BRR_115200 0x8Bu

#define USART2_TE 3u
#define USART2_UE 13u

#define TXE_POS 7u
#define TC_POS 6u

static void uart_init(void) {
	// Enable GPIOA clock
	MY_RCC->RCC_AHB1ENR = set_bit(MY_RCC->RCC_AHB1ENR, GPIOAEN);
	// Enable USART2 clock
	MY_RCC->RCC_APB1ENR = set_bit(MY_RCC->RCC_APB1ENR, USART2EN);
	// Configure PA2 as AF7
	MY_GPIOA->GPIO_MODER = set_field(MY_GPIOA->GPIO_MODER, PA2_MODER, PA2_MODER_POS, GPIO_MODER_WIDTH);
	MY_GPIOA->GPIO_AFRL = set_field(MY_GPIOA->GPIO_AFRL, PA2_AFRL, PA2_AFRL_POS, GPIO_AFR_WIDTH);
	// Configure PA3 as AF7
	MY_GPIOA->GPIO_MODER = set_field(MY_GPIOA->GPIO_MODER, PA3_MODER, PA3_MODER_POS, GPIO_MODER_WIDTH);
	MY_GPIOA->GPIO_AFRL = set_field(MY_GPIOA->GPIO_AFRL, PA3_AFRL, PA3_AFRL_POS, GPIO_AFR_WIDTH);
	// Configure baud rate to 115200
	MY_USART2->USART_BRR = USART2_BRR_115200;
	// Enable TE, UE
	MY_USART2->USART_CR1 = set_bit(MY_USART2->USART_CR1, USART2_TE);
	MY_USART2->USART_CR1 = set_bit(MY_USART2->USART_CR1, USART2_UE);
}

static void uart_send_char(unsigned char c) {
	// Wait for TXE
	while(!test_bit(MY_USART2->USART_SR, TXE_POS)) {}
	MY_USART2->USART_DR = (uint32_t)c;
}

static void uart_send_string(const char *c) {
	unsigned int i = 0;
	while(c[i] != '\0') {
		uart_send_char(c[i]);
		i++;
	}
	while(!test_bit(MY_USART2->USART_SR, TC_POS)) {}
}


int main(void) {
	uart_init();
		for(;;) {
			uart_send_string("Hello, world!\r\n");
			for (volatile uint32_t i = 0; i < 1000000u; i++) { }
		}
}
