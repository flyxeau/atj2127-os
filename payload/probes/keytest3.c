/* Key probe 3: pins set up like the stock KEY.DRV (A1 + A31 inputs with pull-up,
 * B21 GPIO input with pull-up), 4 live indicators, logs every state change. RAM only. */
#include "hw.h"

#define GPIO_AINEN  0xc0090004
#define GPIO_APUEN  0xc009000c
#define GPIO_APDEN  0xc0090010
#define GPIO_BOUTEN 0xc0090014
#define GPIO_BINEN  0xc0090018
#define GPIO_BDAT   0xc009001c
#define GPIO_BPUEN  0xc0090020
#define GPIO_BPDEN  0xc0090024
#define MFP_CTL3    0xc0090038

#define MAXLOG 120
static uint32_t res[2 + MAXLOG];   /* [0]=count, [1]=initial state, then (t<<8 | state) */
static struct { void *addr; unsigned size; } ret;

/* bit0 A1 (M), bit1 A31 (>), bit2 B21, bit3 power, bit4 matrix B21 while A31 driven low */
static unsigned state(void) {
	uint32_t a = REG(GPIO_ADAT), b = REG(GPIO_BDAT);
	unsigned s = ((a >> 1) & 1) | (((a >> 31) & 1) << 1) | (((b >> 21) & 1) << 2) | (key_power() << 3);
	/* matrix phase, same sequence as the stock key driver */
	REG(GPIO_AINEN) &= 0x7fffffff;
	REG(GPIO_AOUTEN) |= 0x80000000;
	REG(GPIO_ADAT) &= 0x7fffffff;
	delay_us(20);
	s |= ((REG(GPIO_BDAT) >> 21) & 1) << 4;
	REG(GPIO_AOUTEN) &= 0x7fffffff;
	REG(GPIO_AINEN) |= 0x80000000;
	delay_us(20);
	return s;
}

static const char *names[5] = { "A1", "A31", "B21", "PWR", "MTX" };

static void draw_state(unsigned s, unsigned s0) {
	for (int i = 0; i < 5; i++) {
		int changed = ((s ^ s0) >> i) & 1;
		uint16_t c = changed ? RGB(255, 40, 40) : RGB(50, 50, 50);
		fill_rect(70, 30 + i * 24, 50, 18, c);
	}
}

void *entry_main(void) {
	const uint16_t bg = RGB(30, 0, 30);
	wd();
	lcd_init();

	REG(MFP_CTL3) = (REG(MFP_CTL3) & ~(3u << 13)) | (1u << 13);  /* B21 -> GPIO (value 1, as stock) */
	REG(GPIO_AOUTEN) &= 0x7ffffffd;
	REG(GPIO_AINEN) |= 0x80000002;
	REG(GPIO_APDEN) &= 0x7ffffffd;
	REG(GPIO_APUEN) |= 0x80000002;
	REG(GPIO_BOUTEN) &= 0xffdfffff;
	REG(GPIO_BINEN) |= 0x00200000;
	REG(GPIO_BPDEN) &= 0xffdfffff;
	REG(GPIO_BPUEN) |= 0x00200000;
	delay_ms(5);

	fill_rect(0, 0, LCD_W, LCD_H, bg);
	draw_text(4, 4, "KEYS 4", 3, RGB(255, 255, 255), bg);
	for (int i = 0; i < 5; i++) draw_text(4, 30 + i * 24, names[i], 3, RGB(200, 200, 200), bg);

	unsigned s0 = state(), last = s0;
	res[0] = 0; res[1] = s0;
	draw_state(s0, s0);
	for (unsigned t = 0; t < 4000; t++) {      /* ~60 s */
		unsigned s = state();
		if (s != last) {
			if (res[0] < MAXLOG) res[2 + res[0]++] = (t << 8) | s;
			draw_state(s, s0);
			last = s;
		}
		delay_ms(10);
	}
	draw_text(4, 148, "FIN", 2, RGB(0, 255, 0), bg);

	ret.addr = res;
	ret.size = sizeof(res);
	return &ret;
}
