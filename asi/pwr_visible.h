/* pwr_visible.h - which water surfaces are really in view (included by pwr_core.c, used by pwr_select.h and pwr_ssr.h).
 * The game asks for a mirror for every water volume inside the view cone, also behind hills and walls: on a ride the mirror was drawn 110 m above
 * the river with a mountain in between. The render thread counts on the graphics card, against the depth buffer, how many of 57600 rays reach each
 * surface (vis_cs), reads the counts back some frames later without waiting, and the main thread draws the mirror only for water seen lately.
 * No count (no compute shader, water just came into view): the water counts as visible. */
#define VIS_N 8
#define VIS_ON 12      /* rays needed to become visible (0.02 % of the picture) and to stay visible */
#define VIS_KEEP 4
#define VIS_HOLD 700   /* ms a surface stays visible after the last ray, so that trees passing by do not switch it */
#define VIS_FRESH 400  /* ms a count is worth something */
typedef struct { float h, lo[2], hi[2]; } VisBox;
typedef struct { float cam[3]; int n; LONG frame; VisBox b[VIS_N]; } VisIn;
static VisIn g_vis_in[2]; static volatile LONG g_vis_cur;                              /* main thread -> render thread */
static struct { volatile float h; volatile DWORD seen, checked; volatile LONG count, frame; } g_vis_t[16]; static volatile LONG g_vis_n;   /* render thread -> main thread */
static int g_hidden, g_vis_back; static volatile LONG g_vis_skip; static LONG g_vis_from;   /* g_vis_back: the next mirror is the first after a hidden spell; g_vis_from: counts of older frames say nothing (camera jump) */
static int vis_same(float a, float b) { return a - b <= 0.02f && b - a <= 0.02f; }   /* like the choice of the level */
static DWORD vis_ms(void) { DWORD t = GetTickCount(); return t ? t : 1; }
/* render thread */
static void vis_result(float h, LONG count, LONG frame)
{
    int i, k = -1; DWORD now = vis_ms();
    for (i = 0; i < 16; i++) if (g_vis_t[i].checked && vis_same(g_vis_t[i].h, h)) { k = i; break; }
    if (k < 0) { for (i = 0, k = 0; i < 16; i++) if (now - g_vis_t[i].checked > now - g_vis_t[k].checked) k = i; g_vis_t[k].checked = 0; g_vis_t[k].seen = 0; g_vis_t[k].count = 0; g_vis_t[k].h = h; }
    if (count >= (g_vis_t[k].seen ? VIS_KEEP : VIS_ON)) g_vis_t[k].seen = now; else if (g_vis_t[k].seen && now - g_vis_t[k].seen > VIS_HOLD) g_vis_t[k].seen = 0;
    { LONG c = g_vis_t[k].count, d = c - c / 16 - (c > 0); g_vis_t[k].count = count > d ? count : d; }   /* falls slowly: leaves in front of the water */
    g_vis_t[k].frame = frame; g_vis_t[k].checked = now; InterlockedIncrement(&g_vis_n);
}
/* main thread: rays that reach this water, 0 = counted lately and not in view, 1 = not known: visible, but no reason to leave another water */
static int vis_seen(float h)
{
    int i; DWORD now = vis_ms();
    if (S.skip) for (i = 0; i < 16; i++) { DWORD c = g_vis_t[i].checked; if (c && vis_same(g_vis_t[i].h, h) && now - c < VIS_FRESH) { if (g_vis_t[i].frame - g_vis_from < 0) return 1; return g_vis_t[i].seen ? g_vis_t[i].count + 1 : 0; } }
    return 1;
}
