/*
 * platform_x11.c - ablak és események Linuxon (X11)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/Xatom.h>
#include <X11/Xresource.h>
#ifdef HAVE_XRANDR
#include <X11/extensions/Xrandr.h>
#endif

#include "platform.h"
#include "config.h"

static Display *dpy;
static Window   win;
static GC       gc;
static Visual  *vis;
static int      depth;
static Atom     wm_delete;
static XImage  *img;
static const uint32_t *img_px;   /* a kép, amire az XImage mutat */
static int      img_w, img_h;
static double   g_scale = 1.0;
static double   base_scale = 1.0; /* a kijelzőhöz választott (vagy IONOPROP_SCALE) */
static double   user_zoom = 1.0;  /* Ctrl + / Ctrl - (settings.conf: zoom) */
static double   max_scale = 4.0;  /* ennél nagyobbal a legkisebb ablak sem férne el */
static double   small_fit = 1.0;  /* kis képernyőn ennyire kicsinyítünk (panel nélkül számolva) */
static int      min_lw, min_lh;   /* a legkisebb ablakméret logikai képpontban */
static int      want_fs;          /* teljes képernyő kérve */
static int      is_fs;            /* most teljes képernyőn van */
static int      mapped;
static int      save_x, save_y, save_w, save_h;   /* az ablak helye a teljes képernyő előtt */
static Cursor   blank_cursor;
static int      cursor_hidden;
static time_t   last_motion;
static int      pend_w, pend_h;   /* az induló méret (ha az X nem küld ConfigureNotify-t) */
#define CURSOR_HIDE_SEC 4

/* Van-e ablakkezelő, ami érti a teljes képernyő kérést (EWMH)?
 * Kioszk módban (csak X, ablakkezelő nélkül) nincs: ott mi méretezünk. */
static int have_ewmh(void)
{
    Atom check = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", True);
    if (check == None) return 0;
    Atom type;
    int fmt;
    unsigned long n, after;
    unsigned char *data = NULL;
    int ok = XGetWindowProperty(dpy, DefaultRootWindow(dpy), check, 0, 1, False, XA_WINDOW,
                                &type, &fmt, &n, &after, &data) == Success && n == 1;
    if (data) XFree(data);
    return ok;
}

static void send_fs_state(int on)
{
    Atom state = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom fs = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
    if (!mapped) {
        /* még nincs kint: elég a tulajdonság, az ablakkezelő ebből indul */
        if (on) XChangeProperty(dpy, win, state, XA_ATOM, 32, PropModeReplace, (unsigned char *)&fs, 1);
        else XDeleteProperty(dpy, win, state);
        return;
    }
    XEvent e;
    memset(&e, 0, sizeof e);
    e.xclient.type = ClientMessage;
    e.xclient.window = win;
    e.xclient.message_type = state;
    e.xclient.format = 32;
    e.xclient.data.l[0] = on ? 1 : 0;          /* _NET_WM_STATE_ADD / _REMOVE */
    e.xclient.data.l[1] = (long)fs;
    e.xclient.data.l[3] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &e);
}

static void show_cursor(int show)
{
    if (!dpy || show == !cursor_hidden) return;
    if (show) XUndefineCursor(dpy, win);
    else XDefineCursor(dpy, win, blank_cursor);
    cursor_hidden = !show;
    XFlush(dpy);
}

void plat_set_fullscreen(int on)
{
    want_fs = on ? 1 : 0;
    if (!dpy || is_fs == want_fs) return;
    int scr = DefaultScreen(dpy);
    if (want_fs) {
        XWindowAttributes wa;
        Window child;
        if (XGetWindowAttributes(dpy, win, &wa)) {
            XTranslateCoordinates(dpy, win, DefaultRootWindow(dpy), 0, 0, &save_x, &save_y, &child);
            save_w = wa.width;
            save_h = wa.height;
        }
    }
    if (have_ewmh()) {
        send_fs_state(want_fs);
    } else if (want_fs) {
        /* ablakkezelő nélkül: az egész képernyőt kitöltjük */
        XMoveResizeWindow(dpy, win, 0, 0, (unsigned)DisplayWidth(dpy, scr), (unsigned)DisplayHeight(dpy, scr));
        XRaiseWindow(dpy, win);
    } else if (save_w > 0) {
        XMoveResizeWindow(dpy, win, save_x, save_y, (unsigned)save_w, (unsigned)save_h);
    }
    is_fs = want_fs;
    last_motion = time(NULL);
    if (!is_fs) show_cursor(1);
    XFlush(dpy);
}

int plat_fullscreen(void) { return is_fs; }

/* ---- nagyítás nagy felbontású kijelzőn ----
 * Sorrend: GDK_SCALE (és GDK_DPI_SCALE), az asztal betűmérete (Xft.dpi,
 * a GNOME/KDE nagyítása és a "nagy szöveg" ide kerül), végül a kijelző
 * valódi pontsűrűsége (XRandR mm-ben megadott mérete). Utóbbi akkor kell,
 * ha az asztal 100%-on van, de a képpontok aprók (pl. 14"-os Full HD
 * laptop: ~157 dpi, a 12 pontos betű alig 2 mm). */

/* a legnagyobb nagyítás, amivel a legkisebb ablak még kifér a képernyőre */
static void fit_limit(int sw, int sh)
{
    max_scale = 4.0;
    small_fit = 1.0;
    if (min_lw > 0 && (double)sw / min_lw < max_scale) max_scale = (double)sw / min_lw;
    /* nagyításnál a magasságból a panelnek és a címsornak is jusson hely */
    if (min_lh > 0 && sh * 0.92 / min_lh < max_scale) max_scale = sh * 0.92 / min_lh;
    /* kicsinyítésnél a régi szabály: a teljes képernyő (kioszk, Raspberry Pi) */
    if (min_lw > 0 && (double)sw / min_lw < small_fit) small_fit = (double)sw / min_lw;
    if (min_lh > 0 && (double)sh / min_lh < small_fit) small_fit = (double)sh / min_lh;
    if (max_scale < small_fit) max_scale = small_fit;
}

static int scale_forced;          /* IONOPROP_SCALE: azt kérte, nem korlátozzuk */

static double clamp_scale(double s)
{
    if (scale_forced) return s < 0.5 ? 0.5 : s > 4.0 ? 4.0 : s;
    if (s > max_scale) s = max_scale;
    if (s < 0.6) s = 0.6;
    return s;
}

/* negyedekre kerekítve (1, 1.25, 1.5 ...): így a vonalak élesek maradnak */
static double quarter(double s) { return (int)(s * 4 + 0.5) / 4.0; }

/* Xft.dpi az X erőforrásokból (az asztal állítja be), 0 ha nincs */
static double xft_dpi(void)
{
    char *rms = XResourceManagerString(dpy);
    if (!rms) return 0;
    XrmInitialize();
    XrmDatabase db = XrmGetStringDatabase(rms);
    if (!db) return 0;
    char *type = NULL;
    XrmValue val;
    double dpi = 0;
    if (XrmGetResource(db, "Xft.dpi", "Xft.Dpi", &type, &val) && val.addr)
        dpi = atof(val.addr);
    XrmDestroyDatabase(db);
    return dpi;
}

/* a kijelző valódi pontsűrűsége (dpi), 0 ha nem tudható */
static double phys_dpi(void)
{
    int scr = DefaultScreen(dpy);
    double dpi = 0;
#ifdef HAVE_XRANDR
    int ev, er;
    if (XRRQueryExtension(dpy, &ev, &er)) {
        Window root = RootWindow(dpy, scr);
        XRRScreenResources *res = XRRGetScreenResourcesCurrent(dpy, root);
        if (res) {
            RROutput prim = XRRGetOutputPrimary(dpy, root);
            for (int i = 0; i < res->noutput; i++) {
                XRROutputInfo *oi = XRRGetOutputInfo(dpy, res, res->outputs[i]);
                if (!oi) continue;
                if (oi->connection == RR_Connected && oi->crtc && oi->mm_width > 0 && oi->mm_height > 0) {
                    XRRCrtcInfo *ci = XRRGetCrtcInfo(dpy, res, oi->crtc);
                    if (ci) {
                        int pw = ci->width, ph = ci->height;
                        if (ci->rotation & (RR_Rotate_90 | RR_Rotate_270)) { int t = pw; pw = ph; ph = t; }
                        double dx = pw * 25.4 / oi->mm_width;
                        double dy = ph * 25.4 / oi->mm_height;
                        /* a kivetítők és tévék gyakran képtelen méretet jelentenek */
                        if (dx > 50 && dx < 600 && dy / dx > 0.8 && dy / dx < 1.25 &&
                            (dpi == 0 || res->outputs[i] == prim))
                            dpi = dx;
                        XRRFreeCrtcInfo(ci);
                    }
                }
                XRRFreeOutputInfo(oi);
            }
            XRRFreeScreenResources(res);
        }
    }
#endif
    if (dpi == 0) {
        /* RandR nélkül a teljes képernyő mérete (sok X szerver itt 96-ot hazudik) */
        int mw = DisplayWidthMM(dpy, scr);
        if (mw > 0) {
            double d = DisplayWidth(dpy, scr) * 25.4 / mw;
            if (d > 50 && d < 600) dpi = d;
        }
    }
    return dpi;
}

static double auto_scale(char *why, size_t len)
{
    const char *g = getenv("GDK_SCALE");
    if (g && atoi(g) >= 1) {
        double s = atoi(g);
        const char *d = getenv("GDK_DPI_SCALE");
        if (d && atof(d) >= 0.5 && atof(d) <= 3.0) s *= atof(d);
        snprintf(why, len, "GDK_SCALE=%s", g);
        return clamp_scale(s);
    }
    double xd = xft_dpi();
    if (xd >= 110) {                       /* az asztal már nagyít (vagy nagy szöveg) */
        snprintf(why, len, "Xft.dpi %.0f", xd);
        return clamp_scale(quarter(xd / 96.0));
    }
    double pd = phys_dpi();
    if (pd >= 130) {
        /* 110 dpi körül jó a betűméret: 14" FHD (157) -> 1.5, 15.6" FHD (141) -> 1.25 */
        snprintf(why, len, "kijelző %.0f dpi", pd);
        return clamp_scale(quarter(pd / 110.0));
    }
    snprintf(why, len, "kis képernyő");
    return clamp_scale(1.0);
}

/* Ctrl +/-: a nagyítás menet közben. Az ablak logikai mérete marad, a
 * fizikai nő vagy csökken (amennyire a képernyő engedi). */
static const double zoom_steps[] = { 0.6, 0.7, 0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0 };
#define NZOOM ((int)(sizeof zoom_steps / sizeof zoom_steps[0]))

static void set_zoom(int dir)
{
    double z = 1.0;
    if (dir > 0) {
        z = zoom_steps[NZOOM - 1];
        for (int i = 0; i < NZOOM; i++) if (zoom_steps[i] > user_zoom + 0.01) { z = zoom_steps[i]; break; }
        if (clamp_scale(base_scale * user_zoom) >= max_scale - 0.001) return;   /* már nem fér nagyobb */
    } else if (dir < 0) {
        z = zoom_steps[0];
        for (int i = NZOOM - 1; i >= 0; i--) if (zoom_steps[i] < user_zoom - 0.01) { z = zoom_steps[i]; break; }
    }
    double s = clamp_scale(base_scale * z);
    user_zoom = z;
    {
        char v[16];
        snprintf(v, sizeof v, "%.2f", z);
        config_set("zoom", z == 1.0 ? NULL : v);
    }
    if (s == g_scale) return;

    int scr = DefaultScreen(dpy);
    int sw = DisplayWidth(dpy, scr), sh = DisplayHeight(dpy, scr);
    XWindowAttributes wa;
    int pw = 0, ph = 0;
    if (XGetWindowAttributes(dpy, win, &wa)) { pw = wa.width; ph = wa.height; }
    double old = g_scale;
    g_scale = s;

    XSizeHints *hints = XAllocSizeHints();
    if (hints) {
        hints->flags = PMinSize;
        hints->min_width = (int)(min_lw * s);
        hints->min_height = (int)(min_lh * s);
        XSetWMNormalHints(dpy, win, hints);
        XFree(hints);
    }
    if (is_fs || pw <= 0) {
        /* teljes képernyőn az ablak marad, csak a tartalom nő */
        pend_w = (int)(pw / s + 0.5);
        pend_h = (int)(ph / s + 0.5);
    } else {
        int nw = (int)(pw / old * s + 0.5), nh = (int)(ph / old * s + 0.5);
        if (nw > sw) nw = sw;
        if (nh > sh) nh = sh;
        if (nw < (int)(min_lw * s)) nw = (int)(min_lw * s);
        if (nh < (int)(min_lh * s)) nh = (int)(min_lh * s);
        XResizeWindow(dpy, win, (unsigned)nw, (unsigned)nh);
        pend_w = (int)(nw / s + 0.5);
        pend_h = (int)(nh / s + 0.5);
    }
    fprintf(stderr, "Nagyítás: %.2f\n", s);
    XFlush(dpy);
}

int plat_open(const char *title, int w, int h, int min_w, int min_h)
{
    dpy = XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "Nem tudok csatlakozni az X szerverhez (DISPLAY=%s)\n",
                getenv("DISPLAY") ? getenv("DISPLAY") : "");
        return -1;
    }
    int scr = DefaultScreen(dpy);
    vis = DefaultVisual(dpy, scr);
    depth = DefaultDepth(dpy, scr);
    if (depth < 24 || vis->red_mask != 0xff0000 || vis->blue_mask != 0xff) {
        fprintf(stderr, "24 bites színmélység szükséges (most: %d bit)\n", depth);
        XCloseDisplay(dpy);
        dpy = NULL;
        return -1;
    }

    /* nagyítás: IONOPROP_SCALE, különben a kijelző DPI-je alapján
     * (auto_scale), kis képernyőn kicsinyítünk, hogy a legkisebb
     * ablakméret is elférjen (Raspberry Pi kijelzők) */
    {
        int sw = DisplayWidth(dpy, scr), sh = DisplayHeight(dpy, scr);
        const char *e = getenv("IONOPROP_SCALE");
        double s = e ? atof(e) : 0;
        char why[96] = "IONOPROP_SCALE";
        min_lw = min_w;
        min_lh = min_h;
        fit_limit(sw, sh);
        if (s < 0.5 || s > 3.0) s = auto_scale(why, sizeof why);
        else scale_forced = 1;
        base_scale = s;
        {
            char v[32];
            if (config_get("zoom", v, sizeof v)) {
                double z = atof(v);
                if (z >= 0.5 && z <= 3.0) user_zoom = z;
            }
        }
        g_scale = clamp_scale(base_scale * user_zoom);
        if (g_scale != 1.0 || user_zoom != 1.0)
            fprintf(stderr, "Nagyítás: %.2f (%s%s; Ctrl +/- állítja, Ctrl 0 vissza)\n",
                    g_scale, why, user_zoom != 1.0 ? ", saját beállítással" : "");
        w = (int)(w * g_scale);
        h = (int)(h * g_scale);
        if (w > sw) w = sw;
        if (h > sh) h = sh;
    }
    min_w = (int)(min_w * plat_scale());
    min_h = (int)(min_h * plat_scale());
    win = XCreateSimpleWindow(dpy, RootWindow(dpy, scr), 0, 0, (unsigned)w, (unsigned)h,
                              0, 0, 0x0f151d);
    XStoreName(dpy, win, "IonoProp");
    {
        Atom netname = XInternAtom(dpy, "_NET_WM_NAME", False);
        Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
        XChangeProperty(dpy, win, netname, utf8, 8, PropModeReplace,
                        (const unsigned char *)title, (int)strlen(title));
    }
    wm_delete = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wm_delete, 1);
    XSizeHints *hints = XAllocSizeHints();
    if (hints) {
        hints->flags = PMinSize;
        hints->min_width = min_w;
        hints->min_height = min_h;
        XSetWMNormalHints(dpy, win, hints);
        XFree(hints);
    }
    XSelectInput(dpy, win, ExposureMask | KeyPressMask | ButtonPressMask | ButtonReleaseMask |
                 StructureNotifyMask | PointerMotionMask);
    {
        /* üres egérmutató a teljes képernyős módhoz */
        static char empty[8];
        Pixmap pm = XCreateBitmapFromData(dpy, win, empty, 8, 8);
        XColor black;
        memset(&black, 0, sizeof black);
        blank_cursor = XCreatePixmapCursor(dpy, pm, pm, &black, &black, 0, 0);
        XFreePixmap(dpy, pm);
    }
    if (want_fs) {
        if (have_ewmh()) send_fs_state(1);
        else XMoveResizeWindow(dpy, win, 0, 0, (unsigned)DisplayWidth(dpy, scr), (unsigned)DisplayHeight(dpy, scr));
        is_fs = 1;
        last_motion = time(NULL);
    }
    XMapWindow(dpy, win);
    mapped = 1;
    {
        /* ablakkezelő nélkül nem jön méretesemény: a tényleges méretet mi jelentjük */
        int fw = want_fs && !have_ewmh() ? DisplayWidth(dpy, scr) : w;
        int fh = want_fs && !have_ewmh() ? DisplayHeight(dpy, scr) : h;
        pend_w = (int)(fw / g_scale + 0.5);
        pend_h = (int)(fh / g_scale + 0.5);
    }
    gc = XCreateGC(dpy, win, 0, NULL);
    return 0;
}

/* Linuxon a nagyítást a plat_open() választja a kijelzőhöz (auto_scale),
 * kézzel az IONOPROP_SCALE környezeti változó adja meg (pl. 1.5 nagy
 * felbontású kijelzőn, 0.8 kis kijelzőn); a Ctrl +/- ezt szorozza */
double plat_scale(void) { return g_scale; }

void plat_present(const uint32_t *px, int w, int h)
{
    if (!dpy) return;
    if (!img || px != img_px || w != img_w || h != img_h) {
        if (img) { img->data = NULL; XDestroyImage(img); }
        /* az XImage nem másolja a pixeleket, csak rájuk mutat */
        img = XCreateImage(dpy, vis, (unsigned)depth, ZPixmap, 0, (char *)px,
                           (unsigned)w, (unsigned)h, 32, 0);
        img_px = px;
        img_w = w;
        img_h = h;
        if (!img) return;
    }
    XPutImage(dpy, win, gc, img, 0, 0, 0, 0, (unsigned)w, (unsigned)h);
    XFlush(dpy);
}

static int map_key(XKeyEvent *ev)
{
    char txt[8] = "";
    KeySym ks;
    int n = XLookupString(ev, txt, sizeof txt - 1, &ks, NULL);
    switch (ks) {
    case XK_Left:      case XK_KP_Left:  return K_LEFT;
    case XK_Right:     case XK_KP_Right: return K_RIGHT;
    case XK_Up:        case XK_KP_Up:    return K_UP;
    case XK_Down:      case XK_KP_Down:  return K_DOWN;
    case XK_Home:      case XK_KP_Home:  return K_HOME;
    case XK_Escape:    return K_ESC;
    case XK_Return:    case XK_KP_Enter: return K_ENTER;
    case XK_BackSpace: return K_BACKSPACE;
    case XK_Delete:    case XK_KP_Delete: return K_DELETE;
    case XK_F11:       return K_F11;
    }
    if (n == 1 && (unsigned char)txt[0] >= 32 && (unsigned char)txt[0] < 127) return txt[0];
    return 0;
}

int plat_next_event(PlatEvent *e)
{
    memset(e, 0, sizeof *e);
    if (pend_w > 0) {
        e->type = EV_RESIZE;
        e->w = pend_w;
        e->h = pend_h;
        pend_w = pend_h = 0;
        return 1;
    }
    while (dpy && XPending(dpy)) {
        XEvent ev;
        XNextEvent(dpy, &ev);
        switch (ev.type) {
        case Expose:
            if (ev.xexpose.count == 0) { e->type = EV_EXPOSE; return 1; }
            break;
        case ConfigureNotify:
            e->type = EV_RESIZE;
            e->w = (int)(ev.xconfigure.width / plat_scale() + 0.5);
            e->h = (int)(ev.xconfigure.height / plat_scale() + 0.5);
            return 1;
        case MotionNotify:
            last_motion = time(NULL);
            show_cursor(1);
            if (ev.xmotion.state & Button1Mask) {
                /* húzás: a sorban álló mozgásokból csak a legutolsó kell */
                while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &ev)) { }
                e->type = EV_MOTION;
                e->x = (int)(ev.xmotion.x / plat_scale());
                e->y = (int)(ev.xmotion.y / plat_scale());
                e->button = 1;
                return 1;
            }
            break;
        case ButtonRelease:
            if (ev.xbutton.button > 3) break;          /* a görgőnek nincs felengedése */
            e->type = EV_RELEASE;
            e->x = (int)(ev.xbutton.x / plat_scale());
            e->y = (int)(ev.xbutton.y / plat_scale());
            e->button = (int)ev.xbutton.button;
            return 1;
        case KeyPress:
            if (ev.xkey.state & ControlMask) {
                /* a kiosztás szerinti jel: magyar billentyűzeten a + a Shift+3 */
                char t[8];
                KeySym ks = NoSymbol;
                XLookupString(&ev.xkey, t, sizeof t, &ks, NULL);
                int dir = 2;
                if (ks == XK_plus || ks == XK_equal || ks == XK_KP_Add) dir = 1;
                else if (ks == XK_minus || ks == XK_KP_Subtract) dir = -1;
                else if (ks == XK_0 || ks == XK_KP_0 || ks == XK_KP_Insert) dir = 0;
                if (dir != 2) {
                    set_zoom(dir);
                    if (pend_w > 0) return plat_next_event(e);
                    break;
                }
            }
            e->key = map_key(&ev.xkey);
            if (e->key) { e->type = EV_KEY; return 1; }
            break;
        case ButtonPress:
            last_motion = time(NULL);
            show_cursor(1);
            e->type = EV_CLICK;
            e->x = (int)(ev.xbutton.x / plat_scale());
            e->y = (int)(ev.xbutton.y / plat_scale());
            e->button = (int)ev.xbutton.button;
            return 1;
        case ClientMessage:
            if ((Atom)ev.xclient.data.l[0] == wm_delete) { e->type = EV_QUIT; return 1; }
            break;
        }
    }
    /* teljes képernyőn a mozdulatlan egérmutató eltűnik */
    if (dpy && is_fs && !cursor_hidden && time(NULL) - last_motion >= CURSOR_HIDE_SEC) show_cursor(0);
    return 0;
}

void plat_wait(int ms)
{
    if (!dpy) return;
    if (XPending(dpy)) return;
    int fd = ConnectionNumber(dpy);
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
    select(fd + 1, &fds, NULL, NULL, &tv);
}

void plat_beep(void)
{
    if (dpy) { XBell(dpy, 0); XFlush(dpy); }
}

void plat_close(void)
{
    if (!dpy) return;
    if (img) { img->data = NULL; XDestroyImage(img); img = NULL; }
    if (blank_cursor) XFreeCursor(dpy, blank_cursor);
    XFreeGC(dpy, gc);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    dpy = NULL;
}
