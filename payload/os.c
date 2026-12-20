/* Mini OS v0 — first interactive program for the ATJ2127 player, runs from RAM.
 * LEFT/RIGHT move, PLAY selects, M goes back. "QUITTER" (or 3 min idle) returns to the host.
 */
#include "hw.h"

#define BG      RGB(10, 10, 30)
#define FG      RGB(230, 230, 230)
#define ACCENT  RGB(255, 170, 0)
#define DIM     RGB(90, 90, 120)

static struct { void *addr; unsigned size; } ret;
static char result[32] = "OS FIN";

static void clear(uint16_t c) { fill_rect(0, 0, LCD_W, LCD_H, c); }

static void title(const char *t) {
	fill_rect(0, 0, LCD_W, 20, ACCENT);
	draw_text(4, 4, t, 2, RGB(0, 0, 0), ACCENT);
}

/* waits for a key press (polling every ~10 ms); returns 0 on idle timeout */
static unsigned idle_ticks;
static unsigned wait_key(void) {
	for (;;) {
		unsigned k = keys_pressed();
		if (k) { idle_ticks = 0; return k; }
		delay_ms(10);
		if (++idle_ticks > 12000) return 0;   /* ~3 min */
	}
}

/* ---------- apps ---------- */

static void app_colors(void) {
	static const uint16_t pal[] = {
		RGB(255,0,0), RGB(0,255,0), RGB(0,0,255), RGB(255,255,0),
		RGB(255,0,255), RGB(0,255,255), RGB(255,255,255), RGB(0,0,0),
	};
	static const char *names[] = { "ROUGE", "VERT", "BLEU", "JAUNE", "MAGENTA", "CYAN", "BLANC", "NOIR" };
	int i = 0;
	for (;;) {
		clear(pal[i]);
		uint16_t fg = (i == 6 || i == 3 || i == 5 || i == 1) ? RGB(0,0,0) : RGB(255,255,255);
		draw_text(8, 70, names[i], 3, fg, pal[i]);
		unsigned k = wait_key();
		if (!k || (k & KEY_M)) return;
		if (k & KEY_RIGHT) i = (i + 1) & 7;
		if (k & KEY_LEFT) i = (i + 7) & 7;
	}
}

static void app_keys(void) {
	static const char *kn[5] = { "M", "GAUCHE", "DROITE", "PLAY", "POWER" };
	unsigned cnt[5] = {0};
	clear(BG);
	title("TOUCHES");
	draw_text(4, 140, "M LONG: RETOUR", 1, DIM, BG);
	unsigned mhold = 0;
	for (unsigned t = 0; ; t++) {
		unsigned k = keys_pressed();
		unsigned raw = keys_raw();
		for (int i = 0; i < 5; i++) {
			if (k & (1u << i)) cnt[i]++;
			int on = (raw >> i) & 1;
			fill_rect(4, 28 + i * 22, 14, 14, on ? RGB(0,255,80) : DIM);
			draw_text(24, 28 + i * 22, kn[i], 2, FG, BG);
			char b[3]; hex2(b, cnt[i]);
			draw_text(100, 28 + i * 22, b, 2, ACCENT, BG);
		}
		if (raw & KEY_M) { if (++mhold > 60) return; } else mhold = 0;   /* hold M ~1 s */
		delay_ms(10);
		if (t > 12000) return;
	}
}

static void app_info(void) {
	clear(BG);
	title("INFO");
	static const char *lines[] = {
		"PUCE  ATJ2127", "CPU   MIPS32", "ECRAN 128X160", "CTRL  ST7735S",
		"NAND  INTEL 8G", "OS    V0 (RAM)", "", "M = RETOUR",
	};
	for (int i = 0; i < 8; i++) draw_text(4, 28 + i * 15, lines[i], 2, i == 7 ? DIM : FG, BG);
	while (wait_key() & ~KEY_M) {}
}

static int quit;
static void app_quit(void) { quit = 1; }

/* ---------- menu ---------- */

static const struct { const char *name; void (*fn)(void); } apps[] = {
	{ "COULEURS", app_colors },
	{ "TOUCHES",  app_keys },
	{ "INFO",     app_info },
	{ "QUITTER",  app_quit },
};
#define NAPPS (sizeof(apps) / sizeof(apps[0]))

static void draw_menu(int sel) {
	clear(BG);
	title("MON OS");
	for (unsigned i = 0; i < NAPPS; i++) {
		int y = 32 + i * 26;
		if ((int)i == sel) {
			fill_rect(2, y - 4, LCD_W - 4, 22, ACCENT);
			draw_text(10, y, apps[i].name, 2, RGB(0,0,0), ACCENT);
		} else {
			draw_text(10, y, apps[i].name, 2, FG, BG);
		}
	}
	draw_text(2, 148, "G-D CHOIX   PLAY OK", 1, DIM, BG);
}

void *entry_main(void) {
	wd();
	lcd_init();
	keys_init();

	/* splash */
	clear(RGB(0, 0, 0));
	draw_text(16, 60, "MON OS", 4, ACCENT, RGB(0, 0, 0));
	draw_text(40, 90, "V0", 3, FG, RGB(0, 0, 0));
	delay_ms(800);

	int sel = 0;
	draw_menu(sel);
	while (!quit) {
		unsigned k = wait_key();
		if (!k) break;
		if (k & KEY_RIGHT) { sel = (sel + 1) % NAPPS; draw_menu(sel); }
		else if (k & KEY_LEFT) { sel = (sel + NAPPS - 1) % NAPPS; draw_menu(sel); }
		else if (k & KEY_PLAY) {
			apps[sel].fn();
			if (!quit) draw_menu(sel);
		}
	}
	clear(RGB(0, 0, 0));
	draw_text(20, 70, "AU REVOIR", 2, FG, RGB(0, 0, 0));

	ret.addr = result;
	ret.size = sizeof(result);
	return &ret;
}
