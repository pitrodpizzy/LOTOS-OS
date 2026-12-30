#ifndef NOTEPAD_ULTRA_H
#define NOTEPAD_ULTRA_H


extern int sh_shift;

#define NP_MAX_TEXT 16384
static char np_buf[NP_MAX_TEXT];
static char np_clip[4096];
static int  np_clip_len = 0;

static void np_txt(int x, int y, const char* s, unsigned int fg, unsigned int bg)
{
    for (int i = 0; s[i]; i++) sh_draw_glyph(x + i, y, s[i], fg, bg);
}

static void np_draw_line_num(int y, int line_no, int is_active)
{
    unsigned int fg = is_active ? 0x00FFFF00 : 0x006688AA;
    unsigned int bg = 0x00101626;
    sh_draw_glyph(0, y, '0' + ((line_no / 100) % 10), fg, bg);
    sh_draw_glyph(1, y, '0' + ((line_no / 10) % 10), fg, bg);
    sh_draw_glyph(2, y, '0' + (line_no % 10), fg, bg);
    sh_draw_glyph(3, y, ' ', fg, bg);
    sh_draw_glyph(4, y, '|', 0x004477BB, bg);
}

static char np_to_polish(char c, int upper)
{
    switch (c)
    {
        case 'a': case 'A': return upper ? '\xA4' : '\xA5';
        case 'c': case 'C': return upper ? '\x8F' : '\x86';
        case 'e': case 'E': return upper ? '\xA8' : '\xA9';
        case 'l': case 'L': return upper ? '\x9D' : '\x88';
        case 'n': case 'N': return upper ? '\xE3' : '\xE4';
        case 'o': case 'O': return upper ? '\xE0' : '\xA2';
        case 's': case 'S': return upper ? '\x97' : '\x98';
        case 'x': case 'X': return upper ? '\x8D' : '\xAB';
        case 'z': case 'Z': return upper ? '\xBD' : '\xBE';
    }
    return c;
}

void notepad_ultra(void)
{
    if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
    int len = 0;
    while (np_buf[len] != '\0' && len < NP_MAX_TEXT - 1) len++;
    int cur = len;
    int sel_start = -1;
    int scroll_y = 0;
    int caps_lock = 0;
    const char* status_msg = "Gotowy | [F2] Zapisz | [F3] Otworz | [Shift+Strzalki] Zaznacz | [Ctrl+C/V] Kopiuj/Wklej";

    while (1)
    {
        for (int x = 0; x != 128; x++)
        {
            sh_draw_glyph(x, 0, ' ', 0x00FFFFFF, 0x00004488);
            sh_draw_glyph(x, 95, ' ', 0x00FFFFFF, 0x00003366);
        }
        np_txt(1, 0, "NOTEPAD ULTRA | [Shift+Strzalki] Zaznacz | [Ctrl+C/V] Kopiuj/Wklej | [F2] Zapisz | [F3] Otworz ", 0x00FFFF00, 0x00004488);

        for (int y = 1; y < 95; y++)
            for (int x = 0; x < 128; x++)
                sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A0E1A);

        int s_min = (sel_start != -1 && sel_start < cur) ? sel_start : cur;
        int s_max = (sel_start != -1 && sel_start > cur) ? sel_start : cur;

        int rx = 6, ry = 1;
        np_draw_line_num(1, 1, 1);

        for (int i = 0; i <= len; i++)
        {
            int vis_y = ry - scroll_y;
            if (vis_y >= 1 && vis_y < 95 && rx == 6)
                np_draw_line_num(vis_y, ry, (i == cur));

            int selected = (sel_start != -1 && i >= s_min && i < s_max);
            unsigned int bg = selected ? 0x00FFFFFF : 0x000A0E1A; // Wyrazne biale tlo zaznaczenia!
            unsigned int fg = selected ? 0x00000000 : 0x00EEEEEE; // Czarny tekst na bialym zaznaczeniu!

            if (i == cur && vis_y >= 1 && vis_y < 95)
            {
                char ch_under = (i < len && np_buf[i] != '\n') ? np_buf[i] : ' ';
                sh_draw_glyph(rx, vis_y, ch_under, 0x00000000, 0x0000FF00);
            }
            else if (i < len && vis_y >= 1 && vis_y < 95)
            {
                char draw_c = (np_buf[i] == '\n') ? ' ' : np_buf[i];
                if (np_buf[i] != '\n' || selected)
                    sh_draw_glyph(rx, vis_y, draw_c, fg, bg);
            }

            if (i < len)
            {
                if (np_buf[i] == '\n' || rx >= 126) { rx = 6; ry++; }
                else rx++;
            }
        }

        np_txt(2, 95, sh_shift ? "[SHIFT]" : "[     ]", sh_shift ? 0x0000FF00 : 0x00666666, 0x00003366);
        np_txt(11, 95, status_msg, 0x00FFFF00, 0x00003366);

        unsigned char raw_k = (unsigned char)sh_get_char();
        while (raw_k == 0) raw_k = (unsigned char)sh_get_char();
        char k = (char)raw_k;
        if (k == 27) { sh_render_screen(1); return; }

        // Strzalki + Zaznaczanie przy wcisnietym Shift (sh_shift == 1)
        if (raw_k == 0x13) // SH_KEY_LEFT
        {
            if (sh_shift) { if (sel_start == -1) sel_start = cur; }
            else sel_start = -1;
            if (cur > 0) cur--;
        }
        else if (raw_k == 0x14) // SH_KEY_RIGHT
        {
            if (sh_shift) { if (sel_start == -1) sel_start = cur; }
            else sel_start = -1;
            if (cur < len) cur++;
        }
        else if (raw_k == 0x11) // SH_KEY_UP
        {
            if (sh_shift) { if (sel_start == -1) sel_start = cur; }
            else sel_start = -1;
            int step = 60; while (step-- > 0 && cur > 0) cur--;
            if (scroll_y > 0) scroll_y--;
        }
        else if (raw_k == 0x12) // SH_KEY_DOWN
        {
            if (sh_shift) { if (sel_start == -1) sel_start = cur; }
            else sel_start = -1;
            int step = 60; while (step-- > 0 && cur < len) cur++;
            scroll_y++;
        }
        // Ctrl+C (ASCII 3) -> Kopiowanie
        else if (raw_k == 3)
        {
            if (sel_start != -1 && sel_start != cur)
            {
                int a = (sel_start < cur) ? sel_start : cur;
                int b = (sel_start > cur) ? sel_start : cur;
                np_clip_len = 0;
                for (int i = a; i < b && np_clip_len < 4095; i++) np_clip[np_clip_len++] = np_buf[i];
                np_clip[np_clip_len] = 0;
                status_msg = "Skopiowano zaznaczony fragment!";
            }
        }
        // Ctrl+V (ASCII 22) -> Wklejanie
        else if (raw_k == 22)
        {
            for (int c = 0; c < np_clip_len && len < NP_MAX_TEXT - 2; c++)
            {
                for (int j = len; j > cur; j--) np_buf[j] = np_buf[j - 1];
                np_buf[cur++] = np_clip[c];
                len++;
            }
            np_buf[len] = 0;
            sel_start = -1;
            status_msg = "Wklejono ze schowka!";
        }
        // F2 (0x16) -> Zapisz plik!
        else if (raw_k == 0x16)
        {
            static char fn[16] = "TEKST.TXT";
            if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
            if (fs_file_dialog(1, "ZAPISZ PLIK TEKSTOWY", fn))
            {
                if (fat32_write_file(&global_vol, fn, (unsigned char*)np_buf, (unsigned int)len))
                    status_msg = "SUKCES! Zapisano plik!";
                else
                    status_msg = "BLAD zapisu! Nacisnij [F4] i wybierz dysk.";
            }
        }
        // F3 (0x17) -> Otworz plik!
        else if (raw_k == 0x17)
        {
            static char fn[16] = "";
            if (!global_vol.mounted || global_vol.fs_type != FS_FAT32_RW) auto_mount_or_create_fat32(&global_vol);
            if (fs_file_dialog(0, "OTWORZ PLIK TEKSTOWY", fn))
            {
                unsigned int rsz = 0;
                if (fat32_read_file(&global_vol, fn, (unsigned char*)np_buf, NP_MAX_TEXT - 1, &rsz))
                {
                    len = (int)rsz; np_buf[len] = 0; cur = len; sel_start = -1;
                    status_msg = "Wczytano plik!";
                }
                else status_msg = "Nie znaleziono pliku.";
            }
        }
        // F4 (0x18) -> Wybor dysku
        else if (0)
        {
            
            status_msg = "Zmieniono dysk.";
        }
        else if (raw_k == 8) // Backspace
        {
            if (sel_start != -1 && sel_start != cur)
            {
                int a = (sel_start < cur) ? sel_start : cur;
                int b = (sel_start > cur) ? sel_start : cur;
                int diff = b - a;
                for (int j = a; j <= len - diff; j++) np_buf[j] = np_buf[j + diff];
                len -= diff; cur = a; sel_start = -1;
            }
            else if (cur > 0)
            {
                for (int j = cur - 1; j < len; j++) np_buf[j] = np_buf[j + 1];
                cur--; len--;
            }
        }
        else if (raw_k == 10 || raw_k == 13 || (raw_k >= 32 && raw_k <= 126))
        {
            char ch = (raw_k == 13) ? '\n' : k;
            // Odczyt stanu Alt (0x08) i CapsLock (0x40) z BDA + sterownika klawiatury
            unsigned char bda = *(volatile unsigned char*)0x0417;
            int is_alt = (bda & 0x08) ? 1 : 0;
            int is_cap = ((bda & 0x40) ? 1 : 0) ^ caps_lock;

            if (ch >= 'a' && ch <= 'z' && is_cap) ch -= 32;
            if (is_alt && ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')))
                ch = np_to_polish(ch, (ch >= 'A' && ch <= 'Z'));

            if (len < NP_MAX_TEXT - 2)
            {
                for (int j = len; j > cur; j--) np_buf[j] = np_buf[j - 1];
                np_buf[cur++] = ch;
                len++;
                np_buf[len] = 0;
                sel_start = -1;
            }
        }
    }
}

#endif
