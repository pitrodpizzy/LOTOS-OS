#ifndef LASM_HELP_H
#define LASM_HELP_H

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);

#define SH_KEY_LEFT  0x13
#define SH_KEY_RIGHT 0x14

void lasm_help_screen(void)
{
    int page = 0;
    const char* p0[18] = {
        "=== STRONA 1/2: PELNY ZESTAW INSTRUKCJI PROCESORA INTEL X86 (IA-32 JIT) ===",
        "1. REJESTRY 32-BITOWE:  R0 (EAX) | R1 (EBX) | R2 (ECX) | R3 (EDX) | R4 (ESI) | R5 (EDI)",
        "2. PRZESYLANIE DANYCH:  MOV R0, 123      -> Wpisuje liczbe dziesietna, hex (0xFF) lub znak ('A')",
        "                        MOV R0, R1       -> Kopiuje wartosc z rejestru R1 do R0",
        "3. STOS I PODPROGRAMY:  PUSH R0 / 50     -> Odklada rejestr lub liczbe na stos CPU",
        "                        POP R0           -> Zdejmuje wartosc ze stosu do rejestru R0",
        "                        CALL procedura   -> Wywoluje podprogram (powrot przez RET)",
        "                        RET              -> Powrot z podprogramu lub zakonczenie klatki",
        "4. ARYTMETYKA X86:      ADD R0, R1/imm   | SUB R0, R1/imm | INC R0 | DEC R0",
        "                        MUL R1           -> Mnozenie bez znaku: R3:R0 = R0 * R1",
        "                        DIV R1           -> Dzielenie calkowite: R0 = R0 / R1, R3 = reszta",
        "5. OPERACJE BITOWE:     AND R0, R1/imm   | OR R0, R1/imm  | XOR R0, R1/imm",
        "                        SHL R0, 2        -> Przesuniecie bitowe w lewo (mnozenie * 2^n)",
        "                        SHR R0, 2        -> Przesuniecie bitowe w prawo (dzielenie / 2^n)",
        "6. SKOKI I WARUNKI:     CMP R0, R1/imm   -> Porownuje wartosci i ustawia flagi CPU",
        "                        JMP etykieta     -> Skok bezwarunkowy do etykiety:",
        "                        JE / JNE / JL / JG etykieta -> Skok gdy rowne / rozne / mniejsze / wieksze",
        "7. SKROTY KLAWISZOWE:   [F1] Pomoc | [TAB] Kompiluj i Uruchom | [F2] Zapisz | [F3] Otworz"
    };

    const char* p1[18] = {
        "=== STRONA 2/2: NOWY SILNIK TEKSTUR 2D (PYGAME-STYLE, BEZ SIATKI) + STARY SILNIK ===",
        "--- NOWY SILNIK PIKSELOWY 1024x768 (DOWOLNA POZYCJA CO DO 1 PX + CUSTOM TEKSTURY) ---",
        "  TEXCLS 0x00102030                  -> Czysci caly ekran 1024x768 kolorem RGB",
        "  TEXNEW id, w, h                    -> Tworzy customowa teksture id (0..63) o rozmiarze w x h",
        "  TEXPXL id, tx, ty, col             -> Maluje piksel (tx, ty) w teksturze id (0x00FF00FF=przezrocz.)",
        "  TEXBLIT id, px, py                 -> Rysuje teksture id w dowolnym miejscu (px, py) ekranu!",
        "  TEXRECT x, y, w, h, col            -> Rysuje wypelniony prostokat pikselowy (x, y, w, h)",
        "  TEXHIT R0, ax,ay,aw,ah, bx,by,bw,bh-> Sprawdza kolizje 2 obiektow (R0 = 1 jesli kolizja)",
        "  TEXKEY R0                          -> Pobiera wcisniety klawisz do R0 (0 = brak, 27 = ESC)",
        "  Wbudowane tekstury: 1=Cegla | 2=GlowaWeza | 3=Tulow | 4=Jablko | 5=Diament | 6=Statek",
        "--- STARY SILNIK 2D (ZNAKOWY 128x96) DOSTEPNY W LASM ---",
        "  ENGINIT bg                         -> Czysci bufor mapy znakowej kolorem bg",
        "  ENGTILE x, y, type, 'C', fg, bg    -> Ustawia kafelek na planszy 128x96",
        "  ENGBOX x, y, w, h, type, '#', fg, bg -> Rysuje ramke ze znakow",
        "  ENGFLIP                            -> Wyswietla bufor znakowy na ekranie",
        "--- PODSTAWOWE FUNKCJE KERNELA ---",
        "  PIXEL x, y, col | CHAR x, y, c, fg, bg | RECT x, y, sz, col | CLEAR",
        "  RAND R0, min, max | BEEP freq | DELAY cykle"
    };

    while (1)
    {
        for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A101E);
        for (int x = 0; x != 128; x++) sh_draw_glyph(x, 0, ' ', 0x00FFFFFF, 0x00440077);
        const char* hdr = " LASMHELP: PELNA SKLADNIA X86 ASM + SILNIK TEKSTUR 2D (PYGAME-STYLE) | [A/D] Strona 1/2 | [ESC] Wyjdz ";
        for (int i = 0; hdr[i]; i++) sh_draw_glyph(2 + i, 0, hdr[i], 0x00FFFF00, 0x00440077);

        const char** cur_p = (page == 0) ? p0 : p1;
        for (int i = 0; i < 18; i++)
        {
            unsigned int col = (i == 0 || i == 1 || i == 10) ? 0x00FFFF00 : 0x00FFFFFF;
            for (int j = 0; cur_p[i][j] && j + 2 < 127; j++)
                sh_draw_glyph(2 + j, 3 + i * 4, cur_p[i][j], col, 0x000A101E);
        }

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) { sh_render_screen(1); return; }
        if (k == 'a' || k == 'A' || k == 'd' || k == 'D' || k == SH_KEY_LEFT || k == SH_KEY_RIGHT || k == ' ')
            page = !page;
    }
}

#endif
