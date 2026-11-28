/*
 * scroll.c -- QOL-12: Shift held speeds up the camera's held scroll.  Included by qol.c,
 * after rebind.c (it reads the parsed key map through rebind.c's helpers).
 *
 *   [QOL]
 *   ShiftScroll = 2        ; the factor while Shift is held; 1 is off (stock)
 *
 * Two parts, both on the player's machine only (no command changes, nothing is sent):
 *
 * - The speed.  cOverViewImp::mCheckCameraPan's last step, reached when the scroll keys or
 *   the screen's edge want a pan, loads SCROLL_ACCELERATION and multiplies it by the
 *   held-scroll ramp and the frame's time.  Its `fild dword [SCROLL_ACCELERATION]` becomes
 *   `call sb_stub; nop`: the stub loads the same value and multiplies it by g_sbMul, which
 *   sb_update makes ShiftScroll while Shift is held and 1 otherwise.  The ramp itself, its
 *   ceiling and RTS_CFG.h are left as they are.
 *
 * - The keys.  Every scroll_* chord of stock's Input.map wants Shift up (`- keyboard
 *   Shift`), so with Shift held the keys did not scroll at all.  In the parsed key map
 *   (rebind.c's comment has the layout) each scroll_* map's Shift-up key is overwritten with
 *   a copy of its Control-up key: the chord keeps its key and Control and Alt up, and no
 *   longer asks anything of Shift.  Put back when ShiftScroll goes to 1.  Input.map is
 *   never written.  A map that another control shares (stock's S is stop and scroll_down,
 *   A attack, D load_dilithium: one chord, one map) answers Shift too; with the grid's keys
 *   on those bar keys do nothing, and the log names every control the change reaches.
 */

#define SB_MAX_HITS 16

static const char *const k_sbControls[4] = { "scroll_up", "scroll_down", "scroll_left", "scroll_right" };

typedef struct { int map, key; DWORD a, b, toA, toB; } SbHit;

static int    g_rdySb, g_sbOk;
float         g_sbMul = 1.0f;       /* what the stub multiplies by this step */
static float  g_sbFactor = 1.0f;    /* ShiftScroll; 1 is off */
static int    g_sbOn;               /* g_sbFactor is not 1 */
static int    g_sbKeysOn = -1;      /* the key map's state: 1 changed, 0 stock, -1 not yet */
static SbHit  g_sbHits[SB_MAX_HITS];
static int    g_sbNHits;

__declspec(dllimport) short __stdcall GetAsyncKeyState(int);

/* The held key of the one-key control `name` (stock's `shift { + keyboard Shift }`,
 * `control { + keyboard Control }`), its two words in *a, *b; 0 if not found. */
static int sb_modifier(const char *name, DWORD *a, DWORD *b)
{
    void *cell = rb_cell(name);
    int   i, k, n = rb_nmaps();
    if (!cell) return 0;
    for (i = 0; i < n; i++) {
        BYTE *map = rb_map(i);
        if (*(void **)(map + QOL_F_RB_MAP_CELL) != cell) continue;
        for (k = 0; k < rb_nkeys(map); k++) {
            BYTE *kp = rb_keyp(map, k);
            if (!kp[8]) continue;
            *a = *(DWORD *)kp;
            *b = *(DWORD *)(kp + 4);
            return 1;
        }
    }
    return 0;
}

/* Logs the controls that share map `i` with a scroll control (the map's cell is theirs too). */
static void sb_log_sharers(BYTE *map, const char *scroll)
{
    BYTE *base = *(BYTE **)a2e_addr(QOL_S_RB_FIELDS);
    int   n = *(int *)a2e_addr(QOL_S_RB_N_FIELDS), i;
    void *cell = *(void **)(map + QOL_F_RB_MAP_CELL);
    char  m[200];
    if (!base) return;
    for (i = 0; i < n; i++) {
        BYTE *d = base + i * QOL_V_RB_FIELD_STRIDE;
        if (*(void **)(d + QOL_F_RB_FIELD_CELL) != cell || rb_same(scroll, (const char *)d, s_len(scroll))) continue;
        m[0] = 0;
        s_cat(m, "scroll: ");
        s_cat(m, (const char *)d);
        s_cat(m, " shares that chord, so it answers with Shift held too");
        logline(m);
    }
}

static void sb_keys_apply(void)
{
    DWORD sa, sb, ca, cb;
    int   c, i, k, n = rb_nmaps(), done = 0;
    char  m[200];
    g_sbNHits = 0;
    if (!sb_modifier("shift", &sa, &sb) || !sb_modifier("control", &ca, &cb)) {
        logline("scroll: no shift or control in the key map: the scroll keys keep wanting Shift up");
        return;
    }
    for (c = 0; c < 4; c++) {
        void *cell = rb_cell(k_sbControls[c]);
        if (!cell) continue;
        for (i = 0; i < n; i++) {
            BYTE *map = rb_map(i), *shiftUp = NULLPTR;
            int   ctrlUp = 0, sk = -1;
            if (*(void **)(map + QOL_F_RB_MAP_CELL) != cell) continue;
            for (k = 0; k < rb_nkeys(map); k++) {
                BYTE *kp = rb_keyp(map, k);
                if (kp[8]) continue;
                if (*(DWORD *)kp == sa && *(DWORD *)(kp + 4) == sb) { shiftUp = kp; sk = k; }
                if (*(DWORD *)kp == ca && *(DWORD *)(kp + 4) == cb) ctrlUp = 1;
            }
            if (!shiftUp || !ctrlUp || g_sbNHits >= SB_MAX_HITS) continue;
            *(volatile DWORD *)shiftUp = ca;
            *(volatile DWORD *)(shiftUp + 4) = cb;
            g_sbHits[g_sbNHits].map = i;
            g_sbHits[g_sbNHits].key = sk;
            g_sbHits[g_sbNHits].a = sa;
            g_sbHits[g_sbNHits].b = sb;
            g_sbHits[g_sbNHits].toA = ca;
            g_sbHits[g_sbNHits].toB = cb;
            g_sbNHits++;
            done++;
            m[0] = 0;
            s_cat(m, "scroll: ");
            s_cat(m, k_sbControls[c]);
            s_cat(m, " scrolls with Shift held (map ");
            s_num(m, i);
            s_cat(m, ")");
            logline(m);
            sb_log_sharers(map, k_sbControls[c]);
        }
    }
    if (!done) logline("scroll: no scroll chord wants Shift up (Input.map changed?): nothing to change");
}

static void sb_keys_revert(void)
{
    int h, n = rb_nmaps();
    for (h = 0; h < g_sbNHits; h++) {
        SbHit *x = &g_sbHits[h];
        if (x->map < n) {
            BYTE *kp = rb_keyp(rb_map(x->map), x->key);
            if (*(DWORD *)kp == x->toA && *(DWORD *)(kp + 4) == x->toB) {
                *(volatile DWORD *)kp = x->a;
                *(volatile DWORD *)(kp + 4) = x->b;
            }
        }
    }
    if (g_sbNHits) logline("scroll: the scroll keys want Shift up again (stock)");
    g_sbNHits = 0;
}

/* The key map follows the setting, once per change.  The map is parsed in InputInit, after
 * this plugin loads, so the first call that finds it filled applies the change. */
static void sb_follow(void)
{
    int on;
    if (!g_sbOk) return;
    on = g_sbOn;
    if (on == g_sbKeysOn) return;
    if (on && (!*(BYTE **)a2e_addr(QOL_S_RB_MAPS) || rb_nmaps() <= 0 || !rb_cell("shift"))) return;
    if (on) sb_keys_apply(); else sb_keys_revert();
    g_sbKeysOn = on;
}

/* The stub's call, every scrolling step: the key map once, and this step's factor.  The x87
 * stack holds the game's values here, so this compares no floats (a copy is one slot). */
void __cdecl sb_update(void)
{
    sb_follow();
    if (g_sbOn && (GetAsyncKeyState(0x10) & 0x8000)) g_sbMul = g_sbFactor;   /* VK_SHIFT */
    else g_sbMul = 1.0f;
}

/* Stands in for `fild dword [SCROLL_ACCELERATION]`, reached by call: pushes the same value
 * times g_sbMul.  Every register and the flags are kept; the x87 stack holds two values
 * below it here (the pan's x and y), so sb_update has room. */
__attribute__((naked)) void sb_stub(void)
{
    __asm__ __volatile__(
        "pushal\n\t"
        "pushfl\n\t"
        "call _sb_update\n\t"
        "popfl\n\t"
        "popal\n\t"
        "pushl %eax\n\t"
        "movl _a2s_qol_scroll_accel, %eax\n\t"
        "fildl (%eax)\n\t"
        "popl %eax\n\t"
        "fmuls _g_sbMul\n\t"
        "ret\n\t");
}

/* The factor for a value as written: 1 (off) for 1 and for what is not a number,
 * otherwise 1.25 to 8. */
static float sb_factor(const char *val)
{
    float f = s_parse(val);
    if (f < 1.001f) return 1.0f;
    if (f < 1.25f) f = 1.25f;
    if (f > 8.0f) f = 8.0f;
    return f;
}

static int patch_scroll(void)
{
    if (!g_rdySb) return 0;
    return a2_write_call(a2e_addr(QOL_S_SB_SITE), sb_stub, 6);   /* call sb_stub; nop */
}

/* ShiftScroll read again (start and QOL_SettingsChanged); the key map follows at the next
 * scrolling step or bar step.  Returns 1 if the factor changed. */
static int scroll_settings(char *val, int n)
{
    float f;
    a2_set_str(&g_ini, QOL_ROW_SHIFTSCROLL, val, n);
    f = sb_factor(val);
    if (f == g_sbFactor) return 0;
    g_sbFactor = f;
    g_sbOn = f != 1.0f;
    sb_follow();
    return 1;
}
