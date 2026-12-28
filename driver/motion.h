/* Turns one raw trackpad report into relative pointer counts. Plain C with no Mac headers, so the same
 * code can be run on the host against a recorded log. Integer only: it runs at interrupt level.
 *
 * Report layout for this sensor ("geyser 1") from Linux drivers/input/mouse/appletouch.c: 16 X and 16 Y
 * sensor slots (this pad uses 16 by 9), button in bit 0 of the last byte. */
#ifndef TP_MOTION_H
#define TP_MOTION_H

#define TPM_N        16
#define TPM_NOISE    3          /* subtracted from every sensor; recorded idle noise is 1 */
#define TPM_TOUCH    10         /* peak that starts a touch */
#define TPM_HOLD     7          /* peak that keeps it */
#define TPM_FINGER   8          /* lowest reading that can be a finger */
#define TPM_VALLEY   5          /* a dip this deep between two rises separates two fingers */
#define TPM_LATCH    40         /* reports (about 1/3 s) two fingers are remembered for a button press */
#define TPM_PITCH    64         /* position units between two sensors, both axes */
#define TPM_SUB      16         /* fixed point: sixteenths of a unit */
#define TPM_DEAD     (2 * TPM_SUB)  /* jitter band around a resting finger */
#define TPM_DELAY    3          /* reports held back, so the lift-off jerk is never sent */
#define TPM_SETTLE   4          /* reports ignored while a finger lands */
#define TPM_TAPMAX   22         /* reports: a touch this short (about 180 ms) can be a tap */
#define TPM_TAPMOVE  48         /* position units a tapping finger may wander */
#define TPM_TAPMAX2  30         /* two fingers land and lift further apart in time (250 ms) */
#define TPM_CLICK    8          /* reports the button stays down for a tap */
#define TPM_DRAGWAIT 30         /* with tap-and-drag: reports to wait for the finger to come back */
#define TPM_REUP     4          /* reports the button is up between the two clicks of a double tap */
#define TPM_SCROLLGO 64         /* position units of travel that start a scroll at once... */
#define TPM_SCROLLGO2 32        /* ...or after the tap window, when it can no longer be a tap */
#define TPM_GAP      12         /* reports a second finger may go unseen before the scroll forgets it */
#define TPM_JUMP     48         /* more than this in one report is not finger movement */
#define TPM_FAST     8          /* movement per report above this counts double */
#define TPM_LINE     8          /* position units per scroll tick */
#define TPM_STILL    1000       /* reports (about 8 s) without any change over more than a finger: the resting level is wrong */
#define TPM_MANY     10         /* sensors of both axes; a resting finger is on about 5 */
#define TPM_WIDE     60         /* reports (half a second) with nearly the whole pad touched: the same */
#define TPM_WIDEX    12         /* of 16 X sensors */
#define TPM_WIDEY    7          /* of 9 Y sensors */

typedef struct {
    int started, frame, touching, have, age, fingers;
    unsigned char base[2 * TPM_N];
    long filtX, filtY, anchorX, anchorY, lastX, lastY, remX, remY;
    long qx[TPM_DELAY], qy[TPM_DELAY];
    int qi;
    int tapFrames, tapBad, click;       /* click > 0: a tap is holding the button down */
    int tapFingers, clickRight;         /* two-finger taps are the secondary click */
    int twoRecently;                    /* counts down after two fingers were last seen */
    long tapX, tapY;
    int scroll, scrolling, twoAge;      /* scroll: lines this report, positive = fingers moved down */
    long scrollFilt, scrollRef, travel;
    int scrollFingers, gap;
    int dragOn;                         /* set by the driver: tap, touch again and move */
    int hold, dragging, again;          /* button held after a tap; dragging; second click pending */
    int button;                         /* what tapping wants of the button now */
    int still, wide, relevels;          /* the resting level was wrong and was taken again */
    unsigned char ref[2 * TPM_N], levelWas[2 * TPM_N], levelNow[2 * TPM_N];
} TpMotion;

/* Two fingers moving up or down. The movement is counted from the start, so a quick swipe is not lost,
 * and once scrolling it goes on until every finger is lifted. */
static void TpScroll(TpMotion *m, long y, int button)
{
    long step, go;

    m->scroll = 0;
    if (!m->touching || button) {
        m->scrolling = m->twoAge = m->scrollFingers = 0;
        m->travel = 0;
        return;
    }
    if (m->fingers == 2) m->gap = 0;
    else if (!m->scrolling) {
        if (m->twoAge && ++m->gap > TPM_GAP) { m->twoAge = 0; m->travel = 0; }
        m->scrollFingers = 0;
        return;
    }
    if (m->twoAge <= TPM_TAPMAX2) m->twoAge++;
    if (m->fingers != m->scrollFingers) {           /* the centre jumps when a finger comes or goes */
        m->scrollFingers = m->fingers;
        m->scrollFilt = m->scrollRef = y;
        return;
    }
    m->scrollFilt = (m->scrollFilt + y) / 2;
    step = m->scrollFilt - m->scrollRef;
    m->scrollRef = m->scrollFilt;
    if (m->twoAge <= TPM_SETTLE || step > TPM_JUMP * TPM_SUB || step < -TPM_JUMP * TPM_SUB) return;
    if (step > TPM_FAST * TPM_SUB || step < -TPM_FAST * TPM_SUB) step *= 2;
    m->travel += step;
    go = (long)(m->twoAge > TPM_TAPMAX2 ? TPM_SCROLLGO2 : TPM_SCROLLGO) * TPM_SUB;
    if (!m->scrolling && (m->travel > go || m->travel < -go)) m->scrolling = 1;
    if (!m->scrolling) return;
    m->scroll = (int)(m->travel / (TPM_LINE * TPM_SUB));
    m->travel -= (long)m->scroll * TPM_LINE * TPM_SUB;
}

static void TpAxes(const unsigned char *d, unsigned char *v)
{
    int i;
    for (i = 0; i < 8; i++) {
        v[i] = d[5 * i + 2];
        v[i + 8] = d[5 * i + 4];
        v[TPM_N + i] = d[5 * i + 1];
        v[TPM_N + i + 8] = d[5 * i + 3];
    }
}

/* Weighted position (in TPM_SUB units), peak and number of separate fingers on one axis. */
static long TpAxis(const int *delta, int *peak, int *fingers)
{
    long sum = 0, weighted = 0;
    int i, up = 0, high = 0, low = 0;
    *peak = 0;
    *fingers = 0;
    for (i = 0; i < TPM_N; i++) {
        int v = delta[i];
        if (v > *peak) *peak = v;
        /* count rises: one finger rises once, two close fingers rise, dip and rise again */
        if (up) {
            if (v > high) high = v;
            else if (high - v >= TPM_VALLEY) { up = 0; low = v; }
        } else {
            if (v < low) low = v;
            if (v >= TPM_FINGER && v - low >= TPM_VALLEY) { (*fingers)++; up = 1; high = v; }
        }
        if (v > TPM_NOISE) {
            sum += v - TPM_NOISE;
            weighted += (long)(v - TPM_NOISE) * i;
        }
    }
    return sum ? weighted * (TPM_PITCH * TPM_SUB) / sum : 0;
}

/* The resting level falls at once but rises only while nothing touches. If it was learned too low (the lid closed over the
 * pad with the Mac awake can do that), an empty pad reads as a finger that never lifts. True if it was taken again. */
static int TpRelevel(TpMotion *m, const unsigned char *v, const int *delta, int button)
{
    int i, x = 0, y = 0, same = 1;
    if (!m->touching || button || m->dragging) { m->still = m->wide = 0; return 0; }
    for (i = 0; i < 2 * TPM_N; i++) {
        int diff = (signed char)(v[i] - m->ref[i]);
        if (diff > 2 || diff < -2) same = 0;
        if (delta[i] >= TPM_HOLD) { if (i < TPM_N) x++; else y++; }
    }
    if (same && x + y >= TPM_MANY) m->still++;
    else {
        m->still = 0;
        for (i = 0; i < 2 * TPM_N; i++) m->ref[i] = v[i];
    }
    m->wide = x >= TPM_WIDEX && y >= TPM_WIDEY ? m->wide + 1 : 0;
    if (m->still < TPM_STILL && m->wide < TPM_WIDE) return 0;
    for (i = 0; i < 2 * TPM_N; i++) {
        m->levelWas[i] = m->base[i];
        m->levelNow[i] = m->base[i] = v[i];
    }
    m->still = m->wide = 0;
    m->relevels++;
    return 1;
}

static long TpFollow(long anchor, long pos)
{
    if (pos > anchor + TPM_DEAD) return pos - TPM_DEAD;
    if (pos < anchor - TPM_DEAD) return pos + TPM_DEAD;
    return anchor;
}

/* d is one 81 byte report. Sets *dx and *dy, in position units, for the pointer. */
static void TpMotionFrame(TpMotion *m, const unsigned char *d, int *dx, int *dy)
{
    unsigned char v[2 * TPM_N];
    int delta[2 * TPM_N];
    int i, peakX, peakY, fx, fy, need, was;
    long x, y, outX = 0, outY = 0;

    *dx = *dy = 0;
    TpAxes(d, v);
    if (!m->started) {
        m->started = 1;
        for (i = 0; i < 2 * TPM_N; i++) m->base[i] = v[i];
    }
    m->frame++;
    for (i = 0; i < 2 * TPM_N; i++) {
        int diff = (signed char)(v[i] - m->base[i]);        /* readings wrap around */
        if (diff < 0) { m->base[i] = v[i]; diff = 0; }
        else if (diff > 0 && !m->touching && (m->frame & 15) == 0) m->base[i]++;  /* slow drift */
        delta[i] = diff;
    }
    x = TpAxis(delta, &peakX, &fx);
    y = TpAxis(delta + TPM_N, &peakY, &fy);

    was = m->touching;
    need = was ? TPM_HOLD : TPM_TOUCH;
    m->touching = peakX >= need && peakY >= need;
    if (TpRelevel(m, v, delta, d[80] & 1)) m->touching = 0;
    m->fingers = m->touching ? (fx > fy ? fx : fy) : 0;

    if (m->fingers >= 2) m->twoRecently = TPM_LATCH;
    else if (!m->touching) m->twoRecently = 0;
    else if (m->twoRecently > 0) m->twoRecently--;

    /* Tap to click: briefly, without wandering and without the real button. Fingers rarely land or lift
     * together, so wandering is only judged while all of them are down. */
    if (m->click > 0) m->click--;
    if (m->touching) {
        long limit = (long)TPM_TAPMOVE * TPM_SUB;
        if (!was) { m->tapFrames = 0; m->tapBad = 0; m->tapFingers = 0; }
        if (m->tapFrames <= TPM_TAPMAX2) m->tapFrames++;
        if (d[80] & 1) m->tapBad = 1;
        if (m->fingers > m->tapFingers) { m->tapFingers = m->fingers; m->tapX = x; m->tapY = y; }
        else if (m->tapFrames <= 2) { m->tapX = x; m->tapY = y; }
        else if (m->tapFingers == 1) {
            /* Not judged for two: the point between them jumps with each one's pressure. */
            if (x - m->tapX > limit || m->tapX - x > limit || y - m->tapY > limit || m->tapY - y > limit)
                m->tapBad = 1;
        }
    } else if (was && !m->tapBad && !m->scrolling && m->tapFrames >= 2 &&
               m->tapFrames <= (m->tapFingers > 1 ? TPM_TAPMAX2 : TPM_TAPMAX)) {
        m->clickRight = m->tapFingers > 1;
        if (m->dragging) m->again = TPM_REUP + 1;   /* tap, tap: let go, then click once more */
        else if (m->dragOn && m->tapFingers == 1) m->hold = TPM_DRAGWAIT;
        else m->click = TPM_CLICK;
    }
    if (m->touching && m->hold > 0) { m->dragging = 1; m->hold = 0; }   /* the finger came back */
    if (!m->touching) m->dragging = 0;
    if (m->hold > 0 && !(was && !m->touching)) m->hold--;
    if (m->again > 0 && !m->dragging && --m->again == 0) m->click = TPM_CLICK;
    m->button = m->click > 0 || m->hold > 0 || m->dragging;

    TpScroll(m, y, d[80] & 1);

    if (m->fingers != 1 || m->scrolling) {                  /* nothing, two, or scrolling: hold still */
        m->have = 0;
        return;
    }
    if (!m->have) {
        m->have = 1;
        m->age = 0;
        m->qi = 0;
        m->filtX = m->anchorX = m->lastX = x;
        m->filtY = m->anchorY = m->lastY = y;
        for (i = 0; i < TPM_DELAY; i++) m->qx[i] = m->qy[i] = 0;
        return;
    }
    m->age++;
    m->filtX = (3 * m->filtX + x) / 4;
    m->filtY = (3 * m->filtY + y) / 4;
    m->anchorX = TpFollow(m->anchorX, m->filtX);
    m->anchorY = TpFollow(m->anchorY, m->filtY);

    outX = m->qx[m->qi];
    outY = m->qy[m->qi];
    m->qx[m->qi] = m->age > TPM_SETTLE ? m->anchorX - m->lastX : 0;
    m->qy[m->qi] = m->age > TPM_SETTLE ? m->anchorY - m->lastY : 0;
    m->qi = (m->qi + 1) % TPM_DELAY;
    m->lastX = m->anchorX;
    m->lastY = m->anchorY;

    m->remX += outX;
    m->remY += outY;
    *dx = (int)(m->remX / TPM_SUB);
    *dy = (int)(m->remY / TPM_SUB);
    m->remX -= (long)*dx * TPM_SUB;
    m->remY -= (long)*dy * TPM_SUB;
}

#endif
