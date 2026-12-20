/* Minimal hardware layer for our ATJ2127 OS (header-only, included by each payload).
 * Board: ST7735S 128x160 RGB565 on EXTMEM 8080 bus, RST=GPIO_A0, CS=GPIO_A15, BL=GPIO_A16.
 * Keys: M=A1, RIGHT=A31, LEFT=B21, PLAY=matrix A31/B21, POWER=PMU RTCVDD bit31.
 */
#pragma once
#include <stdint.h>

#ifdef SIM
volatile uint32_t *sim_reg(uint32_t a);
#define REG(a) (*sim_reg((uint32_t)(a)))
#define REG8(a) (*(volatile uint8_t *)sim_reg((uint32_t)(a)))
#else
#define REG(a) (*(volatile uint32_t *)(a))
#define REG8(a) (*(volatile uint8_t *)(a))
#endif

#define MRCR          0xc0000000
#define CLKENCTL      0xc0000008
#define LCDCLKCTL     0xc0000020
#define SYSTEM_VOL    0xc0020050
#define SYSTEM_CTL_RTCVDD 0xc0020054
#define GPIO_AOUTEN   0xc0090000
#define GPIO_ADAT     0xc0090008
#define MFP_CTL0      0xc009002c
#define MFP_CTL1      0xc0090030
#define MFP_CTL2      0xc0090034
#define LCD_CLKCTL    0xc00d0004
#define EXTMEM_CTL    0xc00d0008
#define EXTMEM_CLKCTL 0xc00d000c
#define EXTMEM_DATA   0xc00d0010
#define WD_CTL        0xc012001c

#define PIN_RST (1u << 0)
#define PIN_CS  (1u << 15)
#define PIN_BL  (1u << 16)

#define LCD_W 128
#define LCD_H 160

#define RGB(r, g, b) ((uint16_t)((((r) & 0xf8) << 8) | (((g) & 0xfc) << 3) | ((b) >> 3)))

#ifndef SIM
/* the compiler may emit calls to these even with -ffreestanding */
void *memset(void *d, int c, unsigned n) { unsigned char *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#else
#include <string.h>
#endif

static inline void wd(void) { REG(WD_CTL) |= 1; }

static void delay_ms(unsigned ms) {
	while (ms--) {
		wd();
		for (volatile unsigned i = 0; i < 6000; i++) {}
	}
}

static void delay_us(unsigned us) {
	for (volatile unsigned i = 0; i < us * 6; i++) {}
}

/* ---------------- LCD ---------------- */

static void lcd_mfp(void) {
	uint32_t v;
	v = REG(MFP_CTL0);                       /* RDB=A10(1) WRB=A11(1) RS=A12(2), A15 GPIO */
	v &= ~((3u << 18) | (7u << 20) | (7u << 23) | (3u << 30));
	v |= (1u << 18) | (1u << 20) | (2u << 23);
	REG(MFP_CTL0) = v;
	v = REG(MFP_CTL1);                       /* D0..D3 = A23..A26 (1), A16 GPIO */
	v &= ~((7u << 18) | (7u << 21) | (7u << 24) | (7u << 27) | (7u << 0));
	v |= (1u << 18) | (1u << 21) | (1u << 24) | (1u << 27);
	REG(MFP_CTL1) = v;
	v = REG(MFP_CTL2);                       /* D4..D7 = A27..A30 (1) */
	v &= ~((7u << 0) | (7u << 3) | (7u << 6) | (7u << 9));
	v |= (1u << 0) | (1u << 3) | (1u << 6) | (1u << 9);
	REG(MFP_CTL2) = v;
}

static inline void lcd_cs(int on) {
	REG(GPIO_AOUTEN) |= PIN_CS;
	REG(EXTMEM_CTL) = (REG(EXTMEM_CTL) & 0x1fffffff) | ((on ? 5u : 4u) << 29);
	if (on) REG(GPIO_ADAT) &= ~PIN_CS; else REG(GPIO_ADAT) |= PIN_CS;
}

static inline void lcd_cmd(uint8_t c) {
	REG(EXTMEM_CTL) &= ~1u;
	REG(EXTMEM_DATA) = c;
	delay_us(3);
}

static inline void lcd_dat(uint8_t d) {
	REG(EXTMEM_CTL) |= 1u;
	REG(EXTMEM_DATA) = d;
}

static const uint8_t lcd_init_tab[] = {   /* verbatim from stock DRV_LCD.DRV @0x2a1c */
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

static void lcd_init(void) {
	REG(CLKENCTL) |= (1u << 8) | (1u << 0);
	REG(MRCR) |= (1u << 7);
	REG(LCDCLKCTL) &= ~((1u << 0) | (3u << 1));
	REG(LCD_CLKCTL) = 0;
	REG(EXTMEM_CLKCTL) = 0;
	lcd_mfp();
	REG(GPIO_AOUTEN) |= PIN_BL;
	REG(GPIO_ADAT) |= PIN_BL;
	REG(GPIO_AOUTEN) |= PIN_RST;
	REG(GPIO_ADAT) |= PIN_RST;  delay_ms(10);
	REG(GPIO_ADAT) &= ~PIN_RST; delay_ms(15);
	REG(GPIO_ADAT) |= PIN_RST;  delay_ms(120);
	lcd_cs(1);
	for (unsigned i = 0; lcd_init_tab[i] != 0xff; i++) {
		if (lcd_init_tab[i] == 0xfd) lcd_cmd(lcd_init_tab[++i]);
		else if (lcd_init_tab[i] == 0xfe) delay_ms(lcd_init_tab[++i]);
		else lcd_dat(lcd_init_tab[i]);
	}
	lcd_cs(0);
}

static void lcd_window(unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
	lcd_cmd(0x2a); lcd_dat(0); lcd_dat(x0); lcd_dat(0); lcd_dat(x1);
	lcd_cmd(0x2b); lcd_dat(0); lcd_dat(y0); lcd_dat(0); lcd_dat(y1);
	lcd_cmd(0x2c);
	REG(EXTMEM_CTL) |= 1u;
}

static void fill_rect(int x, int y, int w, int h, uint16_t c) {
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > LCD_W) w = LCD_W - x;
	if (y + h > LCD_H) h = LCD_H - y;
	if (w <= 0 || h <= 0) return;
	lcd_cs(1);
	lcd_window(x, y, x + w - 1, y + h - 1);
	for (int n = w * h; n; n--) {
		REG(EXTMEM_DATA) = c >> 8;
		REG(EXTMEM_DATA) = c & 0xff;
	}
	lcd_cs(0);
}

/* ---------------- tiny 3x5 font: 0-9 A-Z and a few symbols ---------------- */
/* each glyph = 5 rows of 3 bits (bit2 = left) */
static const uint8_t font3x5[][5] = {
	{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},  /* 0-4 */
	{7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},  /* 5-9 */
	{2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},  /* A-E */
	{7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},  /* F-J */
	{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{7,5,5,5,7},  /* K-O */
	{7,5,7,4,4},{7,5,5,7,1},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},  /* P-T */
	{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},  /* U-Y */
	{7,1,2,4,7},{0,0,0,0,0},{0,2,0,2,0},{0,0,7,0,0},{0,0,0,0,2},  /* Z space : - . */
	{1,2,2,2,1},{4,2,2,2,4},                                      /* ( ) */
};

static int glyph_index(char ch) {
	if (ch >= '0' && ch <= '9') return ch - '0';
	if (ch >= 'a' && ch <= 'z') ch -= 32;
	if (ch >= 'A' && ch <= 'Z') return 10 + ch - 'A';
	switch (ch) {
	case ':': return 37; case '-': return 38; case '.': return 39;
	case '(': return 40; case ')': return 41;
	default: return 36;
	}
}

/* draws text with scale s (glyph cell = 4s x 6s), returns end x */
static int draw_text(int x, int y, const char *t, int s, uint16_t fg, uint16_t bg) {
	for (; *t; t++) {
		const uint8_t *g = font3x5[glyph_index(*t)];
		fill_rect(x, y, 4 * s, 6 * s, bg);
		for (int r = 0; r < 5; r++)
			for (int c = 0; c < 3; c++)
				if (g[r] & (4 >> c)) fill_rect(x + c * s, y + r * s, s, s, fg);
		x += 4 * s;
	}
	return x;
}

static void hex2(char *out, unsigned v) {
	static const char hx[] = "0123456789ABCDEF";
	out[0] = hx[(v >> 4) & 15]; out[1] = hx[v & 15]; out[2] = 0;
}

/* ---------------- keys ---------------- */
/* M = GPIO_A1, RIGHT = GPIO_A31, LEFT = GPIO_B21, PLAY = matrix A31(low)->B21,
 * POWER = SYSTEM_CTL_RTCVDD bit31. All active low except POWER. (from stock KEY.DRV) */
#define GPIO_AINEN  0xc0090004
#define GPIO_APUEN  0xc009000c
#define GPIO_APDEN  0xc0090010
#define GPIO_BOUTEN 0xc0090014
#define GPIO_BINEN  0xc0090018
#define GPIO_BDAT   0xc009001c
#define GPIO_BPUEN  0xc0090020
#define GPIO_BPDEN  0xc0090024
#define MFP_CTL3    0xc0090038

enum { KEY_M = 1, KEY_LEFT = 2, KEY_RIGHT = 4, KEY_PLAY = 8, KEY_POWER = 16 };

static void keys_init(void) {
	REG(MFP_CTL3) = (REG(MFP_CTL3) & ~(3u << 13)) | (1u << 13);
	REG(GPIO_AOUTEN) &= 0x7ffffffd;
	REG(GPIO_AINEN) |= 0x80000002;
	REG(GPIO_APDEN) &= 0x7ffffffd;
	REG(GPIO_APUEN) |= 0x80000002;
	REG(GPIO_BOUTEN) &= 0xffdfffff;
	REG(GPIO_BINEN) |= 0x00200000;
	REG(GPIO_BPDEN) &= 0xffdfffff;
	REG(GPIO_BPUEN) |= 0x00200000;
	delay_ms(2);
}

static unsigned keys_raw(void) {
	uint32_t a = REG(GPIO_ADAT), b = REG(GPIO_BDAT);
	unsigned k = 0;
	if (!(a & 0x00000002)) k |= KEY_M;
	if (!(a & 0x80000000)) k |= KEY_RIGHT;
	if (!(b & 0x00200000)) k |= KEY_LEFT;
	if (REG(SYSTEM_CTL_RTCVDD) & 0x80000000u) k |= KEY_POWER;
	if (!(k & (KEY_RIGHT | KEY_LEFT))) {          /* matrix phase */
		REG(GPIO_AINEN) &= 0x7fffffff;
		REG(GPIO_AOUTEN) |= 0x80000000;
		REG(GPIO_ADAT) &= 0x7fffffff;
		delay_us(20);
		if (!(REG(GPIO_BDAT) & 0x00200000)) k |= KEY_PLAY;
		REG(GPIO_AOUTEN) &= 0x7fffffff;
		REG(GPIO_AINEN) |= 0x80000000;
		delay_us(20);
	}
	return k;
}

/* debounced: returns keys newly pressed since last call (call every ~10 ms) */
static unsigned keys_down;                    /* debounced state */
static unsigned keys_pressed(void) {
	static unsigned cand, cnt;
	unsigned stable = keys_down;
	unsigned r = keys_raw(), out = 0;
	if (r != cand) { cand = r; cnt = 0; }
	else if (cnt < 3 && ++cnt == 3) { out = r & ~stable; keys_down = r; }
	return out;
}

/* ---------------- RTC (keeps running on the battery, set by the stock firmware) ---------------- */
#define RTC_DHMS 0xc012000c
#define RTC_YMD  0xc0120010

typedef struct { int h, m, s, year, mon, day; } rtc_t;

static void rtc_read(rtc_t *t) {
	uint32_t a = REG(RTC_DHMS), b = REG(RTC_YMD);
	t->h = (a >> 16) & 0x1f; t->m = (a >> 8) & 0x3f; t->s = a & 0x3f;
	t->year = 2000 + ((b >> 16) & 0x7f); t->mon = (b >> 8) & 0xf; t->day = b & 0x1f;
}

/* ---------------- battery (PMU ADC, SDK thresholds: 0x51 = 3.30 V ... 0x68 = 3.85 V) ---------------- */
#define PMUADC_CTL  0xc0020030
#define BATADC_DATA 0xc0020034

static void bat_init(void) { REG(PMUADC_CTL) |= (1u << 6); }
static unsigned bat_raw(void) { return REG8(BATADC_DATA) & 0x7f; }
static int bat_mv(void) { return 1364 + (int)bat_raw() * 239 / 10; }
static int bat_percent(void) {
	int p = (bat_mv() - 3300) * 100 / (4150 - 3300);
	return p < 0 ? 0 : p > 100 ? 100 : p;
}

/* ---------------- tiny PRNG ---------------- */
static uint32_t rng_state = 0x1234567;
static uint32_t rng(void) {
	rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5;
	return rng_state;
}

/* CP0 Count: runs at half the CPU clock */
#ifdef SIM
uint32_t sim_cycles(void);
#define cycles sim_cycles
#else
static inline uint32_t cycles(void) { uint32_t c; __asm__ volatile("mfc0 %0, $9" : "=r"(c)); return c; }
#endif
