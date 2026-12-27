else if (string_equals(op, "PUSH") && tok_cnt == 2)
{
    if (!emit_push_arg(tokens[1])) { const char* e = "Zly arg w PUSH"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "POP") && tok_cnt == 2)
{
    int reg = lasm_parse_reg(tokens[1]);
    if (reg == -1) { const char* e = "Oczekiwano rejestru w POP"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_u8(0x58 + reg);
}
else if (string_equals(op, "CALL") && tok_cnt == 2)
{
    emit_u8(0xE8);
    if (fixup_cnt < 128)
    {
        fixups[fixup_cnt].patch_offset = lasm_code_len;
        for (int i = 0; i < 24; i++) fixups[fixup_cnt].target[i] = tokens[1][i];
        fixup_cnt++;
    }
    emit_u32(0);
}
else if (string_equals(op, "MUL") && tok_cnt == 2)
{
    int reg = lasm_parse_reg(tokens[1]);
    if (reg == -1) { const char* e = "Oczekiwano rejestru w MUL"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_u8(0xF7); emit_u8(0xE0 | reg);
}
else if (string_equals(op, "DIV") && tok_cnt == 2)
{
    int reg = lasm_parse_reg(tokens[1]);
    if (reg == -1) { const char* e = "Oczekiwano rejestru w DIV"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_u8(0x31); emit_u8(0xD2);
    emit_u8(0xF7); emit_u8(0xF0 | reg);
}
else if (string_equals(op, "AND") && tok_cnt == 3)
{
    int dst = lasm_parse_reg(tokens[1]), src = lasm_parse_reg(tokens[2]), ok = 0, imm = lasm_parse_imm(tokens[2], &ok);
    if (dst != -1 && src != -1) { emit_u8(0x21); emit_u8(0xC0 | (src << 3) | dst); }
    else if (dst != -1 && ok)   { emit_u8(0x81); emit_u8(0xE0 | dst); emit_u32((unsigned int)imm); }
    else { const char* e = "Blad w AND"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "OR") && tok_cnt == 3)
{
    int dst = lasm_parse_reg(tokens[1]), src = lasm_parse_reg(tokens[2]), ok = 0, imm = lasm_parse_imm(tokens[2], &ok);
    if (dst != -1 && src != -1) { emit_u8(0x09); emit_u8(0xC0 | (src << 3) | dst); }
    else if (dst != -1 && ok)   { emit_u8(0x81); emit_u8(0xC8 | dst); emit_u32((unsigned int)imm); }
    else { const char* e = "Blad w OR"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "XOR") && tok_cnt == 3)
{
    int dst = lasm_parse_reg(tokens[1]), src = lasm_parse_reg(tokens[2]), ok = 0, imm = lasm_parse_imm(tokens[2], &ok);
    if (dst != -1 && src != -1) { emit_u8(0x31); emit_u8(0xC0 | (src << 3) | dst); }
    else if (dst != -1 && ok)   { emit_u8(0x81); emit_u8(0xF0 | dst); emit_u32((unsigned int)imm); }
    else { const char* e = "Blad w XOR"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "SHL") && tok_cnt == 3)
{
    int dst = lasm_parse_reg(tokens[1]), ok = 0, imm = lasm_parse_imm(tokens[2], &ok);
    if (dst != -1 && ok) { emit_u8(0xC1); emit_u8(0xE0 | dst); emit_u8((unsigned char)(imm & 0x1F)); }
    else { const char* e = "Blad w SHL"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "SHR") && tok_cnt == 3)
{
    int dst = lasm_parse_reg(tokens[1]), ok = 0, imm = lasm_parse_imm(tokens[2], &ok);
    if (dst != -1 && ok) { emit_u8(0xC1); emit_u8(0xE8 | dst); emit_u8((unsigned char)(imm & 0x1F)); }
    else { const char* e = "Blad w SHR"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
}
else if (string_equals(op, "ENGINIT") && tok_cnt == 2)
{
    if (!emit_push_arg(tokens[1])) { const char* e = "Zly arg w ENGINIT"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_call_func((void*)engine_init_map); emit_u8(0x83); emit_u8(0xC4); emit_u8(4);
}
else if (string_equals(op, "ENGTILE") && tok_cnt == 7)
{
    if (!emit_push_arg(tokens[6]) || !emit_push_arg(tokens[5]) || !emit_push_arg(tokens[4]) ||
        !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
    { const char* e = "Zly arg w ENGTILE"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_call_func((void*)engine_set_tile); emit_u8(0x83); emit_u8(0xC4); emit_u8(24);
}
else if (string_equals(op, "ENGBOX") && tok_cnt == 9)
{
    if (!emit_push_arg(tokens[8]) || !emit_push_arg(tokens[7]) || !emit_push_arg(tokens[6]) || !emit_push_arg(tokens[5]) ||
        !emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
    { const char* e = "Zly arg w ENGBOX"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_call_func((void*)engine_draw_box); emit_u8(0x83); emit_u8(0xC4); emit_u8(32);
}
else if (string_equals(op, "ENGFLIP") && tok_cnt == 1)
{
    emit_call_func((void*)scnconsole);
}
else if (string_equals(op, "TEXCLS") && tok_cnt == 2)
{
    if (!emit_push_arg(tokens[1])) { const char* e = "Zly arg w TEXCLS"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
    emit_call_func((void*)tex2d_cls); emit_u8(0x83); emit_u8(0xC4); emit_u8(4);
}
else if (string_equals(op, "TEXNEW") && tok_cnt == 4)
{
    if (!emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly arg w TEXNEW"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_new_texture); emit_u8(0x83); emit_u8(0xC4); emit_u8(12);
}
else if (string_equals(op, "TEXPXL") && tok_cnt == 5)
{
if (!emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly arg w TEXPXL"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_set_texel); emit_u8(0x83); emit_u8(0xC4); emit_u8(16);
}
else if (string_equals(op, "TEXBLIT") && tok_cnt == 4)
{
if (!emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly arg w TEXBLIT"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_blit); emit_u8(0x83); emit_u8(0xC4); emit_u8(12);
}
else if (string_equals(op, "TEXRECT") && tok_cnt == 6)
{
if (!emit_push_arg(tokens[5]) || !emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]) || !emit_push_arg(tokens[1]))
{ const char* e = "Zly arg w TEXRECT"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_rect); emit_u8(0x83); emit_u8(0xC4); emit_u8(20);
}
else if (string_equals(op, "TEXHIT") && tok_cnt == 10)
{
int dst = lasm_parse_reg(tokens[1]);
if (dst == -1 || !emit_push_arg(tokens[9]) || !emit_push_arg(tokens[8]) || !emit_push_arg(tokens[7]) || !emit_push_arg(tokens[6]) ||
!emit_push_arg(tokens[5]) || !emit_push_arg(tokens[4]) || !emit_push_arg(tokens[3]) || !emit_push_arg(tokens[2]))
{ const char* e = "Zly arg w TEXHIT"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_collide_rect); emit_u8(0x83); emit_u8(0xC4); emit_u8(32);
if (dst != 0) { emit_u8(0x89); emit_u8(0xC0 | dst); }
}
else if (string_equals(op, "TEXKEY") && tok_cnt == 2)
{
int dst = lasm_parse_reg(tokens[1]);
if (dst == -1) { const char* e = "Oczekiwano rejestru w TEXKEY"; for(int i=0;e[i];i++) err_msg[i]=e[i]; return line_idx + 1; }
emit_call_func((void*)tex2d_poll_key);
if (dst != 0) { emit_u8(0x89); emit_u8(0xC0 | dst); }
}
