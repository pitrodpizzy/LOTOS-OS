#!/bin/bash
cp src/commands.c src/commands.c.bak
python3 - << 'PY'
with open("src/commands.c", "r") as f:
    code = f.read()

# 1. Dodanie #include "disk.h" na górze jeśli brak
if '#include "disk.h"' not in code:
    code = '#include "disk.h"\n' + code

# 2. Podmiana górnej belki w new_notepad
old_np_top = '" LOTOS NOTEPAD PRO | [ESC] Powrot do konsoli | [TAB] Zmien kolor | [ENTER] Nowa linia | [BACKSPACE] Usun "'
new_np_top = '" LOTOS NOTEPAD PRO | [F2] Zapisz na dysk | [F3] Otworz z dysku | [TAB] Kolor | [ESC] Wyjscie "'
code = code.replace(old_np_top, new_np_top)

# 3. Dodanie F2 i F3 w new_notepad
np_hook = """        else if (k == '\\t')
        {
            theme = (theme + 1) % 3;
        }"""

np_f2_f3 = np_hook + """
        else if (k == SH_KEY_F2)
        {
            static char np_fname[16] = "NOTATKA.TXT";
            if (fs_file_dialog(1, "ZAPISZ PLIK Z NOTATNIKA NA DYSK FAT32", np_fname))
            {
                static unsigned char flat_buf[15000];
                unsigned int pos = 0;
                int last_r = 0;
                for (int r = 0; r != 120; r++)
                    if (np_doc[r][0] != '\\0') last_r = r;

                for (int r = 0; r <= last_r; r++)
                {
                    for (int c = 0; np_doc[r][c] != '\\0' && pos < 14900; c++)
                        flat_buf[pos++] = (unsigned char)np_doc[r][c];
                    flat_buf[pos++] = '\\r';
                    flat_buf[pos++] = '\\n';
                }
                fat32_write_file(&global_vol, np_fname, flat_buf, pos);
            }
        }
        else if (k == SH_KEY_F3)
        {
            static char np_fname[16] = "";
            if (fs_file_dialog(0, "OTWORZ PLIK Z DYSKU FAT32 W NOTATNIKU", np_fname))
            {
                static unsigned char read_buf[15000];
                unsigned int rsize = 0;
                if (fat32_read_file(&global_vol, np_fname, read_buf, 14900, &rsize))
                {
                    for (int r = 0; r != 120; r++)
                        for (int c = 0; c != 120; c++)
                            np_doc[r][c] = '\\0';

                    int r = 0, c = 0;
                    for (unsigned int i = 0; i < rsize && r < 120; i++)
                    {
                        char ch = (char)read_buf[i];
                        if (ch == '\\r') continue;
                        if (ch == '\\n') { r++; c = 0; }
                        else if (c < 118) { np_doc[r][c++] = ch; }
                    }
                    cur_r = 0; cur_c = 0; scroll_r = 0;
                }
            }
        }"""

code = code.replace(np_hook, np_f2_f3, 1)

# 4. Podmiana górnej belki i dodanie F2/F3 w lasm_ide
old_lasm_top = '" LASM STUDIO (LOTOS ASSEMBLY -> X86) | [TAB] Kompiluj i Uruchom | [ESC] Wyjdz do Terminala "'
new_lasm_top = '" LASM STUDIO | [TAB] Kompiluj/Uruchom | [F2] Zapisz .ASM | [F3] Otworz .ASM | [ESC] Wyjdz "'
code = code.replace(old_lasm_top, new_lasm_top)

lasm_hook = """        if (k == 27) // ESC -> wyjście do nowego terminala
        {
            sh_render_screen(1);
            return;
        }"""

lasm_f2_f3 = lasm_hook + """
        else if (k == SH_KEY_F2)
        {
            static char asm_fname[16] = "PROGRAM.ASM";
            if (fs_file_dialog(1, "ZAPISZ PROGRAM LASM (.ASM) NA DYSK FAT32", asm_fname))
            {
                static unsigned char asm_flat[8500];
                unsigned int pos = 0;
                int last_r = 0;
                for (int r = 0; r != 100; r++)
                    if (lasm_src[r][0] != '\\0') last_r = r;

                for (int r = 0; r <= last_r; r++)
                {
                    for (int c = 0; lasm_src[r][c] != '\\0' && pos < 8400; c++)
                        asm_flat[pos++] = (unsigned char)lasm_src[r][c];
                    asm_flat[pos++] = '\\r';
                    asm_flat[pos++] = '\\n';
                }
                if (fat32_write_file(&global_vol, asm_fname, asm_flat, pos))
                {
                    const char* m = "Zapisano program LASM na dysku FAT32!";
                    int p = 0; while (m[p]) { status_bar[p] = m[p]; p++; }
                    status_bar[p] = '\\0'; status_bg = 0x00004400;
                }
                else
                {
                    const char* m = "BLAD ZAPISU: Zamontuj najpierw partycje FAT32!";
                    int p = 0; while (m[p]) { status_bar[p] = m[p]; p++; }
                    status_bar[p] = '\\0'; status_bg = 0x00AA0000;
                }
            }
        }
        else if (k == SH_KEY_F3)
        {
            static char asm_fname[16] = "";
            if (fs_file_dialog(0, "OTWORZ PROGRAM LASM (.ASM) Z DYSKU FAT32", asm_fname))
            {
                static unsigned char read_buf[8500];
                unsigned int rsize = 0;
                if (fat32_read_file(&global_vol, asm_fname, read_buf, 8400, &rsize))
                {
                    for (int r = 0; r != 100; r++)
                        for (int c = 0; c != 80; c++)
                            lasm_src[r][c] = '\\0';

                    int r = 0, c = 0;
                    for (unsigned int i = 0; i < rsize && r < 100; i++)
                    {
                        char ch = (char)read_buf[i];
                        if (ch == '\\r') continue;
                        if (ch == '\\n') { r++; c = 0; }
                        else if (c < 76) { lasm_src[r][c++] = ch; }
                    }
                    cur_r = 0; cur_c = 0; scroll_r = 0;
                    const char* m = "Wczytano program LASM z dysku! Nacisnij [TAB] aby skompilowac.";
                    int p = 0; while (m[p]) { status_bar[p] = m[p]; p++; }
                    status_bar[p] = '\\0'; status_bg = 0x00004400;
                }
            }
        }"""

code = code.replace(lasm_hook, lasm_f2_f3, 1)

# 5. Dodanie komendy disk do sh_commands jeśli brak
if '"disk"' not in code:
    code = code.replace('{"lasm",', '{"disk",      "Menedzer dyskow IDE/ATA, partycji MBR i FAT32",     disk_manager_ui},\n    {"lasm",', 1)

# 6. Dodanie mount, dir, mkdir, cd w lotos_shell pod echo
echo_hook = """                if (sh_cmd_buf[0] == 'e' && sh_cmd_buf[1] == 'c' &&
                    sh_cmd_buf[2] == 'h' && sh_cmd_buf[3] == 'o' && sh_cmd_buf[4] == ' ')
                {
                    sh_println(sh_cmd_buf + 5);
                }"""

fs_cmds = echo_hook + """
                else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'o' && sh_cmd_buf[2] == 'u' &&
                         sh_cmd_buf[3] == 'n' && sh_cmd_buf[4] == 't' && sh_cmd_buf[5] == ' ')
                {
                    int p_idx = sh_cmd_buf[6] - '1';
                    ata_init();
                    if (fs_mount_partition(p_idx, &global_vol))
                    {
                        sh_print_color("Zamontowano: ", 0x0000FF00);
                        sh_println(global_vol.volume_label);
                    }
                    else sh_print_color("Blad montowania partycji.\\n", 0x00FF4444);
                }
                else if (string_equals(sh_cmd_buf, "dir"))
                {
                    if (!global_vol.mounted) sh_print_color("Brak zamontowanej partycji (mount 1..4 lub disk).\\n", 0x00FF4444);
                    else
                    {
                        sh_print_color("Katalog ", 0x0000FFFF);
                        sh_print_color(global_vol.current_path, 0x00FFFF00);
                        sh_println(":");
                        char names[32][16]; unsigned int sizes[32]; unsigned char is_dir[32];
                        int cnt = fs_list_current_dir(&global_vol, names, sizes, is_dir);
                        if (cnt == 0) sh_println("  (pusty)");
                        for (int f = 0; f < cnt; f++)
                        {
                            sh_print("  ");
                            if (is_dir[f]) sh_print_color("<DIR> ", 0x0000FFFF);
                            else sh_print_color("      ", 0x00CCCCCC);
                            sh_println(names[f]);
                        }
                    }
                }
                else if (sh_cmd_buf[0] == 'm' && sh_cmd_buf[1] == 'k' && sh_cmd_buf[2] == 'd' &&
                         sh_cmd_buf[3] == 'i' && sh_cmd_buf[4] == 'r' && sh_cmd_buf[5] == ' ')
                {
                    if (!global_vol.mounted || global_vol.read_only) sh_print_color("Brak zapisywalnej partycji FAT32!\\n", 0x00FF4444);
                    else if (fat32_mkdir(&global_vol, sh_cmd_buf + 6)) sh_println("Utworzono katalog.");
                    else sh_print_color("Blad tworzenia katalogu.\\n", 0x00FF4444);
                }
                else if (sh_cmd_buf[0] == 'c' && sh_cmd_buf[1] == 'd' && sh_cmd_buf[2] == ' ')
                {
                    if (!global_vol.mounted) sh_print_color("Najpierw zamontuj partycje.\\n", 0x00FF4444);
                    else if (!fat32_cd(&global_vol, sh_cmd_buf + 3)) sh_print_color("Nie znaleziono katalogu.\\n", 0x00FF4444);
                }"""

code = code.replace(echo_hook, fs_cmds, 1)

with open("src/commands.c", "w") as f:
    f.write(code)
print("Gotowe! Zaktualizowano src/commands.c")
PY
./build.sh
