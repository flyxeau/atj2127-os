/* Key probe 2: GPIO configured like the stock KEY.DRV (A31, A1, B21 inputs, B21 pull-up).
 * Shows GPIO_ADAT / GPIO_BDAT live, returns which bits ever changed, plus min/max of
 * the PMU ADC registers 0x30..0x4c. Only input-enable / pull bits are touched. RAM only. */
#include "hw.h"

#define GPIO_AINEN  0xc0090004
#define GPIO_APUEN  0xc009000c
#define GPIO_APDEN  0xc0090010
#define GPIO_BOUTEN 0xc0090014
#define GPIO_BINEN  0xc0090018
#define GPIO_BDAT   0xc009001c
#define GPIO_BPUEN  0xc0090020
#define GPIO_BPDEN  0xc0090024

static uint32_t res[4 + 8 * 2 + 2];   /* A and/or, B and/or, pmu min[8], pmu max[8], power, n */
static struct { void *addr; unsigned size; } ret;

static void hex8(char *o, uint32_t v) {
	hex2(o, v >> 24); hex2(o + 2, v >> 16); hex2(o + 4, v >> 8); hex2(o + 6, v);
}

void *entry_main(void) {
	char buf[9];
	const uint16_t bg = RGB(0, 30, 0);

	wd();
	lcd_init();
	keys_init();

	/* same pin setup as the stock key driver */
	REG(GPIO_AOUTEN) &= 0x7ffffffd;
	REG(GPIO_AINEN) |= 0x80000002;
	REG(GPIO_APDEN) &= 0x7fffffff;
	REG(GPIO_APUEN) |= 0x80000000;
	REG(GPIO_BOUTEN) &= 0xffdfffff;
	REG(GPIO_BINEN) |= 0x00200000;
	REG(GPIO_BPDEN) &= 0xffdfffff;
	REG(GPIO_BPUEN) |= 0x00200000;
	delay_ms(5);

	fill_rect(0, 0, LCD_W, LCD_H, bg);
	draw_text(4, 4, "KEYS 2", 3, RGB(255, 255, 255), bg);
	draw_text(4, 34, "A", 2, RGB(180, 180, 180), bg);
	draw_text(4, 64, "B", 2, RGB(180, 180, 180), bg);
	draw_text(4, 94, "PWR", 2, RGB(180, 180, 180), bg);

	uint32_t a0 = REG(GPIO_ADAT), b0 = REG(GPIO_BDAT);
	res[0] = res[1] = a0;
	res[2] = res[3] = b0;
	for (int i = 0; i < 8; i++) { res[4 + i] = 0xffffffff; res[12 + i] = 0; }
	res[20] = res[21] = 0;

	uint32_t la = ~a0, lb = ~b0; int lp = -1;
	for (unsigned t = 0; t < 4000; t++) {      /* ~60 s */
		uint32_t a = REG(GPIO_ADAT), b = REG(GPIO_BDAT);
		int p = key_power();
		res[0] &= a; res[1] |= a; res[2] &= b; res[3] |= b;
		for (int i = 0; i < 8; i++) {
			uint32_t v = REG(PMUADC_CTL + 4 * i);
			if (v < res[4 + i]) res[4 + i] = v;
			if (v > res[12 + i]) res[12 + i] = v;
		}
		if (p) res[20]++;
		res[21]++;
		if (a != la) {
			hex8(buf, a); draw_text(24, 34, buf, 2, (a ^ a0) ? RGB(255, 80, 80) : RGB(255, 255, 0), bg);
			la = a;
		}
		if (b != lb) {
			hex8(buf, b); draw_text(24, 64, buf, 2, (b ^ b0) ? RGB(255, 80, 80) : RGB(255, 255, 0), bg);
			lb = b;
		}
		if (p != lp) {
			fill_rect(60, 90, 40, 20, p ? RGB(255, 40, 40) : RGB(40, 40, 40));
			lp = p;
		}
		delay_ms(10);
	}
	draw_text(4, 130, "FIN", 3, RGB(0, 255, 0), bg);

	ret.addr = res;
	ret.size = sizeof(res);
	return &ret;
}
