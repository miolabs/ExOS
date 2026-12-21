#ifndef ESP32S3_H
#define ESP32S3_H

// Espressif ESP32-S3: the registers that ExOS uses.
// From the ESP32-S3 Technical Reference Manual and Espressif's soc headers.

#define __REG32(addr) (*(volatile unsigned long *)(addr))

// --- memory ----------------------------------------------------------------
// internal SRAM1 is seen twice: as data at 0x3FC88000 and as code at
// 0x40378000 (the same bytes)
#define ESP32S3_SRAM1_DATA_BASE 0x3FC88000
#define ESP32S3_SRAM1_CODE_BASE 0x40378000

// --- peripherals -----------------------------------------------------------
#define ESP_GPIO_BASE 0x60004000
#define ESP_RTC_CNTL_BASE 0x60008000
#define ESP_IO_MUX_BASE 0x60009000
#define ESP_TIMG0_BASE 0x6001F000
#define ESP_TIMG1_BASE 0x60020000
#define ESP_SYSTIMER_BASE 0x60023000
#define ESP_SPI2_BASE 0x60024000
#define ESP_SPI3_BASE 0x60025000
#define ESP_USB_SERIAL_JTAG_BASE 0x60038000
#define ESP_SYSTEM_BASE 0x600C0000
#define ESP_INTERRUPT_CORE0_BASE 0x600C2000

// --- RTC_CNTL: reset, watchdogs --------------------------------------------
#define ESP_RTC_CNTL_OPTIONS0 __REG32(ESP_RTC_CNTL_BASE + 0x00)
#define ESP_RTC_CNTL_SW_SYS_RST (1UL<<31)
#define ESP_RTC_CNTL_WDTCONFIG0 __REG32(ESP_RTC_CNTL_BASE + 0x98)
#define ESP_RTC_CNTL_WDTFEED __REG32(ESP_RTC_CNTL_BASE + 0xAC)
#define ESP_RTC_CNTL_WDTWPROTECT __REG32(ESP_RTC_CNTL_BASE + 0xB0)
#define ESP_RTC_CNTL_SWD_CONF __REG32(ESP_RTC_CNTL_BASE + 0xB4)
#define ESP_RTC_CNTL_SWD_AUTO_FEED_EN (1UL<<31)
#define ESP_RTC_CNTL_SWD_WPROTECT __REG32(ESP_RTC_CNTL_BASE + 0xB8)
#define ESP_WDT_WKEY 0x50D83AA1
#define ESP_SWD_WKEY 0x8F1D312A

// --- TIMG: timer groups (only their watchdogs here) --------------------------
#define ESP_TIMG_WDTCONFIG0(base) __REG32((base) + 0x48)
#define ESP_TIMG_WDTWPROTECT(base) __REG32((base) + 0x64)

// --- SYSTEM: clocks ----------------------------------------------------------
#define ESP_SYSTEM_CPU_PER_CONF __REG32(ESP_SYSTEM_BASE + 0x10)
#define ESP_SYSTEM_CPUPERIOD_SEL(reg) ((reg) & 3)
#define ESP_SYSTEM_PERIP_CLK_EN0 __REG32(ESP_SYSTEM_BASE + 0x18)
#define ESP_SYSTEM_PERIP_RST_EN0 __REG32(ESP_SYSTEM_BASE + 0x20)
#define ESP_SYSTEM_SYSCLK_CONF __REG32(ESP_SYSTEM_BASE + 0x60)
#define ESP_SYSTEM_PRE_DIV_CNT(reg) ((reg) & 0x3FF)
#define ESP_SYSTEM_SOC_CLK_SEL(reg) (((reg) >> 10) & 3)
#define ESP_SOC_CLK_SEL_XTAL 0
#define ESP_SOC_CLK_SEL_PLL 1
#define ESP_SOC_CLK_SEL_RC_FAST 2

#define ESP32S3_XTAL_HZ 40000000
#define ESP32S3_RC_FAST_HZ 17500000

// --- INTERRUPT_CORE0: which processor interrupt a peripheral raises ---------
// one register for every source (esp32s3_irq_t), in order
#define ESP_INTERRUPT_CORE0_MAP(source) __REG32(ESP_INTERRUPT_CORE0_BASE + 4 * (source))
#define ESP_INTERRUPT_CORE0_INTR_STATUS(n) __REG32(ESP_INTERRUPT_CORE0_BASE + 0x18C + 4 * (n))

// interrupt sources (the ones ExOS has a use for)
typedef enum
{
	ESP32S3_IRQ_GPIO = 16,
	ESP32S3_IRQ_SPI2 = 21,
	ESP32S3_IRQ_SPI3 = 22,
	ESP32S3_IRQ_SYSTIMER_TARGET0 = 57,
	ESP32S3_IRQ_USB_SERIAL_JTAG = 96,
	ESP32S3_IRQ_COUNT = 99
} esp32s3_irq_t;

// --- USB_SERIAL_JTAG: the serial port of the chip's own usb device -----------
#define ESP_USB_SERIAL_JTAG_EP1 __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x00)
#define ESP_USB_SERIAL_JTAG_EP1_CONF __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x04)
#define ESP_USB_SERIAL_JTAG_WR_DONE (1<<0)
#define ESP_USB_SERIAL_JTAG_IN_EP_DATA_FREE (1<<1)
#define ESP_USB_SERIAL_JTAG_OUT_EP_DATA_AVAIL (1<<2)
#define ESP_USB_SERIAL_JTAG_INT_RAW __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x08)
#define ESP_USB_SERIAL_JTAG_INT_ST __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x0C)
#define ESP_USB_SERIAL_JTAG_INT_ENA __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x10)
#define ESP_USB_SERIAL_JTAG_INT_CLR __REG32(ESP_USB_SERIAL_JTAG_BASE + 0x14)
#define ESP_USB_SERIAL_JTAG_INT_SERIAL_OUT_RECV_PKT (1<<2)
#define ESP_USB_SERIAL_JTAG_INT_SERIAL_IN_EMPTY (1<<3)

// --- GPIO, IO_MUX ------------------------------------------------------------
#define ESP_GPIO_OUT_W1TS __REG32(ESP_GPIO_BASE + 0x08)
#define ESP_GPIO_OUT_W1TC __REG32(ESP_GPIO_BASE + 0x0C)
#define ESP_GPIO_OUT1_W1TS __REG32(ESP_GPIO_BASE + 0x14)
#define ESP_GPIO_OUT1_W1TC __REG32(ESP_GPIO_BASE + 0x18)
#define ESP_GPIO_ENABLE_W1TS __REG32(ESP_GPIO_BASE + 0x24)
#define ESP_GPIO_ENABLE_W1TC __REG32(ESP_GPIO_BASE + 0x28)
#define ESP_GPIO_ENABLE1_W1TS __REG32(ESP_GPIO_BASE + 0x30)
#define ESP_GPIO_ENABLE1_W1TC __REG32(ESP_GPIO_BASE + 0x34)
#define ESP_GPIO_IN __REG32(ESP_GPIO_BASE + 0x3C)
#define ESP_GPIO_IN1 __REG32(ESP_GPIO_BASE + 0x40)
#define ESP_GPIO_PIN(n) __REG32(ESP_GPIO_BASE + 0x74 + 4 * (n))
#define ESP_GPIO_PIN_PAD_DRIVER (1<<2)		// open drain
#define ESP_GPIO_FUNC_IN_SEL_CFG(signal) __REG32(ESP_GPIO_BASE + 0x154 + 4 * (signal))
#define ESP_GPIO_FUNC_OUT_SEL_CFG(n) __REG32(ESP_GPIO_BASE + 0x554 + 4 * (n))
#define ESP_GPIO_FUNC_OUT_SEL_GPIO 256		// the pin follows GPIO_OUT

#define ESP_IO_MUX_GPIO(n) __REG32(ESP_IO_MUX_BASE + 0x04 + 4 * (n))
#define ESP_IO_MUX_FUN_PD (1<<7)
#define ESP_IO_MUX_FUN_PU (1<<8)
#define ESP_IO_MUX_FUN_IE (1<<9)
#define ESP_IO_MUX_FUN_DRV(n) ((n) << 10)
#define ESP_IO_MUX_MCU_SEL(n) ((n) << 12)
#define ESP_IO_MUX_MCU_SEL_MASK (7 << 12)
#define ESP_IO_MUX_FUNC_GPIO 1

#define ESP32S3_GPIO_COUNT 49
#define ESP_PIN_NONE 0xFFFFFFFFU

// signals of the general purpose spi (SPI2, "FSPI") in the gpio matrix
#define ESP_SIGNAL_FSPICLK 101
#define ESP_SIGNAL_FSPIQ 102	// MISO
#define ESP_SIGNAL_FSPID 103	// MOSI
#define ESP_GPIO_FUNC_OUT_OEN_SEL (1<<10)	// output enable from GPIO_ENABLE
#define ESP_GPIO_FUNC_IN_SEL (1<<7)			// input from the gpio matrix

// --- SPI (general purpose spi: SPI2, SPI3) -----------------------------------
#define ESP_SPI_CMD(base) __REG32((base) + 0x00)
#define ESP_SPI_CMD_UPDATE (1UL<<23)
#define ESP_SPI_CMD_USR (1UL<<24)
#define ESP_SPI_CTRL(base) __REG32((base) + 0x08)
#define ESP_SPI_CLOCK(base) __REG32((base) + 0x0C)
#define ESP_SPI_CLOCK_EQU_SYSCLK (1UL<<31)
#define ESP_SPI_CLOCK_DIV(pre, n) (((pre) << 18) | ((n) << 12) | ((((n) + 1) / 2 - 1) << 6) | (n))
#define ESP_SPI_USER(base) __REG32((base) + 0x10)
#define ESP_SPI_USER_DOUTDIN (1UL<<0)		// full duplex
#define ESP_SPI_USER_CK_OUT_EDGE (1UL<<9)
#define ESP_SPI_USER_USR_MISO (1UL<<28)
#define ESP_SPI_USER_USR_MOSI (1UL<<27)
#define ESP_SPI_MS_DLEN(base) __REG32((base) + 0x1C)
#define ESP_SPI_MISC(base) __REG32((base) + 0x20)
#define ESP_SPI_MISC_CS_DIS_ALL 0x3F
#define ESP_SPI_MISC_CK_IDLE_EDGE (1UL<<29)
#define ESP_SPI_DMA_CONF(base) __REG32((base) + 0x30)
#define ESP_SPI_W(base, n) __REG32((base) + 0x98 + 4 * (n))
#define ESP_SPI_SLAVE(base) __REG32((base) + 0xE0)
#define ESP_SPI_CLK_GATE(base) __REG32((base) + 0xE8)
#define ESP_SPI_CLK_GATE_CLK_EN (1<<0)
#define ESP_SPI_CLK_GATE_MST_CLK_ACTIVE (1<<1)
#define ESP_SPI_CLK_GATE_MST_CLK_SEL (1<<2)	// 0 = crystal, 1 = 80MHz from the PLL

#define ESP_SYSTEM_PERIP_SPI2 (1<<6)	// in PERIP_CLK_EN0, PERIP_RST_EN0

// --- machine layer -----------------------------------------------------------
// frequency of the cpu clock, Hz
extern unsigned SystemCoreClock;

typedef void (*esp32s3_irq_handler_t)(void);

// routes an interrupt source to the cpu and sets its handler, which runs as
// every ExOS interrupt handler does: with the other interrupts masked
void esp32s3_irq_enable(esp32s3_irq_t source, esp32s3_irq_handler_t handler);
void esp32s3_irq_disable(esp32s3_irq_t source);

// pins of an spi module (0 = SPI2), to call before hal_ssp_initialize();
// ESP_PIN_NONE for one that is not used. The select line is the board's
void spi_esp32s3_set_pins(unsigned module, unsigned sck, unsigned mosi, unsigned miso);

// output for when nothing else works (startup, faults): writes to the usb
// serial port without interrupts, and gives up if nobody reads it
void esp32s3_debug_puts(const char *text);
void esp32s3_debug_hex(const char *name, unsigned long value);

#endif // ESP32S3_H
