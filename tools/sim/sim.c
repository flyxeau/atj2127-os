/* Host-side preview: renders each screen of payload/os.c to PPM files.
 * build: cc -DSIM -Ipayload tools/sim/sim.c -o build/sim && build/sim build/shots */
#include <stdio.h>
#include <stdint.h>
#include <setjmp.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>

static uint32_t regs[1 << 16];
volatile uint32_t *sim_reg(uint32_t a) {
	if (a == 0xc0090008 || a == 0xc009001c) regs[(a >> 2) & 0xffff] |= 0x80200002; /* keys released */
	if (a == 0xc0020034) regs[(a >> 2) & 0xffff] = 0x6a;                         /* battery ~3.9 V */
	if (a == 0xc012000c) regs[(a >> 2) & 0xffff] = (21u << 16) | (42u << 8) | (time(0) % 60);
	if (a == 0xc0120010) regs[(a >> 2) & 0xffff] = (26u << 16) | (12u << 8) | 20u;
	return &regs[(a >> 2) & 0xffff];
}
uint32_t sim_cycles(void) {
	struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint32_t)(t.tv_sec * 30000000ull + t.tv_nsec / 33);
}

static jmp_buf jb;
static int frames, want;
static const char *dir, *label;

void sim_flush(const uint16_t *fb) {
	if (!label || ++frames < want) return;
	char path[256];
	snprintf(path, sizeof path, "%s/%s.ppm", dir, label);
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6 128 160 255\n");
	for (int i = 0; i < 128 * 160; i++) {
		uint16_t c = fb[i];
		unsigned char px[3] = { (c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3 };
		fwrite(px, 1, 3, f);
	}
	fclose(f);
	longjmp(jb, 1);
}

#include "../../payload/os.c"

#define SHOT(name, n, code) do { label = name; frames = 0; want = n; if (!setjmp(jb)) { code; } } while (0)

int main(int argc, char **argv) {
	dir = argc > 1 ? argv[1] : ".";
	label = 0;
	keys_init(); bat_init(); calibrate(); rtc_ok = 1;
	last_input = now_ms();
	SHOT("00_splash", 11, entry_main());
	for (int i = 0; i < NAPPS; i++) {
		char *n = malloc(32); sprintf(n, "01_home_%02d", i);
		SHOT(n, 1, { draw_home(i, 0, 255); fb_flush(); });
	}
	SHOT("02_slide", 3, slide(0, 1));
	for (int i = 0; i < NAPPS - 1; i++) {
		char *n = malloc(32); sprintf(n, "03_app_%02d", i);
		SHOT(n, i == 7 || i == 0 ? 20 : 1, apps[i].run());
	}
	theme = 2; SHOT("04_theme_aurore", 1, { draw_home(3, 0, 255); fb_flush(); });
	theme = 1; SHOT("04_theme_ocean", 1, apps[11].run());
	theme = 0;
	SHOT("05_over", 1, game_over("Perdu !", 12, &best_snake));
	for (int i = 0; i < 16; i++) bd[i] = (i * 7) % 12; score2048 = 2048;
	SHOT("06_2048full", 1, draw2048(-1, 0));
	return 0;
}
