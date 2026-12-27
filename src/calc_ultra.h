#ifndef CALC_ULTRA_H
#define CALC_ULTRA_H

void sh_draw_glyph(int x, int y, char c, unsigned int fg, unsigned int bg);
char sh_get_char(void);
void sh_render_screen(int force_full);
void put_pixel(int x, int y, unsigned int color);
void draw_string(int x, int y, const char* str, unsigned int color);
void clear_screen(unsigned int color);

// Wlasne funkcje matematyczne bez zewnetrznego libm (-lm)
static double cu_fabs(double x) { return x < 0.0 ? -x : x; }

static double cu_sqrt(double x)
{
    if (x <= 0.0) return 0.0;
    double r = x;
    for (int i = 0; i < 20; i++) r = 0.5 * (r + x / r);
    return r;
}

static double cu_sin(double x)
{
    const double PI = 3.14159265358979;
    while (x > PI) x -= 2.0 * PI;
    while (x < -PI) x += 2.0 * PI;
    double x2 = x * x;
    return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0)));
}

static double cu_cos(double x)
{
    return cu_sin(x + 1.57079632679489);
}

static double cu_pow(double base, int exp)
{
    double res = 1.0;
    int e = exp < 0 ? -exp : exp;
    for (int i = 0; i < e; i++) res *= base;
    return exp < 0 ? (1.0 / res) : res;
}

// Parser wyrazen matematycznych obslugujacy zmienna 'x', liczby, +, -, *, /, ^, sin(), cos(), sqrt()
static const char* cu_expr_ptr;
static double cu_var_x;

static double cu_parse_expr(void);

static double cu_parse_factor(void)
{
    while (*cu_expr_ptr == ' ') cu_expr_ptr++;
    int neg = 0;
    if (*cu_expr_ptr == '-') { neg = 1; cu_expr_ptr++; }
    else if (*cu_expr_ptr == '+') { cu_expr_ptr++; }

    double val = 0.0;
    if (*cu_expr_ptr == '(')
    {
        cu_expr_ptr++;
        val = cu_parse_expr();
        if (*cu_expr_ptr == ')') cu_expr_ptr++;
    }
    else if (*cu_expr_ptr == 'x' || *cu_expr_ptr == 'X')
    {
        cu_expr_ptr++;
        val = cu_var_x;
    }
    else if (cu_expr_ptr[0] == 'p' && cu_expr_ptr[1] == 'i')
    {
        cu_expr_ptr += 2;
        val = 3.14159265;
    }
    else if (cu_expr_ptr[0] == 's' && cu_expr_ptr[1] == 'i' && cu_expr_ptr[2] == 'n')
    {
        cu_expr_ptr += 3;
        val = cu_sin(cu_parse_factor());
    }
    else if (cu_expr_ptr[0] == 'c' && cu_expr_ptr[1] == 'o' && cu_expr_ptr[2] == 's')
    {
        cu_expr_ptr += 3;
        val = cu_cos(cu_parse_factor());
    }
    else if (cu_expr_ptr[0] == 't' && cu_expr_ptr[1] == 'a' && cu_expr_ptr[2] == 'n')
    {
        cu_expr_ptr += 3;
        double a = cu_parse_factor();
        double c = cu_cos(a);
        val = (cu_fabs(c) > 0.0001) ? (cu_sin(a) / c) : 0.0;
    }
    else if (cu_expr_ptr[0] == 's' && cu_expr_ptr[1] == 'q' && cu_expr_ptr[2] == 'r' && cu_expr_ptr[3] == 't')
    {
        cu_expr_ptr += 4;
        val = cu_sqrt(cu_parse_factor());
    }
    else
    {
        while (*cu_expr_ptr >= '0' && *cu_expr_ptr <= '9')
        {
            val = val * 10.0 + (*cu_expr_ptr - '0');
            cu_expr_ptr++;
        }
        if (*cu_expr_ptr == '.')
        {
            cu_expr_ptr++;
            double frac = 0.1;
            while (*cu_expr_ptr >= '0' && *cu_expr_ptr <= '9')
            {
                val += (*cu_expr_ptr - '0') * frac;
                frac *= 0.1;
                cu_expr_ptr++;
            }
        }
    }

    while (*cu_expr_ptr == ' ') cu_expr_ptr++;
    if (*cu_expr_ptr == '^')
    {
        cu_expr_ptr++;
        int p = (int)cu_parse_factor();
        val = cu_pow(val, p);
    }
    return neg ? -val : val;
}

static double cu_parse_term(void)
{
    double val = cu_parse_factor();
    while (1)
    {
        while (*cu_expr_ptr == ' ') cu_expr_ptr++;
        if (*cu_expr_ptr == '*') { cu_expr_ptr++; val *= cu_parse_factor(); }
        else if (*cu_expr_ptr == '/')
        {
            cu_expr_ptr++;
            double d = cu_parse_factor();
            if (cu_fabs(d) > 0.000001) val /= d;
        }
        else break;
    }
    return val;
}

static double cu_parse_expr(void)
{
    double val = cu_parse_term();
    while (1)
    {
        while (*cu_expr_ptr == ' ') cu_expr_ptr++;
        if (*cu_expr_ptr == '+') { cu_expr_ptr++; val += cu_parse_term(); }
        else if (*cu_expr_ptr == '-') { cu_expr_ptr++; val -= cu_parse_term(); }
        else break;
    }
    return val;
}

static double cu_eval(const char* expr, double x_val)
{
    cu_expr_ptr = expr;
    cu_var_x = x_val;
    return cu_parse_expr();
}

static void cu_txt(int x, int y, const char* s, unsigned int fg, unsigned int bg)
{
    for (int i = 0; s[i]; i++) sh_draw_glyph(x + i, y, s[i], fg, bg);
}

static void cu_print_double(int x, int y, double val, unsigned int fg, unsigned int bg)
{
    char buf[32];
    int p = 0;
    if (val < 0.0) { buf[p++] = '-'; val = -val; }
    int ipart = (int)val;
    double fpart = val - (double)ipart;

    char tmp[16]; int tl = 0;
    if (ipart == 0) tmp[tl++] = '0';
    else while (ipart > 0 && tl < 15) { tmp[tl++] = '0' + (ipart % 10); ipart /= 10; }
    for (int i = 0; i < tl; i++) buf[p++] = tmp[tl - 1 - i];

    buf[p++] = '.';
    for (int d = 0; d < 4; d++)
    {
        fpart *= 10.0;
        int digit = (int)fpart;
        buf[p++] = '0' + digit;
        fpart -= digit;
    }
    buf[p] = 0;
    cu_txt(x, y, buf, fg, bg);
}

// Tryb DESMOS (Graficzny 2D w rozdzielczosci 1024x768)
static void calc_desmos_mode(void)
{
    char func_str[64] = "sin(x)*3";
    int flen = 8;
    double zoom = 35.0; // piksele na 1 jednostke

    while (1)
    {
        clear_screen(0x000A0E18);
        draw_string(20, 12, "LOTOS DESMOS GRAFICZNY 2D | Wpisz wzor f(x) i nacisnij [ENTER] | [+/-] Zoom | [ESC] Powrot", 0x0000FFFF);
        draw_string(20, 32, "f(x) = ", 0x00FFFF00);
        draw_string(80, 32, func_str, 0x0000FF00);
        draw_string(20, 52, "Przyklady: x*x - 4   |   sin(x)*3   |   cos(x)*x   |   sqrt(x)*2   |   2*x + 1", 0x00AAAAAA);

        int cx = 512, cy = 410;
        // Siatka i osie X/Y
        for (int gx = 60; gx < 964; gx += (int)zoom)
            for (int y = 80; y < 740; y++) put_pixel(gx, y, 0x00182234);
        for (int gy = 80; gy < 740; gy += (int)zoom)
            for (int x = 60; x < 964; x++) put_pixel(x, gy, 0x00182234);

        for (int x = 60; x < 964; x++) put_pixel(x, cy, 0x006688AA); // Os X
        for (int y = 80; y < 740; y++) put_pixel(cx, y, 0x006688AA); // Os Y

        // Wykres funkcji f(x)
        int prev_sy = -1;
        for (int sx = 60; sx < 964; sx++)
        {
            double x_val = (double)(sx - cx) / zoom;
            double y_val = cu_eval(func_str, x_val);
            int sy = cy - (int)(y_val * zoom);
            if (sy >= 80 && sy < 740)
            {
                put_pixel(sx, sy, 0x0000FF44);
                put_pixel(sx, sy + 1, 0x0000FF44);
                if (prev_sy != -1 && prev_sy >= 80 && prev_sy < 740)
                {
                    int y1 = prev_sy < sy ? prev_sy : sy, y2 = prev_sy > sy ? prev_sy : sy;
                    if (y2 - y1 < 200)
                        for (int yy = y1; yy <= y2; yy++) put_pixel(sx, yy, 0x0000FF44);
                }
            }
            prev_sy = sy;
        }

        char k = 0; while ((k = sh_get_char()) == 0);
        if (k == 27) { sh_render_screen(1); return; }
        if (k == '+' || k == '=') { zoom += 10.0; if (zoom > 150.0) zoom = 150.0; }
        else if (k == '_' && zoom > 15.0) zoom -= 10.0;
        else if (k == 8 && flen > 0) { func_str[--flen] = 0; }
        else if (flen < 60 && k >= 32 && k <= 126 && k != '+' && k != '=')
        {
            func_str[flen++] = k; func_str[flen] = 0;
        }
    }
}

void calc_ultra_app(void)
{
    int tab = 0; // 0 = Podstawowy, 1 = Matematyczny, 2 = Fizyczny, 3 = Desmos (Graficzny)
    char expr[64] = "";
    int elen = 0;
    double result = 0.0;
    int phys_formula = 0;
    double p_a = 10.0, p_b = 5.0;

    while (1)
    {
        for (int x = 0; x != 128; x++) for (int y = 0; y != 96; y++) sh_draw_glyph(x, y, ' ', 0x00FFFFFF, 0x000A0E1A);
        cu_txt(2, 0, "LOTOS KALKULATOR PRO | [F1] Podstawowy | [F2] Matematyczny | [F3] Fizyczny | [F4] DESMOS Graficzny | [ESC] Wyjscie", 0x00FFFF00, 0x00004488);

        const char* tabs[4] = {"[1] PODSTAWOWY", "[2] MATEMATYCZNY (sin/cos/sqrt/^)", "[3] FIZYCZNY (Wzory)", "[4] DESMOS GRAFICZNY 2D"};
        for (int i = 0; i < 4; i++)
            cu_txt(4 + i * 31, 3, tabs[i], (i == tab) ? 0x00000000 : 0x00CCCCCC, (i == tab) ? 0x0000FF00 : 0x00182438);

        if (tab == 0 || tab == 1)
        {
            cu_txt(6, 8, tab == 0 ? "TRYB PODSTAWOWY (+, -, *, /, nawiasy):" : "TRYB MATEMATYCZNY: sin(x), cos(x), tan(x), sqrt(x), x^y, pi", 0x0000FFFF, 0x000A0E1A);
            for (int x = 6; x < 90; x++) sh_draw_glyph(x, 11, ' ', 0x00FFFFFF, 0x00000000);
            cu_txt(7, 11, expr, 0x00FFFFFF, 0x00000000);
            sh_draw_glyph(7 + elen, 11, '_', 0x0000FF00, 0x00000000);

            cu_txt(6, 15, "WYNIK = ", 0x00FFFF00, 0x000A0E1A);
            cu_print_double(15, 15, result, 0x0000FF00, 0x000A0E1A);
            cu_txt(6, 19, "[ENTER] Oblicz  |  [BACKSPACE] Cofnij  |  [C] Wyczysc", 0x00888888, 0x000A0E1A);
        }
        else if (tab == 2)
        {
            const char* fnames[5] = {
                "1. II Zasada Dynamiki: F = m * a   (A = masa [kg], B = przysp. [m/s^2])",
                "2. Energia Kinetyczna: Ek = 0.5 * m * v^2  (A = masa [kg], B = predkosc [m/s])",
                "3. Prawo Ohma:         U = I * R   (A = natezenie [A], B = opor [Ohm])",
                "4. Predkosc srednia:   v = s / t   (A = droga [m], B = czas [s])",
                "5. Energia spoczynk.:  E = m * c^2 (A = masa [kg], B = c [300000 km/s])"
            };
            cu_txt(6, 8, "KALKULATOR FIZYCZNY ([W/S] Wybierz wzor | [Q/E] Zmien A | [A/D] Zmien B):", 0x0000FFFF, 0x000A0E1A);
            for (int i = 0; i < 5; i++)
                cu_txt(6, 11 + i * 2, fnames[i], (i == phys_formula) ? 0x00FFFF00 : 0x00AAAAAA, (i == phys_formula) ? 0x00224477 : 0x000A0E1A);

cu_txt(6, 23, "Parametr A = ", 0x00FFFFFF, 0x000A0E1A); cu_print_double(20, 23, p_a, 0x0000FFFF, 0x000A0E1A);
cu_txt(6, 25, "Parametr B = ", 0x00FFFFFF, 0x000A0E1A); cu_print_double(20, 25, p_b, 0x0000FFFF, 0x000A0E1A);
double pres = 0.0;
if (phys_formula == 0 || phys_formula == 2) pres = p_a * p_b;
else if (phys_formula == 1) pres = 0.5 * p_a * p_b * p_b;
else if (phys_formula == 3 && p_b != 0.0) pres = p_a / p_b;
else if (phys_formula == 4) pres = p_a * 90000000000.0;
cu_txt(6, 29, "WYNIK FIZYCZNY = ", 0x0000FF00, 0x000A0E1A);
cu_print_double(24, 29, pres, 0x00FFFF00, 0x000A0E1A);
}
char k = 0; while ((k = sh_get_char()) == 0);
if (k == 27) { sh_render_screen(1); return; }
if (k == 0x15) { tab = 0; continue; } // F1
if (k == 0x16) { tab = 1; continue; } // F2
if (k == 0x17) { tab = 2; continue; } // F3
if (k == 0x18) { calc_desmos_mode(); tab = 0; continue; } // F4 -> Desmos!
if (tab == 2)
{
if (k == 'w' || k == 'W' || k == 0x11) phys_formula = (phys_formula + 4) % 5;
if (k == 's' || k == 'S' || k == 0x12) phys_formula = (phys_formula + 1) % 5;
if (k == 'q' || k == 'Q') p_a -= 1.0;
if (k == 'e' || k == 'E') p_a += 1.0;
if (k == 'a' || k == 'A' || k == 0x13) p_b -= 1.0;
if (k == 'd' || k == 'D' || k == 0x14) p_b += 1.0;
}
else
{
if (k == 10 || k == 13) result = cu_eval(expr, 0.0);
else if (k == 8 && elen > 0) expr[--elen] = 0;
else if (k == 'c' || k == 'C') { elen = 0; expr[0] = 0; result = 0.0; }
else if (elen < 60 && k >= 32 && k <= 126) { expr[elen++] = k; expr[elen] = 0; }
}
}
}
#endif
