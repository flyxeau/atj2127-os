/* Key probe: shows the raw LRADC1 value and the Power/Play bit live for ~25 s,
 * returns a histogram (64 ADC buckets + power count) to the host. RAM only. */
#include "hw.h"

static uint32_t hist[66];
static struct { void *addr; unsigned size; } ret;

void *entry_main(void) {
	char buf[3];
	unsigned last = 0xffff;
	int lastp = -1;

	wd();
	lcd_init();
	keys_init();
	fill_rect(0, 0, LCD_W, LCD_H, RGB(0, 0, 40));
	draw_text(6, 6, "KEY TEST", 3, RGB(255, 255, 255), RGB(0, 0, 40));
	draw_text(6, 40, "ADC", 2, RGB(180, 180, 180), RGB(0, 0, 40));
	draw_text(6, 100, "POWER", 2, RGB(180, 180, 180), RGB(0, 0, 40));

	for (unsigned i = 0; i < 66; i++) hist[i] = 0;

	for (unsigned t = 0; t < 6000; t++) {          /* ~60 s at ~10 ms per loop */
		unsigned a = key_adc();
		int p = key_power();
		hist[a]++;
		if (p) hist[64]++;
		hist[65]++;
		if (a != last) {
			hex2(buf, a);
			draw_text(60, 36, buf, 4, RGB(255, 255, 0), RGB(0, 0, 40));
			fill_rect(6, 70, 116, 10, RGB(0, 0, 40));
			fill_rect(6, 70, a * 116 / 63, 10, RGB(0, 200, 255));
			last = a;
		}
		if (p != lastp) {
			fill_rect(80, 96, 40, 24, p ? RGB(255, 40, 40) : RGB(40, 40, 40));
			lastp = p;
		}
		delay_ms(10);
	}
	draw_text(6, 135, "FIN", 3, RGB(0, 255, 0), RGB(0, 0, 40));

	ret.addr = hist;
	ret.size = sizeof(hist);
	return &ret;
}
