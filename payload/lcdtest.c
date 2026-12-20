/* First LCD test for the ATJ2127 player, run from RAM through adfus.
 *
 * Board facts (from the stock DRV_LCD.DRV + Actions US212A SDK, "DEMO" variant):
 *   panel: ST7735S-class, 8080 8-bit via the EXTMEM (EMIF) port, RGB565, 128x160
 *   LCD reset = GPIO_A0, LCD chip select = GPIO_A15 (+ EXTMEM CE4), backlight = GPIO_A16
 * Nothing here touches flash.
 */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))

#define MRCR          0xc0000000
#define CLKENCTL      0xc0000008
#define LCDCLKCTL     0xc0000020
#define LCD_CTL       0xc00d0000
#define LCD_CLKCTL    0xc00d0004
#define EXTMEM_CTL    0xc00d0008
#define EXTMEM_CLKCTL 0xc00d000c
#define EXTMEM_DATA   0xc00d0010
#define GPIO_AOUTEN   0xc0090000
#define GPIO_ADAT     0xc0090008
#define MFP_CTL0      0xc009002c
#define MFP_CTL1      0xc0090030
#define MFP_CTL2      0xc0090034
#define WD_CTL        0xc012001c

#define PIN_RST (1u << 0)
#define PIN_CS  (1u << 15)
#define PIN_BL  (1u << 16)

static void wd(void) { REG(WD_CTL) |= 1; }

static void delay_ms(unsigned ms) {
	while (ms--) {
		wd();
		for (volatile unsigned i = 0; i < 6000; i++) {}
	}
}

static void delay_us(unsigned us) {
	for (volatile unsigned i = 0; i < us * 6; i++) {}
}

static void mfp_to_emif(void) {
	uint32_t v;
	/* EM_RDB=A10 (1), EM_WRB=A11 (1), EM_RS=A12 (2) */
	v = REG(MFP_CTL0);
	v &= ~((3u << 18) | (7u << 20) | (7u << 23));
	v |= (1u << 18) | (1u << 20) | (2u << 23);
	REG(MFP_CTL0) = v;
	/* EM_D0..D7 on A23..A30, function 1; A16 (backlight) as plain GPIO (0) */
	v = REG(MFP_CTL1);
	v &= ~((7u << 18) | (7u << 21) | (7u << 24) | (7u << 27) | (7u << 0));
	v |= (1u << 18) | (1u << 21) | (1u << 24) | (1u << 27);
	REG(MFP_CTL1) = v;
	v = REG(MFP_CTL2);
	v &= ~((7u << 0) | (7u << 3) | (7u << 6) | (7u << 9));
	v |= (1u << 0) | (1u << 3) | (1u << 6) | (1u << 9);
	REG(MFP_CTL2) = v;
	/* A15 (chip select) as plain GPIO */
	REG(MFP_CTL0) &= ~(3u << 30);
}

static void cs_on(void) {
	REG(GPIO_AOUTEN) |= PIN_CS;
	REG(EXTMEM_CTL) = (REG(EXTMEM_CTL) & 0x1fffffff) | (5u << 29); /* CE4 */
	REG(GPIO_ADAT) &= ~PIN_CS;
}

static void cs_off(void) {
	REG(EXTMEM_CTL) = (REG(EXTMEM_CTL) & 0x1fffffff) | (4u << 29);
	REG(GPIO_ADAT) |= PIN_CS;
}

static void cmd(uint8_t c) {
	REG(EXTMEM_CTL) &= ~1u;          /* RS=0 : command */
	REG(EXTMEM_DATA) = c;
	delay_us(3);
}

static void dat(uint8_t d) {
	REG(EXTMEM_CTL) |= 1u;           /* RS=1 : data */
	REG(EXTMEM_DATA) = d;
}

/* Init table copied verbatim from the stock DRV_LCD.DRV (offset 0x2a1c).
 * 0xfd = command follows, 0xfe = delay ms follows, 0xff = end, other = data. */
static const uint8_t init_tab[] = {
	0xfd,0x11, 0xfe,0x78,
	0xfd,0xb1, 0x05,0x3c,0x3c,
	0xfd,0xb2, 0x05,0x3c,0x3c,
	0xfd,0xb3, 0x05,0x3c,0x3c,0x05,0x3c,0x3c,
	0xfd,0xb4, 0x03,
	0xfd,0xc0, 0x28,0x08,0x04,
	0xfd,0xc1, 0xc0,
	0xfd,0xc2, 0x0d,0x00,
	0xfd,0xc3, 0x8d,0x2a,
	0xfd,0xc4, 0x8d,0xee,
	0xfd,0xc5, 0x1a,
	0xfd,0xe0, 0x04,0x22,0x07,0x0a,0x2e,0x30,0x25,0x2a,0x28,0x26,0x2e,0x3a,0x00,0x01,0x03,0x13,
	0xfd,0xe1, 0x04,0x16,0x06,0x0d,0x2d,0x26,0x23,0x27,0x27,0x25,0x3d,0x3b,0x00,0x01,0x04,0x13,
	0xfd,0x3a, 0x05,
	0xfd,0x36, 0xc8,
	0xfd,0x29,
	0xff
};

static void run_init_tab(void) {
	unsigned i = 0;
	while (init_tab[i] != 0xff) {
		if (init_tab[i] == 0xfd) cmd(init_tab[++i]);
		else if (init_tab[i] == 0xfe) delay_ms(init_tab[++i]);
		else dat(init_tab[i]);
		i++;
	}
}

static void window(unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
	cmd(0x2a); dat(0); dat(x0); dat(0); dat(x1);
	cmd(0x2b); dat(0); dat(y0); dat(0); dat(y1);
	cmd(0x2c);
}

#define W 128
#define H 160

static uint16_t color_at(unsigned x, unsigned y) {
	if (x < 3 || y < 3 || x >= W - 3 || y >= H - 3) return 0xffff;   /* white frame */
	if (x < 20 && y < 20) return 0x0000;                               /* black corner = origin */
	switch (y * 6 / H) {
	case 0: return 0xf800; /* red */
	case 1: return 0x07e0; /* green */
	case 2: return 0x001f; /* blue */
	case 3: return 0xffe0; /* yellow */
	case 4: return 0xf81f; /* magenta */
	default: return 0x07ff; /* cyan */
	}
}

static struct { const char *addr; unsigned size; } ret;
static char msg[] = "LCD OK";

void *entry_main(void) {
	wd();
	/* clocks: LCD + DMA on, LCD out of reset, LCD clk from 24M undivided */
	REG(CLKENCTL) |= (1u << 8) | (1u << 0);
	REG(MRCR) |= (1u << 7);
	REG(LCDCLKCTL) &= ~((1u << 0) | (3u << 1));
	REG(LCD_CLKCTL) = 0;
	REG(EXTMEM_CLKCTL) = 0;

	mfp_to_emif();

	/* backlight on (plain GPIO high, full brightness) */
	REG(GPIO_AOUTEN) |= PIN_BL;
	REG(GPIO_ADAT) |= PIN_BL;

	/* panel hardware reset */
	REG(GPIO_AOUTEN) |= PIN_RST;
	REG(GPIO_ADAT) |= PIN_RST;  delay_ms(10);
	REG(GPIO_ADAT) &= ~PIN_RST; delay_ms(15);
	REG(GPIO_ADAT) |= PIN_RST;  delay_ms(120);

	cs_on();
	run_init_tab();
	window(0, 0, W - 1, H - 1);
	REG(EXTMEM_CTL) |= 1u;
	for (unsigned y = 0; y < H; y++) {
		wd();
		for (unsigned x = 0; x < W; x++) {
			uint16_t c = color_at(x, y);
			REG(EXTMEM_DATA) = c >> 8;
			REG(EXTMEM_DATA) = c & 0xff;
		}
	}
	cs_off();

	ret.addr = msg;
	ret.size = sizeof(msg);
	return &ret;
}
