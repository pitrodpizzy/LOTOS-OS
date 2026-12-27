with open("src/commands.c", "r") as f:
    code = f.read()

target_np = "theme = (theme + 1) % 3;"
idx = code.find(target_np)
if idx != -1:
    end_brace = code.find("}", idx) + 1
    insert_np = """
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
    code = code[:end_brace] + insert_np + code[end_brace:]
    print("Wstawiono F2/F3 do new_notepad!")

lasm_pos = code.find("void lasm_ide(void)\n{")
if lasm_pos == -1:
    lasm_pos = code.find("void lasm_ide(void) {")

if lasm_pos != -1:
    esc_pos = code.find("if (k == 27)", lasm_pos)
    if esc_pos != -1:
        end_brace = code.find("}", esc_pos) + 1
        insert_lasm = """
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
        code = code[:end_brace] + insert_lasm + code[end_brace:]
        print("Wstawiono F2/F3 do lasm_ide!")

code = code.replace(
    '" LOTOS NOTEPAD PRO | [ESC] Powrot do konsoli | [TAB] Zmien kolor | [ENTER] Nowa linia | [BACKSPACE] Usun "',
    '" LOTOS NOTEPAD PRO | [F2] Zapisz na dysk | [F3] Otworz z dysku | [TAB] Kolor | [ESC] Wyjscie "'
)
code = code.replace(
    '" LASM STUDIO (LOTOS ASSEMBLY -> X86) | [TAB] Kompiluj i Uruchom | [ESC] Wyjdz do Terminala "',
    '" LASM STUDIO | [TAB] Kompiluj/Uruchom | [F2] Zapisz .ASM | [F3] Otworz .ASM | [ESC] Wyjdz "'
)

with open("src/commands.c", "w") as f:
    f.write(code)
