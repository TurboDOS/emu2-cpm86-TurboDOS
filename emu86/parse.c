// C-function 152, Parse Filename, as PFNFCN of the TurboDOS module CMDINT.
#include "emu86.h"

int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 0x20 : c;
}

enum token
{
    TOK_CHAR,
    TOK_DELIM,
    TOK_EOL // ';' or a control character
};

struct input
{
    uint16_t seg, pos;
    uint16_t delim; // address of the first delimiter
    int seen;
    uint8_t c;
};

static enum token next_char(struct input *in)
{
    uint8_t c = memory[(PARA(in->seg) + in->pos) & 0xFFFFF];
    in->c = upper(c);
    if(c > ' ' && c != ';' && c != '=' && c != ',' && c != '\\')
    {
        in->pos++;
        return TOK_CHAR;
    }
    if(!in->seen)
    {
        in->seen = 1;
        in->delim = in->pos;
    }
    in->pos++;
    return c == ';' || c < ' ' ? TOK_EOL : TOK_DELIM;
}

// Copies a name of up to max characters.  Returns how many were read; stops
// after a delimiter, ':' or '.', which is then in in->c.
static unsigned copy_field(struct input *in, uint8_t *dst, unsigned max, enum token *why)
{
    memset(dst, ' ', max);
    for(unsigned n = 0; n < max; n++)
    {
        *why = next_char(in);
        if(*why != TOK_CHAR || in->c == ':' || in->c == '.')
            return n;
        if(in->c == '*')
        {
            memset(dst + n, '?', max - n);
            return max;
        }
        dst[n] = in->c;
    }
    return max;
}

// A user number, a drive or both, in any order: uu: d: uud: duu:
static int parse_prefix(const uint8_t *name, unsigned len, uint8_t *fcb)
{
    int in_number = 0;
    if(!len)
        return 0;
    for(unsigned i = 0; i < len; i++)
    {
        uint8_t c = name[i];
        if(c >= '0' && c <= '9')
        {
            if(fcb[15] && !in_number)
                return 0;
            unsigned user = fcb[13] * 10 + (c - '0');
            if(user > 31)
                return 0;
            in_number = 1;
            fcb[13] = user;
            fcb[15] = 0xFF;
        }
        else if(c >= 'A' && c <= 'P' && !fcb[0])
        {
            in_number = 0;
            fcb[0] = c - 'A' + 1;
        }
        else
            return 0;
    }
    return 1;
}

// Returns 1 for a name, 0 for an error.
static int parse_spec(struct input *in, uint8_t *fcb, enum token *why)
{
    unsigned n;
    for(;;)
    {
        n = copy_field(in, fcb + 1, 8, why);
        if(*why != TOK_CHAR)
            return 1;
        if(n < 8 && in->c == ':')
        {
            if(!parse_prefix(fcb + 1, n, fcb))
                return 0;
            continue;
        }
        break;
    }
    if(n == 8)
    {
        *why = next_char(in);
        if(*why != TOK_CHAR)
            return 1;
        if(in->c != '.')
            return 0; // name too long
    }
    n = copy_field(in, fcb + 9, 3, why);
    if(*why != TOK_CHAR)
        return 1;
    if(n < 3)
        return 0; // ':' or '.' in the type
    *why = next_char(in);
    return *why != TOK_CHAR;
}

uint16_t parse_name(uint16_t seg, uint16_t str, uint16_t fcb_off, uint16_t *end)
{
    struct input in = {seg, str, 0, 0, 0};
    enum token why = TOK_CHAR;
    uint8_t fcb[16] = {0};
    memset(fcb + 1, ' ', 11);
    seg_put(seg, fcb_off, fcb, 16);
    while(memory[(PARA(seg) + in.pos) & 0xFFFFF] == ' ')
        in.pos++;

    int ok = parse_spec(&in, fcb, &why);
    *end = in.delim;
    if(!ok)
        return 0xFFFF;
    seg_put(seg, fcb_off, fcb, 16);
    // After blanks, another delimiter counts, or else the first blank.
    uint16_t delim = in.pos - 1;
    while(why == TOK_DELIM && in.c == ' ')
    {
        why = next_char(&in);
        if(why == TOK_CHAR)
            return delim;
    }
    if(why == TOK_EOL)
        return 0;
    return in.pos - 1;
}
