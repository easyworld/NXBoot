#include "hwtest.h"
#include "ui_menu.h"

#define RAM_STAGE_ADDR      0xC0000000u
#define RAM_ENTRY_ADDR      0x40010000u
#define CHAIN_RELOC_ADDR    0x4003FF00u
#define RAM_MAX_PAYLOAD_SIZE (CHAIN_RELOC_ADDR - RAM_ENTRY_ADDR)

extern const u8 chain_reloc_start[];
extern const u8 chain_reloc_end[];

typedef void (*chain_reloc_fn_t)(u32 src, u32 dst, u32 size, u32 entry);

/* ui_menu uses the same logical landscape canvas as gfx/gfx.c: 1280x720
 * rotated 90 degrees into the Switch's physical 720x1280 framebuffer.
 * Hekate's public gfx_line() is pitch-linear and therefore cannot be used
 * here directly. The launcher is intentionally physical-key-only. */
static void _ui_pixel(int x, int y, u32 color)
{
    if ((u32)x >= 1280u || (u32)y >= 720u)
        return;
    gfx_ctxt.fb[(u32)y + (1279u - (u32)x) * 720u] = color;
}

static void _fill_rect(int x, int y, int w, int h, u32 color)
{
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            _ui_pixel(xx, yy, color);
}

static void _title(const char *caption)
{
    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_HEADER, 1, COL_BG);
    gfx_con_setpos(UI_TITLE_X, UI_HEADER_Y);
    gfx_printf("[hwtest]");
    gfx_con_setcol(COL_DEFAULT, 1, COL_BG);
    gfx_con_setpos(UI_TITLE_X, UI_CAPTION_Y);
    gfx_printf("%s", caption);
}

static void _footer(const char *action)
{
    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_DEFAULT, 1, COL_BG);
    gfx_con_setpos(UI_TITLE_X, UI_FOOTER_Y);
    gfx_printf("VOL-: Up   VOL+: Down   PWR: %s", action);
}

static void _menu_row(int x, int y, int w, int h, bool selected, const char *text)
{
    _fill_rect(x, y, w, h, selected ? COL_DEFAULT : COL_BG);
    gfx_con_setcol(selected ? COL_BG : COL_DEFAULT, 1,
                   selected ? COL_DEFAULT : COL_BG);
    gfx_con.fntsz = 16;
    gfx_con_setpos(x + 16, y + 8);
    gfx_printf("%s", text);
}

static void _draw_launcher(int selected)
{
    static const char *items[] = {
        "Hardware test",
        "RAM test",
        "Custom test",
        "Power off",
    };
    static const char *help[] = {
        "Run the complete hardware diagnostic sweep.",
        "Run memory training and the RAM-content test.",
        "Choose which diagnostic groups should run.",
        "Shut down the console cleanly.",
    };

    gfx_clear_grey(0x1B);
    _title("Switch RCM hardware diagnostics");

    for (int i = 0; i < 4; i++)
        _menu_row(UI_MAIN_ROW_X, UI_MAIN_ROW_Y + i * UI_MAIN_ROW_STEP,
                  UI_MAIN_ROW_W, UI_MAIN_ROW_H, i == selected, items[i]);

    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_INFO, 1, COL_BG);
    gfx_con_setpos(UI_TITLE_X, UI_MAIN_HELP_Y);
    gfx_printf("%s", help[selected]);
    _footer("Select option");
}

struct custom_item {
    const char *name;
    u32 bit;
};

static const struct custom_item _custom_items[] = {
    { "Identity / fuses",       PROBE_G_IDENTITY },
    { "Power / thermal",       PROBE_G_POWER },
    { "Memory / clocks",       PROBE_G_MEMORY },
    { "Storage / gamecard",    PROBE_G_STORAGE },
    { "Wireless",              PROBE_G_WIRELESS },
    { "Audio hardware",        PROBE_G_AUDIO },
    { "Sound output",          PROBE_G_SOUND },
    { "Display",               PROBE_G_DISPLAY },
    { "Touch / inputs",        PROBE_G_INPUTS },
    { "Raw state",             PROBE_G_RAW },
};
#define CUSTOM_N ((int)(sizeof(_custom_items) / sizeof(_custom_items[0])))

static void _draw_custom_row(int idx, int selected, u32 mask)
{
    char label[64];
    bool on = (mask & _custom_items[idx].bit) != 0;
    s_printf(label, "[%c] %s", on ? 'x' : ' ', _custom_items[idx].name);
    _menu_row(UI_CUSTOM_ROW_X, UI_CUSTOM_ROW_Y + idx * UI_CUSTOM_ROW_STEP,
              UI_CUSTOM_ROW_W, UI_CUSTOM_ROW_H, idx == selected, label);
}

static void _draw_custom(int selected, u32 mask)
{
    gfx_clear_grey(0x1B);
    _title("Custom hardware test");

    for (int i = 0; i < CUSTOM_N; i++)
        _draw_custom_row(i, selected, mask);

    _menu_row(UI_CUSTOM_ROW_X, UI_CUSTOM_ROW_Y + CUSTOM_N * UI_CUSTOM_ROW_STEP + 12,
              UI_CUSTOM_ROW_W, UI_CUSTOM_ROW_H, selected == CUSTOM_N,
              "Run selected tests");
    _menu_row(UI_CUSTOM_ROW_X, UI_CUSTOM_ROW_Y + (CUSTOM_N + 1) * UI_CUSTOM_ROW_STEP + 12,
              UI_CUSTOM_ROW_W, UI_CUSTOM_ROW_H, selected == CUSTOM_N + 1, "Back");

    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_INFO, 1, COL_BG);
    gfx_con_setpos(UI_CUSTOM_SIDE_X, 128);
    gfx_printf("POWER toggles");
    gfx_con_setpos(UI_CUSTOM_SIDE_X, 152);
    gfx_printf("selected group");
    _footer("Toggle / select");
}

static int _custom_menu(u32 *mask)
{
    int selected = 0;
    _draw_custom(selected, *mask);

    for (;;) {
        u8 btn = btn_read();
        int activated = -1;

        /* VOL+ moves forward (down the list), as it turns the page in the
         * pager; VOL- goes back. */
        if (btn & BTN_VOL_DOWN) {
            selected = (selected + CUSTOM_N + 1) % (CUSTOM_N + 2);
        } else if (btn & BTN_VOL_UP) {
            selected = (selected + 1) % (CUSTOM_N + 2);
        } else if (btn & BTN_POWER) {
            activated = selected;
        }

        if (activated >= 0) {
            if (activated < CUSTOM_N) {
                u32 bit = _custom_items[activated].bit;
                *mask ^= bit;
                if (bit == PROBE_G_AUDIO && !(*mask & PROBE_G_AUDIO))
                    *mask &= ~PROBE_G_SOUND;
                if (bit == PROBE_G_SOUND && (*mask & PROBE_G_SOUND))
                    *mask |= PROBE_G_AUDIO;
            } else if (activated == CUSTOM_N) {
                if (*mask)
                    return 1;
            } else {
                return 0;
            }
        }

        if (btn || activated >= 0) {
            _draw_custom(selected, *mask);
            if (btn)
                while (btn_read() == btn)
                    msleep(15);
        } else {
            msleep(15);
        }
    }
}

void ui_launcher(ui_selection_t *selection)
{
    int selected = 0;
    u32 custom_mask = PROBE_G_ALL;

    for (;;) {
        _draw_launcher(selected);

        for (;;) {
            u8 btn = btn_read();
            int activated = -1;

            if (btn & BTN_VOL_DOWN) {           /* VOL+ forward, as above */
                selected = (selected + 3) % 4;
            } else if (btn & BTN_VOL_UP) {
                selected = (selected + 1) % 4;
            } else if (btn & BTN_POWER) {
                activated = selected;
            }

            if (activated == 0) {
                selection->action = UI_ACTION_HARDWARE;
                selection->probe_mask = PROBE_G_ALL;
                return;
            }
            if (activated == 1) {
                selection->action = UI_ACTION_RAM;
                selection->probe_mask = 0;
                return;
            }
            if (activated == 2) {
                if (_custom_menu(&custom_mask)) {
                    selection->action = UI_ACTION_CUSTOM;
                    selection->probe_mask = custom_mask;
                    return;
                }
                _draw_launcher(selected);
            }
            if (activated == 3) {
                while (btn_read() & BTN_POWER)
                    msleep(20);
                gfx_clear_grey(0x1B);
                _title("Power off");
                gfx_con_setcol(COL_DEFAULT, 0, COL_BG);
                gfx_con_setpos(70, 180);
                gfx_printf("Powering off...");
                i2c_send_byte(I2C_5, MAX77620_I2C_ADDR,
                              MAX77620_REG_ONOFFCNFG1, MAX77620_ONOFFCNFG1_PWR_OFF);
                while (1)
                    ;
            }

            if (btn) {
                _draw_launcher(selected);
                if (btn)
                    while (btn_read() == btn)
                        msleep(15);
            } else {
                msleep(15);
            }
        }
    }
}

#ifndef HWTEST_GUI
/* This screen must work with no SD card and no GUI fonts on disk. */
#include "boot_text.h"
#include "boot_logo.h"

/* The first three tags are solid runs (black, white, mint). Tag 3 carries
 * a single edge pixel with a palette bit and five bits of coverage. */
static void _boot_logo(void)
{
    const u32 mint = 0xFF29E8C9u;
    u32 pos = 0;
    for (unsigned i = 0; i < sizeof(logo_pixels); i++) {
        unsigned code = logo_pixels[i], tag = code >> 6;
        unsigned n = (code & 63) + 1;
        if (!tag) {
            pos += n;
            continue;
        }
        u32 color = tag == 1 ? 0xFFFFFFFFu : mint;
        if (tag == 3) {
            unsigned alpha = code & 31;
            u32 ink = (code & 32) ? mint : 0xFFFFFFFFu;
            color = 0xFF000000u;
            for (unsigned shift = 0; shift < 24; shift += 8)
                color |= ((((ink >> shift) & 255) * alpha + 15) / 31) << shift;
            n = 1;
        }
        for (; n; n--, pos++)
            _ui_pixel((1280 - LOGO_WIDTH) / 2 + pos % LOGO_WIDTH,
                      (720 - LOGO_HEIGHT) / 2 + pos / LOGO_WIDTH, color);
    }
    display_backlight_brightness(100, 0);
}

enum boot_error {
    BOOT_NO_CARD, BOOT_MOUNT, BOOT_MISSING, BOOT_READ, BOOT_INVALID, BOOT_RETURNED
};

static void _boot_label(int x, int y, const u8 *text)
{
    static const u32 shade[] = {COL_BG, 0xFF646668u, 0xFFABAFB4u, 0xFFF2F6FAu};
    for (; *text; ++text, x += 26) {
        const u8 *glyph = boot_glyphs[*text - 1];
        for (int i = 0; i < 26 * 32; i++) {
            unsigned alpha = (glyph[i / 4] >> (6 - 2 * (i % 4))) & 3;
            if (alpha)
                _ui_pixel(x + i % 26, y + i / 26, shade[alpha]);
        }
    }
}

static void _boot_error(enum boot_error error)
{
    static const u8 *const messages[] = {
        text_no_card, text_mount_failed, text_missing,
        text_read_failed, text_invalid, text_returned
    };
    gfx_clear_grey(0x1B);
    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_DEFAULT, 0, COL_BG);
    gfx_con_setpos(256, 158);
    gfx_printf("NX Boot");
    gfx_con_setcol(COL_ERR, 0, COL_BG);
    gfx_con_setpos(976, 158);
    gfx_printf("E0%d", error + 1);
    _fill_rect(256, 204, 768, 2, 0xFF42484Eu);
    _fill_rect(256, 252, 5, 32, COL_ERR);
    _boot_label(284, 252, messages[error]);
    if (error == BOOT_NO_CARD || error == BOOT_MOUNT) {
        _boot_label(284, 324, text_card_help);
    } else {
        _boot_label(284, 324, text_file_help);
        gfx_con_setcol(COL_INFO, 0, COL_BG);
        gfx_con_setpos(284, 386);
        gfx_printf("SD:/nxboot/gui.bin");
    }
    _fill_rect(256, 466, 768, 2, 0xFF42484Eu);
    gfx_con_setcol(0xFF35E6CFu, 0, COL_BG);
    gfx_con_setpos(256, 524);
    gfx_printf("POWER");
    _boot_label(356, 516, text_retry);
    gfx_con_setpos(824, 524);
    gfx_printf("VOL-");
    _boot_label(920, 516, text_diagnostics);
}

#define GUI_MAGIC 0x55475748u   /* "HWGU" */
#define GUI_NX14  0x3431584eu   /* SD path handoff supported */

static enum boot_error _try_gui(const char *path, bool nxboot, bool rescue)
{
    FILINFO fi;
    FRESULT status = f_stat(path, &fi);
    if (status == FR_NO_FILE || status == FR_NO_PATH)
        return BOOT_MISSING;
    if (status != FR_OK)
        return BOOT_READ;
    if ((fi.fattrib & AM_DIR) || fi.fsize < 16 || fi.fsize > 0x700000)
        return BOOT_INVALID;

    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK)
        return BOOT_READ;
    u32 size = fi.fsize;
    u32 *img = malloc(size);
    UINT got = 0;
    bool read_ok = img && f_read(&file, img, size, &got) == FR_OK && got == size;
    f_close(&file);
    if (!read_ok) {
        if (img)
            free(img);
        return BOOT_READ;
    }
    if (img[1] != GUI_MAGIC || img[3] != NYX_LOAD_ADDR || img[2] != NYX_LOAD_ADDR + size) {
        free(img);
        return BOOT_INVALID;
    }

    u32 args = nxboot && size >= 20 && img[4] == GUI_NX14 ? GUI_NX14 : GUI_ARGS_MAGIC;
    if(args==GUI_NX14&&size>=24&&img[5]==0x3332584eu)
        args=rescue?0x3332584eu:0x334f584eu; /* positive primary GUI hand-off */
    u32 panel = display_get_verbose_panel_id();
    u32 dst = img[3];
    sd_end();
    memcpy((void *)dst, img, size);
    /* Leave the logo visible until the GUI presents its first frame. */
    bpmp_mmu_disable();
    ((void (*)(u32, u32))dst)(args, panel);
    return BOOT_RETURNED;
}

static enum boot_error _load_gui(bool force_rescue)
{
    PINMUX_AUX(PINMUX_AUX_GPIO_PZ1) = PINMUX_INPUT_ENABLE | PINMUX_PULL_UP | 2;
    gpio_direction_input(GPIO_PORT_Z, GPIO_PIN_1);
    usleep(100);
    if (!sdmmc_get_sd_inserted())
        return BOOT_NO_CARD;
    if (sd_mount()) {
        sd_end();
        return BOOT_MOUNT;
    }

    static const char *const images[][2] = {
        {"nxboot/gui.bin", "nxboot/rescue.bin"},
        {"nxwifi/gui.bin", "nxwifi/rescue.bin"}
    };
    static const char *const journals[] = {"nxboot/pendingX.dat", "nxwifi/pendingX.dat"};
    enum boot_error primary = BOOT_MISSING;
    for (unsigned dir = 0; dir < 2; dir++) {
        FILINFO pending;
        bool rescue = force_rescue || f_stat(journals[dir], &pending) == FR_OK;
        for (unsigned attempt = 0; attempt < 2; attempt++) {
            unsigned slot = attempt ^ rescue;
            enum boot_error error = _try_gui(images[dir][slot], dir == 0, slot || rescue);
            if (error == BOOT_RETURNED)
                return error;
            /* Missing optional backups must not obscure a corrupt main file. */
            if (!dir && !slot)
                primary = error;
        }
    }
    sd_end();
    return primary;
}

void ui_boot_gui(void)
{
    u8 keys = btn_read();
    if (keys & BTN_VOL_DOWN) {
        while (btn_read() & BTN_VOL_DOWN)
            msleep(20);
        return;
    }
    for (;;) {
        _boot_logo();
        enum boot_error error = _load_gui((keys & BTN_VOL_UP) != 0);
        _boot_error(error);
        /* Require a fresh press so a held boot key never dismisses an error. */
        do {
            msleep(20);
        } while (btn_read() & (BTN_POWER | BTN_VOL_DOWN));
        do {
            msleep(20);
            keys = btn_read();
        } while (!(keys & (BTN_POWER | BTN_VOL_DOWN)));
        while (btn_read() & (BTN_POWER | BTN_VOL_DOWN))
            msleep(20);
        if (keys & BTN_VOL_DOWN)
            return;
        display_backlight_brightness(0, 0);
        gfx_clear_grey(0);
    }
}
#endif

/* A payload read off the SD card, from the first of the paths that holds
 * one. NULL when it cannot be, with *err saying why: 1 no SD card, 2 no
 * file, 3 a file of the wrong size. The SD card is unmounted again on every
 * failure. */
void *payload_load(const char *const *paths, u32 n, const char **used, u32 *size,
                   int *err)
{
    void *buf = NULL;

    *err = 1;
    if (sd_mount())
        return NULL;

    for (u32 i = 0; i < n; i++) {
        FILINFO fi;
        if (f_stat(paths[i], &fi) != FR_OK || (fi.fattrib & AM_DIR) ||
            fi.fsize < 0x100 || fi.fsize > RAM_MAX_PAYLOAD_SIZE)
            continue;
        buf = sd_file_read(paths[i], size);
        if (buf) {
            *used = paths[i];
            break;
        }
    }
    *err = 2;
    if (buf && (*size < 0x100u || ALIGN(*size, 0x10) > RAM_MAX_PAYLOAD_SIZE)) {
        free(buf);
        buf = NULL;
        *err = 3;
    }
    if (!buf)
        sd_end();
    return buf;
}

/* The RAM test's payload. */
void *ram_payload_load(const char **used, u32 *size, int *err)
{
    static const char *const paths[] = {
        "bootloader/payloads/hwtest_ram.bin",
        "hwtest_ram.bin",
        "/hwtest_ram.bin",
    };
    return payload_load(paths, sizeof(paths) / sizeof(paths[0]), used, size, err);
}

/* Run a payload payload_load() returned. Does not return. */
void ram_payload_run(void *buf, u32 size)
{
    /* Match the safe ordering used by Hekate payload launching: shut down SD
     * before touching the fixed DRAM staging area. Keep the file buffer alive
     * until after staging; this path never returns on success. */
    sd_end();

    u32 staged_size = ALIGN(size, 0x10);
    memset((void *)RAM_STAGE_ADDR, 0, staged_size);
    memcpy((void *)RAM_STAGE_ADDR, buf, size);

    /* Execute the handoff from upper IRAM, not from DRAM. The tiny relocator
     * copies the staged RAM payload to the same 0x40010000 address used by RCM
     * injection, then jumps there. The RAM payload's own loader relocates to
     * 0x40007000 and decompresses the diagnostic as usual. */
    u32 reloc_size = (u32)(chain_reloc_end - chain_reloc_start);
    memcpy((void *)CHAIN_RELOC_ADDR, chain_reloc_start, reloc_size);

    bpmp_mmu_disable();
    ((chain_reloc_fn_t)CHAIN_RELOC_ADDR)(RAM_STAGE_ADDR, RAM_ENTRY_ADDR,
                                         staged_size, RAM_ENTRY_ADDR);
    while (1)
        ;
}

int ui_chainload_ram(void)
{
    u32 size = 0;
    const char *used = NULL;
    int err;

    gfx_clear_grey(0x1B);
    _title("RAM test launcher");
    gfx_con.fntsz = 16;
    gfx_con_setcol(COL_DEFAULT, 0, COL_BG);
    gfx_con_setpos(70, 180);
    gfx_printf("Loading dedicated RAM diagnostic from SD...");

    void *buf = ram_payload_load(&used, &size, &err);
    if (buf) {
        gfx_con_setcol(COL_OK, 0, COL_BG);
        gfx_con_setpos(70, 230);
        gfx_printf("Loaded %s (%d bytes)", used, size);
        gfx_con_setcol(COL_INFO, 1, COL_BG);
        gfx_con_setpos(70, 275);
        gfx_printf("Starting RAM test...");
        msleep(350);
        ram_payload_run(buf, size);
    }

    gfx_con_setcol(COL_ERR, 0, COL_BG);
    gfx_con_setpos(70, 240);
    if (err == 1) {
        gfx_printf("SD card could not be mounted.");
    } else if (err == 2) {
        gfx_printf("RAM payload not found.");
        gfx_con_setcol(COL_DEFAULT, 0, COL_BG);
        gfx_con_setpos(70, 280);
        gfx_printf("Copy hwtest_ram.bin to SD root or bootloader/payloads/.");
    } else {
        gfx_printf("RAM payload has invalid size: %d bytes", size);
    }
    gfx_con_setcol(COL_DEFAULT, 0, COL_BG);
    gfx_con_setpos(70, 360);
    gfx_printf("Press POWER to return to the hwtest menu.");
    while (!(btn_read() & BTN_POWER))
        msleep(20);
    while (btn_read() & BTN_POWER)
        msleep(20);
    return 1;
}
