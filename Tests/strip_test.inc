#define ms() 0
int sound_volume_x=5;
#define sound_volume sound_volume_x
static Power power;
#define cable_plugged() 1
static void strip(const Pc* p) {
    const int y = 120, h = SCREEN_H - 120;
    px_box(0, y, SCREEN_W, h, color_fade(theme.dim, 0.45f));
    px_box(0, y, SCREEN_W, 1, theme.dim);
    uint16_t grey = theme.grey, dark = color_fade(theme.grey, 0.6f);
    char s[40];
    bool lit = p->live;
    px_ring(8.5f, y + 8.5f, 3, 0, lit ? GREEN : dark);
    px_text(15, y + 12, FontKeyboard, !lit ? "No PC" : p->wireless ? "Bluetooth" : "USB", grey);
    const bool tip = pc_tip(p) != NULL;
    if(tip && p->frame % 16 < 10) color_warning(NULL, 41, 63.3f, AMBER, RGB(0, 0, 0)); // something's wrong with the PC
    // Which screen this is: a dot for each one
    if(p->page == PAGE_DRIVE && p->drive.count && p->live) {
        static const uint8_t order[DRIVE_VIEWS] = {0, VIEW_MAP, 1, VIEW_BRAKES, 5, 4, 2, VIEW_CODES};
        for(int i = 0; i < DRIVE_VIEWS; i++) {
            bool here = order[i] == p->drive.view;
            px_ring(93.5f + i * 9, y + 8, here ? 3.2f : 1.8f, 0, here ? ORANGE : dark);
        }
    } else {
        const char* tip = "H = keys";
        px_text(120 - px_width(FontKeyboard, tip) / 2, y + 12, FontKeyboard, tip, grey);
    }
    power_icon(&power, SCREEN_W - 4, y + 3);
    if(!sound_volume) { // a crossed out speaker
        const int x = 178;
        px_box(x - 17, y + 6, 3, 5, grey);
        px_line(x - 13, y + 8.5f, x - 9, y + 4.5f, 1.6f, grey);
        px_line(x - 13, y + 8.5f, x - 9, y + 12.5f, 1.6f, grey);
        px_line(x - 9, y + 4, x - 9, y + 13, 1.6f, grey);
        px_line(x - 18, y + 13, x - 6, y + 3, 1.8f, RED);
    }
    (void)s;
}

