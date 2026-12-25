/* GB Print Saver - pretends to be a Game Boy Printer on the link cable
 * and stores every print in the flash cart's save RAM (.sav). */
#include <stdint.h>
#include "font.h"

#define R(a) (*(volatile uint8_t *)(a))
#define rP1 R(0xFF00)
#define rSB R(0xFF01)
#define rSC R(0xFF02)
#define rIF R(0xFF0F)
#define rLCDC R(0xFF40)
#define rSTAT R(0xFF41)
#define rSCY R(0xFF42)
#define rSCX R(0xFF43)
#define rLY R(0xFF44)
#define rBGP R(0xFF47)
#define rIE R(0xFFFF)
#define VRAM ((volatile uint8_t *)0x8000)
#define MAP ((volatile uint8_t *)0x9800)
#define SRAM ((volatile uint8_t *)0xA000)

#define IMG 5760u     /* 20 x 18 tiles, 16 bytes each */
#define DATA_OFS 512u /* the directory comes before it */
#define MAX_SLOTS 22

/* ---------- Printer protocol (runs in the interrupt) ---------- */
enum { S_M1, S_M2, S_CMD, S_COMP, S_L0, S_L1, S_DATA, S_C0, S_C1, S_ACK, S_STAT };
#define ST_CHECKSUM 0x01
#define ST_FULL     0x04
#define ST_DATA     0x08
#define ST_OTHER    0x40

volatile uint8_t rx, next_reply;
volatile uint8_t status, idle, print_req, crc_err;
static uint8_t state, cmd, comp, printed, run, run_rep, npar;
static uint16_t len, left, sum, rsum, pos;
volatile uint16_t commit;
static uint8_t par[4];
volatile uint8_t slots, count;
static uint8_t buf[IMG];

static void put(uint8_t b) {
    if (pos < IMG) { buf[pos] = b; pos++; }
}

/* RLE run: must take much less time than one byte on the cable */
uint8_t *fill_p; uint8_t fill_v, fill_n;
void fill_asm(void); /* crt0.s */
static void fill(uint8_t b) {
    if (pos + run > IMG) return;
    fill_p = buf + pos; fill_v = b; fill_n = run;
    pos += run;
    fill_asm();
}

static void finish(void) { /* packet complete: run the command, set the status reply */
    if (sum != rsum) {
        pos = commit;
        crc_err = 1;
        next_reply = status | ST_CHECKSUM;
        return;
    }
    switch (cmd) {
    case 0x01: /* INIT */
        pos = 0; commit = 0; printed = 0; crc_err = 0;
        status = count >= slots ? ST_OTHER : 0;
        break;
    case 0x04: /* DATA */
        commit = pos;
        if (len) status |= ST_DATA;
        break;
    case 0x02: /* PRINT */
        next_reply = status;
        printed = 1;
        if (commit && par[0]) { status = 0x06; print_req = 1; }
        else status = ST_FULL;
        return;
    case 0x08: /* BREAK */
        pos = 0; commit = 0; status = 0;
        break;
    }
    next_reply = status;
}

void on_byte(void) {
    uint8_t b = rx;
    idle = 0;
    switch (state) {
    case S_DATA:
        sum += b;
        if (cmd == 0x04) {
            if (!comp) put(b);
            else if (!run) {
                if (b & 0x80) { run = (b & 0x7F) + 2; run_rep = 1; }
                else { run = b + 1; run_rep = 0; }
            } else if (run_rep) { fill(b); run = 0; }
            else { put(b); run--; }
        } else if (npar < 4) par[npar++] = b;
        if (!--left) state = S_C0;
        return;
    case S_M1: if (b == 0x88) state = S_M2; return;
    case S_M2: state = b == 0x33 ? S_CMD : (b == 0x88 ? S_M2 : S_M1); return;
    case S_CMD:
        cmd = b; sum = b; npar = 0; run = 0;
        if (b == 0x04 && printed) { pos = 0; commit = 0; printed = 0; status = count >= slots ? ST_OTHER : 0; }
        state = S_COMP; return;
    case S_COMP: comp = b; sum += b; state = S_L0; return;
    case S_L0: len = b; sum += b; state = S_L1; return;
    case S_L1:
        len |= (uint16_t)b << 8; sum += b; left = len;
        state = len ? S_DATA : S_C0; return;
    case S_C0: rsum = b; next_reply = 0x81; state = S_C1; return;
    case S_C1: rsum |= (uint16_t)b << 8; state = S_ACK; finish(); return;
    case S_ACK: next_reply = 0; state = S_STAT; return;
    default: state = S_M1; return;
    }
}

static void link_reset(void) {
    next_reply = 0; state = S_M1; pos = commit;
    rSB = 0; rSC = 0x80;
}

/* ---------- Save RAM ---------- */
static void ram_on(uint8_t bank) { R(0x0000) = 0x0A; R(0x4000) = bank; }
static void ram_off(void) { R(0x4000) = 0; R(0x0000) = 0; }

/* Directory entry n at 0x20 + n*16: A5, len, margins, palette, exposure, seq, checksum */
static volatile uint8_t *entry(uint8_t n) { return SRAM + 0x20 + ((uint16_t)n << 4); }

static uint8_t s_bank; static uint16_t s_ofs;
static void slot_seek(uint8_t n) {
    s_bank = 0; s_ofs = DATA_OFS;
    while (n--) {
        s_ofs += IMG;
        while (s_ofs >= 0x2000) { s_ofs -= 0x2000; s_bank++; }
    }
    ram_on(s_bank);
}
static volatile uint8_t *slot_next(void) {
    volatile uint8_t *p = SRAM + s_ofs;
    if (++s_ofs == 0x2000) { s_ofs = 0; s_bank++; }
    return p;
}

static void wr_header(void) {
    ram_on(0);
    SRAM[0] = 'G'; SRAM[1] = 'B'; SRAM[2] = 'P'; SRAM[3] = 'S';
    SRAM[4] = 1; SRAM[5] = count; SRAM[6] = slots;
    ram_off();
}

/* How many banks does the cart really have? (detects mirrored banks, non-destructive) */
static void ram_detect(void) {
    uint8_t a, b, n;
    volatile uint8_t *p = SRAM + 0x1FFF;
    slots = 0;
    ram_on(0);
    a = *p; *p = 0x5A; b = *p; *p = 0xA5;
    if (b != 0x5A || *p != 0xA5) { *p = a; ram_off(); return; }
    for (n = 1; n < 16; n <<= 1) {
        ram_on(0); *p = 0xA5;
        ram_on(n); b = *p; *p = 0x5A;
        if (*p != 0x5A) break;
        ram_on(0);
        if (*p != 0xA5) break;
        ram_on(n); *p = b;
    }
    ram_on(0); *p = a; ram_off();
    slots = n >= 16 ? 22 : n >= 8 ? 11 : n >= 4 ? 5 : 1;
}

static void load_dir(void) {
    count = 0;
    if (!slots) return;
    ram_on(0);
    if (SRAM[0] == 'G' && SRAM[1] == 'B' && SRAM[2] == 'P' && SRAM[3] == 'S' && SRAM[4] == 1) {
        while (count < slots && *entry(count) == 0xA5) count++;
        ram_off();
    } else {
        uint8_t i;
        for (i = 0; i < MAX_SLOTS; i++) *entry(i) = 0;
        wr_header();
    }
}

static uint8_t save_print(void) {
    uint16_t i, n = commit, cs = 0;
    volatile uint8_t *e;
    if (count >= slots) return 0;
    slot_seek(count);
    for (i = 0; i < n; i++) {
        uint8_t v = buf[i];
        *slot_next() = v;
        if (!s_ofs) ram_on(s_bank);
    }
    slot_seek(count); /* read back and compare */
    for (i = 0; i < n; i++) {
        uint8_t v = *slot_next();
        if (v != buf[i]) { ram_off(); return 0; }
        cs += v;
        if (!s_ofs) ram_on(s_bank);
    }
    ram_on(0);
    e = entry(count);
    e[1] = (uint8_t)n; e[2] = n >> 8; e[3] = par[1]; e[4] = par[2]; e[5] = par[3];
    e[6] = count; e[7] = 0; e[8] = (uint8_t)cs; e[9] = cs >> 8;
    if (count + 1 < slots) *entry(count + 1) = 0;
    e[0] = 0xA5; /* mark as valid only at the very end */
    count++;
    wr_header();
    return 1;
}

/* ---------- Display ---------- */
static void frame(void) {
    while (rLY == 144);
    while (rLY != 144);
    if (idle < 255) idle++;
    if (idle == 12) link_reset(); /* ~200 ms of silence: resynchronise */
}
static void lcd_off(void) { while (rLY != 145); rLCDC = 0; }

static void vput(volatile uint8_t *p, uint8_t v) { /* no DI: an interrupt may get in between */
    do {
        while (rSTAT & 2);
        *p = v;
        while (rSTAT & 2);
    } while (*p != v);
}
static void text(uint8_t x, uint8_t y, const char *s) {
    volatile uint8_t *p = MAP + ((uint16_t)y << 5) + x;
    while (*s) { vput(p, *s - 32); p++; s++; }
}
static void num(uint8_t x, uint8_t y, uint8_t n) {
    char t[3];
    t[0] = '0' + n / 10; t[1] = '0' + n % 10; t[2] = 0;
    text(x, y, t);
}
static void msg(const char *s) { text(1, 7, "                  "); text(1, 7, s); }

static void show_count(void) {
    text(1, 4, "IMAGES:   /");
    num(9, 4, count); num(12, 4, slots);
}

static void screen_main(void) {
    uint16_t i;
    lcd_off();
    for (i = 0; i < sizeof(font); i++) { VRAM[i << 1] = font[i]; VRAM[(i << 1) + 1] = font[i]; }
    for (i = 0; i < 1024; i++) MAP[i] = 0;
    rSCX = 0; rSCY = 0; rBGP = 0xE4;
    text(3, 1, "GB PRINT SAVER");
    show_count();
    text(1, 11, "A: VIEW IMAGES");
    text(1, 13, "SELECT+START:");
    text(1, 14, "ERASE ALL");
    rLCDC = 0x91;
}

static uint8_t keys(void) { /* Bit 0-3: A B Select Start, 4-7: R L U D */
    uint8_t a, b;
    rP1 = 0x20; a = rP1; a = rP1; a = rP1;
    rP1 = 0x10; b = rP1; b = rP1; b = rP1; b = rP1; b = rP1;
    rP1 = 0x30;
    return (~b & 0x0F) | (~a << 4);
}
static uint8_t old_keys;
static uint8_t pressed(void) {
    uint8_t k = keys(), p = k & ~old_keys;
    old_keys = k;
    return p;
}

static void view(uint8_t n) {
    uint16_t i, l; uint8_t x, y, pal, t;
    volatile uint8_t *e, *m;
    lcd_off();
    ram_on(0);
    e = entry(n); l = e[1] | ((uint16_t)e[2] << 8); pal = e[4];
    slot_seek(n);
    for (i = 0; i < IMG; i++) {
        if (i < l) { VRAM[i] = *slot_next(); if (!s_ofs) ram_on(s_bank); }
        else VRAM[i] = 0;
    }
    ram_off();
    t = 0;
    for (y = 0; y < 18; y++) {
        m = MAP + ((uint16_t)y << 5);
        for (x = 0; x < 20; x++) *m++ = t++;
    }
    rBGP = pal ? pal : 0xE4;
    rLCDC = 0x91;
}

static void viewer(void) {
    uint8_t n = count - 1, k;
    view(n);
    for (;;) {
        /* 360 tiles do not fit one addressing mode: switch mid-screen */
        while (rLY != 71);
        while (!(rLY == 72));
        rLCDC = 0x81;
        frame();
        rLCDC = 0x91;
        if (print_req) break;
        k = pressed();
        if (k & 0x02) break;
        if ((k & 0x10) && n + 1 < count) view(++n);
        if ((k & 0x20) && n) view(--n);
    }
    screen_main();
}

static void ready(void) {
    msg(!slots ? "NO SAVE RAM!" : count >= slots ? "MEMORY FULL!" : "READY");
}

static void ask_erase(void) {
    uint8_t k;
    msg("ERASE? A=YES B=NO");
    for (;;) {
        frame();
        if (print_req) return;
        k = pressed();
        if (k & 0x02) break;
        if (k & 0x01) {
            uint8_t i;
            ram_on(0);
            for (i = 0; i < MAX_SLOTS; i++) *entry(i) = 0;
            count = 0;
            wr_header();
            show_count();
            break;
        }
    }
    ready();
}

void main(void) {
    uint8_t k, shown = 0, wait;
    ram_detect();
    load_dir();
    screen_main();
    link_reset();
    rIF = 0; rIE = 0x08;
    __asm__("ei");
    ready();
    for (;;) {
        frame();
        if (print_req) {
            msg("SAVING...");
            k = save_print();
            show_count();
            for (wait = 0; wait < 60; wait++) frame(); /* the "printer" keeps printing for a moment */
            print_req = 0;
            if (status == 0x06) status = k ? ST_FULL : ST_OTHER;
            if (k) msg(count >= slots ? "SAVED - NOW FULL" : "SAVED!");
            else if (count >= slots) msg("MEMORY FULL!");
            else msg("WRITE ERROR!");
            shown = 0;
            continue;
        }
        if (crc_err) { crc_err = 0; msg("TRANSFER ERROR"); }
        k = commit / 640;
        if (!printed && k != shown) {
            if (k) { msg("RECEIVED   /09"); num(10, 7, k); }
            shown = k;
        }
        if (idle > 30) { /* only while no transfer is running */
            k = pressed();
            if ((k & 0x01) && count) { viewer(); if (!print_req) ready(); }
            else if ((old_keys & 0x0C) == 0x0C && slots) ask_erase();
        }
    }
}
