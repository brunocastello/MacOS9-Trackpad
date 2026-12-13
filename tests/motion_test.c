#include <stdio.h>
#include <string.h>
#include "motion.h"
/* profiles taken from rows of the stage 1 recording */
static int fingers(const char *x)
{
    int d[16] = {0}, i, n, peak, f; const char *p = x;
    for (i = 0; i < 16 && sscanf(p, "%d%n", &d[i], &n) == 1; i++) p += n;
    TpAxis(d, &peak, &f);
    return f;
}
static void frame(unsigned char *r, int x1, int x2, int button)
{
    memset(r, 40, 81); r[80] = button;
    if (x1 >= 0) { r[5 * x1 + 2] = 75; r[1 + 5 * 4] = 75; }          /* X sensor x1 (< 8), Y sensor 4 */
    if (x2 >= 0) r[5 * x2 + 2] = 75;
}
int main(void)
{
    static const struct { const char *p; int want; } t[] = {
        {"0 1 0 1 1 1 5 30 21 2 24 19 2 1 0 0", 2}, {"0 1 1 1 1 1 2 30 48 5 6 10 2 1 0 0", 2},
        {"0 1 0 1 1 1 9 39 11 4 29 10 1 2 1 0", 2}, {"0 1 0 1 1 1 2 20 30 16 28 10 1 0 0 0", 2},
        {"0 1 1 11 3 1 1 0 1 1 1 0 1 1 0 0", 1}, {"0 1 0 1 1 2 15 36 10 1 1 1 1 1 1 0", 1},
        {"0 0 0 1 1 1 1 0 1 0 1 1 25 27 1 0", 1}, {"0 1 1 18 39 4 1 1 0 1 0 1 1 1 1 0", 1},
        {"0 0 0 0 1 0 1 0 0 0 1 0 1 0 0 0", 0}};
    int i, bad = 0, dx, dy; static TpMotion m; unsigned char r[81];
    for (i = 0; i < 9; i++) if (fingers(t[i].p) != t[i].want) { printf("profile %d: got %d want %d\n", i, fingers(t[i].p), t[i].want); bad++; }
    frame(r, -1, -1, 0); TpMotionFrame(&m, r, &dx, &dy);
    for (i = 0; i < 100; i++) { frame(r, 2, 5, 0); TpMotionFrame(&m, r, &dx, &dy); }
    printf("two resting: fingers %d\n", m.fingers);
    for (i = 0; i < 10; i++) { frame(r, 2, -1, 0); TpMotionFrame(&m, r, &dx, &dy); }
    frame(r, 2, -1, 1); TpMotionFrame(&m, r, &dx, &dy);
    printf("second finger lost 80ms before the press: remembered %d\n", m.twoRecently > 0);
    for (i = 0; i < 60; i++) { frame(r, 2, -1, 0); TpMotionFrame(&m, r, &dx, &dy); }
    /* two fingers far apart that land and lift unevenly must still be a secondary click */
    {
        static TpMotion q; int k, clicks = 0, prev = 0, right = 0;
        frame(r, -1, -1, 0); TpMotionFrame(&q, r, &dx, &dy);
        for (k = 0; k < 60; k++) {
            frame(r, -1, -1, 0);
            if (k >= 5 && k < 30) { r[5 * 0 + 2] = k < 9 ? 90 : 75; r[1 + 5 * 4] = 75;
                                    r[5 * 7 + 4] = k < 9 ? 55 : k > 25 ? 55 : 75; }   /* X sensor 15 */
            TpMotionFrame(&q, r, &dx, &dy);
            if (q.click > 0 && !prev) { clicks++; right = q.clickRight; }
            prev = q.click > 0;
        }
        printf("far apart tap: clicks %d right %d\n", clicks, right);
        if (clicks != 1 || !right) bad++;
    }
    /* two fingers sliding: down gives positive lines, up negative, resting and tapping none */
    {
        int dir, k;
        for (dir = -1; dir <= 1; dir++) {
            static TpMotion s; int lines = 0; memset(&s, 0, sizeof s);
            frame(r, -1, -1, 0); TpMotionFrame(&s, r, &dx, &dy);
            for (k = 0; k < 200; k++) {
                int pos = 256 * 4 + dir * (k < 40 ? 0 : (k - 40) * 4);       /* Y sensor, 8.8 fixed */
                int i0 = pos >> 8, frac = pos & 255;
                frame(r, -1, -1, 0);
                r[5 * 1 + 2] = 75; r[5 * 4 + 2] = 75;
                r[1 + 5 * i0] = 40 + 35 * (256 - frac) / 256; r[1 + 5 * (i0 + 1)] = 40 + 35 * frac / 256;
                TpMotionFrame(&s, r, &dx, &dy);
                lines += s.scroll;
                if (k > 40 && (dx || dy)) bad++;
            }
            printf("two fingers, direction %d: lines %d\n", dir, lines);
            if ((dir == 0 && lines != 0) || (dir > 0 && lines < 4) || (dir < 0 && lines > -4)) bad++;
        }
    }
    /* a quick swipe must scroll at once and not click; so must one where a finger flickers */
    {
        int flicker, k, i0, frac, pos;
        for (flicker = 0; flicker <= 1; flicker++) {
            static TpMotion s; int ticks = 0, clicks = 0; memset(&s, 0, sizeof s);
            frame(r, -1, -1, 0); TpMotionFrame(&s, r, &dx, &dy);
            for (k = 0; k < 60; k++) {
                frame(r, -1, -1, 0);
                if (k < 26) {                                       /* about 210 ms on the pad */
                    pos = 256 * 1 + k * 56; i0 = pos >> 8; frac = pos & 255;
                    r[5 * 1 + 2] = 75;
                    if (!(flicker && k % 7 == 6)) r[5 * 4 + 2] = 75;
                    r[1 + 5 * i0] = 40 + 35 * (256 - frac) / 256; r[1 + 5 * (i0 + 1)] = 40 + 35 * frac / 256;
                }
                TpMotionFrame(&s, r, &dx, &dy);
                ticks += s.scroll; clicks += s.click > 0;
            }
            printf("quick swipe%s: ticks %d, clicks %d\n", flicker ? " with a flickering finger" : "", ticks, clicks);
            if (ticks < (flicker ? 15 : 30) || clicks) bad++;
        }
    }
    printf("half a second later: remembered %d; wrong finger counts: %d\n", m.twoRecently > 0, bad);
    return bad != 0;
}
