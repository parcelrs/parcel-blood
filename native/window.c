// What Blood's window doesn't offer and Parcel's look needs: the window's three buttons in line with the title bar,
// and the desktop behind the window blurred without the system's whitish tint, the way gpui does it.
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <libproc.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// Blood draws letters with the system's font smoothing off, which leaves them about a quarter thinner than in any other
// Mac app. Its calls land here, in this program alone. How much the system thickens a letter depends on how light it
// is, and gpui draws with the text's own lightness; Blood always draws in white, so these stand in for it: `ink` for
// plain text, which is mostly the quiet grey, and `strong` for the terminal and for bold. Only a context without colour
// can take that and still give the plain coverage.
static double ink = 0.5, strong = 0.1;
void parcel_ink(double plain_text, double strong_text) { ink = plain_text; strong = strong_text; }

#define REAL(name, ret, ...) static ret (*real)(__VA_ARGS__); if (!real) real = (ret (*)(__VA_ARGS__))dlsym(RTLD_NEXT, #name)

CGContextRef CGBitmapContextCreate(void *data, size_t w, size_t h, size_t bits, size_t row, CGColorSpaceRef space, uint32_t info) {
    REAL(CGBitmapContextCreate, CGContextRef, void *, size_t, size_t, size_t, size_t, CGColorSpaceRef, uint32_t);
    if (bits == 8 && space && CGColorSpaceGetModel(space) == kCGColorSpaceModelMonochrome && (info & kCGBitmapAlphaInfoMask) == kCGImageAlphaNone) {
        CGContextRef c = real(data, w, h, bits, row, NULL, kCGImageAlphaOnly);
        if (c) return c;
    }
    return real(data, w, h, bits, row, space, info);
}

void CGContextSetAllowsFontSmoothing(CGContextRef c, bool allows) {
    REAL(CGContextSetAllowsFontSmoothing, void, CGContextRef, bool);
    (void)allows;
    if (real) real(c, true);
    CGContextSetShouldSmoothFonts(c, true);
}

void CGContextSetGrayFillColor(CGContextRef c, CGFloat gray, CGFloat alpha) {
    REAL(CGContextSetGrayFillColor, void, CGContextRef, CGFloat, CGFloat);
    if (real) real(c, CGBitmapContextGetAlphaInfo(c) == kCGImageAlphaOnly ? (gray < 0 ? gray + 2 : ink) : gray, alpha);
}

void CTFontDrawGlyphs(CTFontRef font, const CGGlyph *glyphs, const CGPoint *places, size_t n, CGContextRef c) {
    REAL(CTFontDrawGlyphs, void, CTFontRef, const CGGlyph *, const CGPoint *, size_t, CGContextRef);
    if (!real) return;
    if (CGBitmapContextGetAlphaInfo(c) == kCGImageAlphaOnly && (CTFontGetSymbolicTraits(font) & (kCTFontTraitMonoSpace | kCTFontTraitBold))) CGContextSetGrayFillColor(c, strong - 2, 1);
    real(font, glyphs, places, n, c);
}

#define SEND(ret, ...) ((ret (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
static SEL s(const char *n) { return sel_registerName(n); }
static id get(id o, const char *n) { return SEND(id)(o, s(n)); }
static unsigned long count(id a) { return a ? SEND(unsigned long)(a, s("count")) : 0; }
static id at(id a, unsigned long i) { return SEND(id, unsigned long)(a, s("objectAtIndex:"), i); }

// Takes the tint and the raised saturation off a blur's layers and leaves the blur.
static void plain(id layer) {
    if (!layer) return;
    SEND(void, id)(layer, s("setBackgroundColor:"), nil);
    if (strcmp(object_getClassName(layer), "CAChameleonLayer") == 0) { SEND(void, BOOL)(layer, s("setHidden:"), YES); return; }
    id filters = get(layer, "filters");
    for (unsigned long i = 0; i < count(filters); i++) {
        const char *d = SEND(const char *)(get(at(filters, i), "description"), s("UTF8String"));
        if (d && strstr(d, "aturat")) {
            id kept = get(filters, "mutableCopy");
            SEND(void, unsigned long)(kept, s("removeObjectAtIndex:"), i);
            SEND(void, id)(layer, s("setFilters:"), kept);
            SEND(void)(kept, s("release"));
            break;
        }
    }
    id subs = get(layer, "sublayers");
    for (unsigned long i = 0; i < count(subs); i++) plain(at(subs, i));
}

static void update_layer(id self, SEL cmd) {
    struct objc_super up = { self, class_getSuperclass(objc_getClass("ParcelBlur")) };
    ((void (*)(struct objc_super *, SEL))objc_msgSendSuper)(&up, cmd);
    plain(get(self, "layer"));
}

static void clear_blurs(id view, CGSize win) {
    Class blur = objc_getClass("NSVisualEffectView");
    CGRect f = SEND(CGRect)(view, s("frame"));
    if (SEND(BOOL, Class)(view, s("isKindOfClass:"), blur) && f.size.width >= win.width - 2 && f.size.height >= win.height - 60) {
        Class now = object_getClass(view);
        if (strcmp(class_getName(now), "ParcelBlur") != 0) {
            Class ours = objc_getClass("ParcelBlur");
            if (!ours) {
                ours = objc_allocateClassPair(now, "ParcelBlur", 0);
                if (!ours) return;
                class_addMethod(ours, s("updateLayer"), (IMP)update_layer, "v@:");
                objc_registerClassPair(ours);
            }
            if (class_getSuperclass(ours) != now) return;
            object_setClass(view, ours);
            SEND(void, long)(view, s("setMaterial:"), 4);
            SEND(void, long)(view, s("setState:"), 1);
            SEND(void, BOOL)(view, s("setNeedsDisplay:"), YES);
        }
    }
    id subs = get(view, "subviews");
    for (unsigned long i = 0; i < count(subs); i++) clear_blurs(at(subs, i), win);
}

static void take_drops(id view);

// `x`, `y`: the middle of the close button, from the window's top left. Safe to call often: it only acts on a difference.
void parcel_dress_window(double x, double y) {
    Class cls = objc_getClass("NSApplication");
    if (!cls) return;
    id wins = get(get((id)cls, "sharedApplication"), "windows");
    for (unsigned long i = 0; i < count(wins); i++) {
        id w = at(wins, i);
        if (SEND(unsigned long)(w, s("styleMask")) & (1ul << 14)) continue;
        id content = get(w, "contentView");
        id first = SEND(id, unsigned long)(w, s("standardWindowButton:"), 0);
        if (!content || !first) continue;
        CGSize size = SEND(CGRect)(w, s("frame")).size;
        for (unsigned long b = 0; b < 3; b++) {
            id button = SEND(id, unsigned long)(w, s("standardWindowButton:"), b);
            id home = button ? get(button, "superview") : nil;
            if (!home) continue;
            CGRect f = SEND(CGRect)(button, s("frame"));
            CGPoint want = SEND(CGPoint, CGPoint, id)(home, s("convertPoint:fromView:"), CGPointMake(x + 20.0 * b, size.height - y), nil);
            want.x -= f.size.width / 2; want.y -= f.size.height / 2;
            double dx = want.x - f.origin.x, dy = want.y - f.origin.y;
            if (dx > 0.3 || dx < -0.3 || dy > 0.3 || dy < -0.3) SEND(void, CGPoint)(button, s("setFrameOrigin:"), want);
        }
        id frame = get(content, "superview");
        clear_blurs(frame ? frame : content, size);
        take_drops(content);
    }
}

// The windows' views, one on a line, to see what there is to dress.
static long put(id v, int deep, char *out, long n, long cap) {
    CGRect f = SEND(CGRect)(v, s("frame"));
    if (n < cap - 200) n += snprintf(out + n, cap - n, "%*s%s %.0f,%.0f %.0fx%.0f\n", deep * 2, "", object_getClassName(v), f.origin.x, f.origin.y, f.size.width, f.size.height);
    id subs = get(v, "subviews");
    for (unsigned long i = 0; i < count(subs); i++) n = put(at(subs, i), deep + 1, out, n, cap);
    return n;
}
uint64_t parcel_window_views(uint8_t *out, size_t cap) {
    long n = 0;
    id wins = get(get((id)objc_getClass("NSApplication"), "sharedApplication"), "windows");
    for (unsigned long i = 0; i < count(wins); i++) { id c = get(at(wins, i), "contentView"); if (n < (long)cap - 200) n += snprintf((char *)out + n, cap - n, "%s\n", SEND(BOOL)(at(wins, i), s("isVisible")) ? "shown:" : "not shown:"); if (c) n = put(get(c, "superview") ? get(c, "superview") : c, 0, (char *)out, n, (long)cap); }
    return (uint64_t)n;
}

// Files dragged in from another app: Blood's window asks for none, so its view is taught to. What happens is kept here
// as text until the loop reads it: "phase\x1fx\x1fy", then "\x1e" and a path for each file. 1 over, 2 let go, 3 gone.
#define DROP_ROOM (1 << 18)
static char drop_text[DROP_ROOM];
static size_t drop_len, drop_paths;
static int drop_news, drop_takes;

static void wake(void) {
    typedef id (*Event)(id, SEL, unsigned long, CGPoint, unsigned long, double, long, id, short, long, long);
    id e = ((Event)objc_msgSend)((id)objc_getClass("NSEvent"), s("otherEventWithType:location:modifierFlags:timestamp:windowNumber:context:subtype:data1:data2:"), 15, CGPointZero, 0, 0, 0, nil, 0, 0, 0);
    if (e) SEND(void, id, BOOL)(get((id)objc_getClass("NSApplication"), "sharedApplication"), s("postEvent:atStart:"), e, NO);
}

// For what happens on the system's other threads.
void parcel_wake(void) { wake(); }

// The files' paths, once for each drag. More than fits is refused whole rather than cut.
static bool drop_read(id info) {
    static char paths[DROP_ROOM - 128];
    drop_paths = 0;
    id cls = (id)objc_getClass("NSURL"), board = get(info, "draggingPasteboard");
    id kinds = SEND(id, id)((id)objc_getClass("NSArray"), s("arrayWithObject:"), cls);
    id *only = (id *)dlsym(RTLD_DEFAULT, "NSPasteboardURLReadingFileURLsOnlyKey");
    id how = only ? SEND(id, id, id)((id)objc_getClass("NSDictionary"), s("dictionaryWithObject:forKey:"), SEND(id, BOOL)((id)objc_getClass("NSNumber"), s("numberWithBool:"), YES), *only) : nil;
    id urls = SEND(id, id, id)(board, s("readObjectsForClasses:options:"), kinds, how);
    size_t n = 0;
    for (unsigned long i = 0; i < count(urls); i++) {
        const char *p = SEND(const char *)(get(get(at(urls, i), "filePathURL"), "path"), s("UTF8String"));
        if (!p) continue;
        size_t l = strlen(p);
        if (n + l + 1 >= sizeof paths) return false;
        paths[n++] = '\x1e'; memcpy(paths + n, p, l); n += l;
    }
    memmove(drop_text + 128, paths, n);
    drop_paths = n;
    return n > 0;
}

static void drop_say(int phase, id view, id info) {
    if (drop_news == 2) return;
    CGPoint p = CGPointZero;
    if (info) {
        CGPoint w = SEND(CGPoint)(info, s("draggingLocation"));
        p = CGPointMake(w.x, SEND(CGRect)(view, s("bounds")).size.height - w.y);
    }
    drop_len = (size_t)snprintf(drop_text, 128, "%d\x1f%.1f\x1f%.1f", phase, p.x, p.y);
    drop_news = phase;
    wake();
}

static unsigned long drop_enter(id self, SEL cmd, id info) { (void)cmd; drop_takes = 0; if (drop_read(info)) drop_say(1, self, info); return 0; }
static unsigned long drop_move(id self, SEL cmd, id info) { (void)cmd; if (!drop_paths) return 0; drop_say(1, self, info); return drop_takes ? 1 : 0; }
static void drop_exit(id self, SEL cmd, id info) { (void)cmd; (void)info; if (drop_paths) drop_say(3, self, nil); }
static BOOL drop_do(id self, SEL cmd, id info) { (void)cmd; if (!drop_paths) return NO; drop_say(2, self, info); return YES; }

// The view Blood draws in: its class is Blood's own, so what is added stays off every other view.
static id drawn_view(id content) {
    id subs = get(content, "subviews");
    for (unsigned long i = count(subs); i > 0; i--) if (strcmp(object_getClassName(at(subs, i - 1)), "UiMetalView") == 0) return at(subs, i - 1);
    return nil;
}

static void take_drops(id content) {
    static Class taught;
    id view = drawn_view(content);
    if (!view) return;
    Class now = object_getClass(view);
    if (taught == now) return;
    taught = now;
    class_addMethod(now, s("draggingEntered:"), (IMP)drop_enter, "Q@:@");
    class_addMethod(now, s("draggingUpdated:"), (IMP)drop_move, "Q@:@");
    class_addMethod(now, s("draggingExited:"), (IMP)drop_exit, "v@:@");
    class_addMethod(now, s("performDragOperation:"), (IMP)drop_do, "B@:@");
    id kind = SEND(id, const char *)((id)objc_getClass("NSString"), s("stringWithUTF8String:"), "public.file-url");
    SEND(void, id)(view, s("registerForDraggedTypes:"), SEND(id, id)((id)objc_getClass("NSArray"), s("arrayWithObject:"), kind));
}

// What is new since the last call, once; `takes` answers whether the place under the pointer wants it.
void parcel_drop_takes(int32_t takes) { drop_takes = takes; }
uint64_t parcel_drop(uint8_t *out, size_t cap) {
    if (!drop_news || drop_len + drop_paths > cap) return 0;
    memcpy(out, drop_text, drop_len);
    memcpy(out + drop_len, drop_text + 128, drop_paths);
    if (drop_news > 1) { size_t n = drop_len + drop_paths; drop_news = 0; drop_paths = 0; return n; }
    drop_news = 0;
    return drop_len + drop_paths;
}

// A drag made up for a check, through the same methods a real one takes: "phase x y path". 9 presses the item in the menu bar instead.
static id tray;
static CGPoint fake_at;
static id fake_board;
static CGPoint fake_where(id self, SEL cmd) { (void)self; (void)cmd; return fake_at; }
static id fake_what(id self, SEL cmd) { (void)self; (void)cmd; return fake_board; }
void parcel_fake_drag(const uint8_t *text, size_t n) {
    char line[2048], path[1536];
    int phase; double x, y;
    if (n >= sizeof line) return;
    memcpy(line, text, n); line[n] = 0;
    if (sscanf(line, "%d %lf %lf %1535[^\n]", &phase, &x, &y, path) != 4) return;
    if (phase == 9) { if (tray) SEND(void, id)(get(tray, "button"), s("performClick:"), nil); return; }
    id wins = get(get((id)objc_getClass("NSApplication"), "sharedApplication"), "windows");
    id view = nil;
    for (unsigned long i = 0; i < count(wins) && !view; i++) view = drawn_view(get(at(wins, i), "contentView"));
    if (!view) return;
    static id info;
    if (!info) {
        Class c = objc_allocateClassPair(objc_getClass("NSObject"), "ParcelFakeDrag", 0);
        class_addMethod(c, s("draggingLocation"), (IMP)fake_where, "{CGPoint=dd}@:");
        class_addMethod(c, s("draggingPasteboard"), (IMP)fake_what, "@@:");
        objc_registerClassPair(c);
        info = get(get((id)c, "alloc"), "init");
    }
    id str = SEND(id, const char *)((id)objc_getClass("NSString"), s("stringWithUTF8String:"), path);
    id url = SEND(id, id)((id)objc_getClass("NSURL"), s("fileURLWithPath:"), str);
    fake_board = get(get((id)objc_getClass("NSPasteboard"), "pasteboardWithUniqueName"), "retain");
    get(fake_board, "clearContents");
    SEND(BOOL, id)(fake_board, s("writeObjects:"), SEND(id, id)((id)objc_getClass("NSArray"), s("arrayWithObject:"), url));
    fake_at = CGPointMake(x, SEND(CGRect)(view, s("bounds")).size.height - y);
    SEND(unsigned long, id)(view, s("draggingEntered:"), info);
    SEND(unsigned long, id)(view, s("draggingUpdated:"), info);
    if (phase == 2) SEND(BOOL, id)(view, s("performDragOperation:"), info);
    if (phase == 3) SEND(void, id)(view, s("draggingExited:"), info);
}

// Dictation goes to the first responder, which is the view the letters are typed into.
int32_t parcel_dictate(void) {
    id app = get((id)objc_getClass("NSApplication"), "sharedApplication");
    return app && SEND(BOOL, SEL, id, id)(app, s("sendAction:to:from:"), s("startDictation:"), nil, nil) ? 1 : 0;
}

// System Settings > Accessibility > Display > Reduce motion.
// One drop swells, falls and leaves a splash. The system moves it: the app neither draws nor wakes until the next one.
// Points from the window's left and top edge; `size` scales everything as the app's own text size does.
static id drip_home, drip_part[3];
static id number(double v) { return SEND(id, double)((id)objc_getClass("NSNumber"), s("numberWithDouble:"), v); }
static void moves(id layer, const char *what, const double *v, const double *t, const int *gains, int n, double long_s) {
    id list = get((id)objc_getClass("NSMutableArray"), "array"), times = get((id)objc_getClass("NSMutableArray"), "array"), ways = get((id)objc_getClass("NSMutableArray"), "array");
    for (int i = 0; i < n; i++) {
        SEND(void, id)(list, s("addObject:"), number(v[i])); SEND(void, id)(times, s("addObject:"), number(t[i] / long_s));
        // Gaining speed evenly, as what falls does, or straight.
        float a = gains[i] ? 0 : 1.0f / 3, b = gains[i] ? 1.0f / 3 : 2.0f / 3;
        if (i < n - 1) SEND(void, id)(ways, s("addObject:"), SEND(id, float, float, float, float)((id)objc_getClass("CAMediaTimingFunction"), s("functionWithControlPoints::::"), 1.0f / 3, a, 2.0f / 3, b));
    }
    id key = SEND(id, const char *)((id)objc_getClass("NSString"), s("stringWithUTF8String:"), what);
    id move = SEND(id, id)((id)objc_getClass("CAKeyframeAnimation"), s("animationWithKeyPath:"), key);
    SEND(void, id)(move, s("setValues:"), list); SEND(void, id)(move, s("setKeyTimes:"), times); SEND(void, id)(move, s("setTimingFunctions:"), ways);
    SEND(void, double)(move, s("setDuration:"), long_s);
    SEND(void, id, id)(layer, s("addAnimation:forKey:"), move, key);
}
void parcel_drip(double x, double wide, double far, double more, double ground, double swell, double fall, double splash, double size, uint32_t rgb) {
    id view = nil, wins = get(get((id)objc_getClass("NSApplication"), "sharedApplication"), "windows");
    for (unsigned long i = 0; i < count(wins) && !view; i++) view = drawn_view(get(at(wins, i), "contentView"));
    id under = view ? get(view, "layer") : nil, turn = (id)objc_getClass("CATransaction");
    if (!under || !turn) return;
    get(turn, "begin");
    SEND(void, BOOL)(turn, s("setDisableActions:"), YES);
    if (!drip_home) {
        drip_home = get(get((id)objc_getClass("CALayer"), "layer"), "retain");
        for (int i = 0; i < 3; i++) { drip_part[i] = get(get((id)objc_getClass("CALayer"), "layer"), "retain"); SEND(void, id)(drip_home, s("addSublayer:"), drip_part[i]); }
    }
    if (get(drip_home, "superlayer") != under) SEND(void, id)(under, s("addSublayer:"), drip_home);
    SEND(void, CGRect)(drip_home, s("setFrame:"), SEND(CGRect)(under, s("bounds")));
    SEND(void, BOOL)(drip_home, s("setGeometryFlipped:"), !SEND(BOOL)(under, s("contentsAreFlipped")));
    double k = size, all = swell + fall + splash, drop = wide + 1, tail = wide + 4, low = far - drop - 0.5;
    CGFloat dye[4] = {(rgb >> 16 & 255) / 255.0, (rgb >> 8 & 255) / 255.0, (rgb & 255) / 255.0, 1};
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB); CGColorRef color = CGColorCreate(space, dye);
    CGRect box[3] = {CGRectMake(x * k, (far - tail) * k, wide * k, tail * k), CGRectMake((x - 0.5) * k, low * k, drop * k, (drop + 1) * k), CGRectMake((x + wide / 2) * k, (ground - 3) * k, drop * k, 2.5 * k)};
    for (int i = 0; i < 3; i++) {
        id l = drip_part[i];
        get(l, "removeAllAnimations");
        SEND(void, CGPoint)(l, s("setAnchorPoint:"), CGPointMake(i == 2 ? 0.5 : 0, 0));
        SEND(void, CGRect)(l, s("setBounds:"), CGRectMake(0, 0, box[i].size.width, box[i].size.height));
        SEND(void, CGPoint)(l, s("setPosition:"), box[i].origin);
        SEND(void, double)(l, s("setCornerRadius:"), (i == 2 ? 1.25 : i ? drop / 2 : wide / 2) * k);
        SEND(void, CGColorRef)(l, s("setBackgroundColor:"), color);
        SEND(void, float)(l, s("setOpacity:"), 0);
    }
    CGColorRelease(color); CGColorSpaceRelease(space);
    double land = swell + fall, back = swell + 0.25 < all ? swell + 0.25 : all;
    int gain[5] = {1, 1, 0, 0, 0}, even[5] = {0};
    moves(drip_part[0], "opacity", (double[]){1, 1, 0, 0}, (double[]){0, back, back, all}, even, 4, all);
    moves(drip_part[0], "bounds.size.height", (double[]){tail * k, (tail + more) * k, tail * k, tail * k}, (double[]){0, swell, back, all}, (int[]){1, 0, 0, 0}, 4, all);
    moves(drip_part[1], "opacity", (double[]){1, 1, 0, 0}, (double[]){0, land, land, all}, even, 4, all);
    moves(drip_part[1], "position.y", (double[]){low * k, (low + more) * k, (ground - drop - 1) * k, (ground - drop - 1) * k}, (double[]){0, swell, land, all}, gain, 4, all);
    moves(drip_part[2], "opacity", (double[]){0, 0, 1, 0}, (double[]){0, land, land, all}, even, 4, all);
    moves(drip_part[2], "bounds.size.width", (double[]){drop * k, drop * k, (drop + 9) * k}, (double[]){0, land, all}, even, 3, all);
    get(turn, "commit");
    get(turn, "flush");
}

int32_t parcel_still(void) {
    id space = get((id)objc_getClass("NSWorkspace"), "sharedWorkspace");
    return space && SEND(BOOL)(space, s("accessibilityDisplayShouldReduceMotion")) ? 1 : 0;
}

// The item in the menu bar: Parcel's p and how many dev processes run. A click asks for the panel, a right click for a
// short menu; both are kept for the loop. 1 the panel, 2 the window, 3 take the item away.
static id tray, tray_target;
static int tray_said;

static void show_window(void) {
    id app = get((id)objc_getClass("NSApplication"), "sharedApplication");
    SEND(void, BOOL)(app, s("activateIgnoringOtherApps:"), YES);
    id wins = get(app, "windows");
    for (unsigned long i = 0; i < count(wins); i++) {
        id w = at(wins, i);
        if (!drawn_view(get(w, "contentView"))) continue;
        if (SEND(BOOL)(w, s("isMiniaturized"))) SEND(void, id)(w, s("deminiaturize:"), nil);
        SEND(void, id)(w, s("makeKeyAndOrderFront:"), nil);
    }
}

static id text(const char *t) { return SEND(id, const char *)((id)objc_getClass("NSString"), s("stringWithUTF8String:"), t); }
static void tray_open(id self, SEL cmd, id from) { (void)self; (void)cmd; (void)from; show_window(); tray_said = 2; wake(); }
static void tray_hide(id self, SEL cmd, id from) { (void)self; (void)cmd; (void)from; tray_said = 3; wake(); }
static void tray_click(id self, SEL cmd, id from) {
    (void)cmd;
    id e = get(get((id)objc_getClass("NSApplication"), "sharedApplication"), "currentEvent");
    bool right = e && (SEND(unsigned long)(e, s("type")) == 4 || (SEND(unsigned long)(e, s("modifierFlags")) & (1ul << 18)));
    if (!right) { show_window(); tray_said = 1; wake(); return; }
    id menu = get(get((id)objc_getClass("NSMenu"), "alloc"), "init");
    id a = SEND(id, id, SEL, id)(menu, s("addItemWithTitle:action:keyEquivalent:"), text("Open Parcel Blood"), s("trayOpen:"), text(""));
    SEND(void, id)(menu, s("addItem:"), get((id)objc_getClass("NSMenuItem"), "separatorItem"));
    id b = SEND(id, id, SEL, id)(menu, s("addItemWithTitle:action:keyEquivalent:"), text("Hide from menu bar"), s("trayHide:"), text(""));
    SEND(void, id)(a, s("setTarget:"), self);
    SEND(void, id)(b, s("setTarget:"), self);
    SEND(BOOL, id, CGPoint, id)(menu, s("popUpMenuPositioningItem:atLocation:inView:"), nil, CGPointMake(0, SEND(CGRect)(from, s("bounds")).size.height + 5), from);
    SEND(void)(menu, s("release"));
}

// The logo's p, drawn as in the other Parcel's tray-parcel.svg; the system gives it the menu bar's colour.
static id tray_picture(void) {
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = CGBitmapContextCreate(NULL, 36, 44, 8, 0, rgb, kCGImageAlphaPremultipliedLast);
    CGColorSpaceRelease(rgb);
    if (!c) return nil;
    double k = 32.0 / 562.0;
    CGContextTranslateCTM(c, (36 - 420 * k) / 2, 38);
    CGContextScaleCTM(c, k, -k);
    CGContextTranslateCTM(c, -302, -232);
    CGContextSetRGBFillColor(c, 0, 0, 0, 1);
    CGContextFillRect(c, CGRectMake(306, 442, 92, 302));
    CGContextFillEllipseInRect(c, CGRectMake(306, 698, 92, 92));
    CGContextFillEllipseInRect(c, CGRectMake(306, 236, 412, 412));
    CGContextSetBlendMode(c, kCGBlendModeClear);
    CGContextFillEllipseInRect(c, CGRectMake(398, 328, 228, 228));
    CGImageRef drawn = CGBitmapContextCreateImage(c);
    CGContextRelease(c);
    id image = SEND(id, CGImageRef, CGSize)(get((id)objc_getClass("NSImage"), "alloc"), s("initWithCGImage:size:"), drawn, CGSizeMake(18, 22));
    CGImageRelease(drawn);
    SEND(void, BOOL)(image, s("setTemplate:"), YES);
    return image;
}

static void put_text(id to, const char *how, const uint8_t *t, size_t n) {
    char line[256];
    if (n >= sizeof line) n = sizeof line - 1;
    memcpy(line, t, n); line[n] = 0;
    id made = text(line);
    if (made) SEND(void, id)(to, s(how), made);
}

void parcel_tray(int32_t on, const uint8_t *title, size_t title_n, const uint8_t *tip, size_t tip_n) {
    id bar = get((id)objc_getClass("NSStatusBar"), "systemStatusBar");
    if (!bar) return;
    if (!on) { if (tray) { SEND(void, id)(bar, s("removeStatusItem:"), tray); get(tray, "release"); tray = nil; } return; }
    if (!tray) {
        if (!tray_target) {
            Class c = objc_allocateClassPair(objc_getClass("NSObject"), "ParcelTray", 0);
            class_addMethod(c, s("trayClick:"), (IMP)tray_click, "v@:@");
            class_addMethod(c, s("trayOpen:"), (IMP)tray_open, "v@:@");
            class_addMethod(c, s("trayHide:"), (IMP)tray_hide, "v@:@");
            objc_registerClassPair(c);
            tray_target = get(get((id)c, "alloc"), "init");
        }
        tray = get(SEND(id, double)(bar, s("statusItemWithLength:"), -1.0), "retain");
        id button = get(tray, "button"), image = tray_picture();
        SEND(void, id)(button, s("setImage:"), image);
        if (image) get(image, "release");
        SEND(void, unsigned long)(button, s("setImagePosition:"), 2);
        SEND(void, id)(button, s("setTarget:"), tray_target);
        SEND(void, SEL)(button, s("setAction:"), s("trayClick:"));
        SEND(long, unsigned long)(button, s("sendActionOn:"), (1ul << 2) | (1ul << 4));
    }
    id button = get(tray, "button");
    put_text(button, "setTitle:", title, title_n);
    put_text(button, "setToolTip:", tip, tip_n);
}

int32_t parcel_tray_news(void) { int n = tray_said; tray_said = 0; return n; }


// The menus at the top of the screen. What has a key is told as that key, so it does exactly what the
// key does wherever the person is; the rest has a number. `code` is the key's place on the keyboard.
typedef struct { const char *name, *key; unsigned long mods; unsigned short code; const char *act; int say; } Item;
#define CMD (1ul << 20)
#define ALT (1ul << 19)
#define SHIFT (1ul << 17)
#define CTRL (1ul << 18)
static int menu_said;
static id menu_target, menu_bar;
static const Item app_items[] = {
    {"About Parcel Blood", "", 0, 0, 0, 1}, {"Check for Updates\u2026", "", 0, 0, 0, 2}, {0}, {"Settings\u2026", ",", CMD, 43}, {0},
    {"Hide Parcel Blood", "h", CMD, 0, "hide:"}, {"Hide Others", "h", CMD | ALT, 0, "hideOtherApplications:"}, {"Show All", "", 0, 0, "unhideAllApplications:"}, {0}, {"Quit Parcel Blood", "q", CMD, 12} };
static const Item file_items[] = {
    {"New Window", "n", CMD | ALT, 45}, {"New Connection\u2026", "n", CMD, 45}, {"New Terminal", "t", CMD, 17}, {"Open Folder\u2026", "o", CMD, 31}, {"Import Connections\u2026", "", 0, 0, 0, 3}, {0},
    {"Save", "s", CMD, 1}, {"Close Tab", "w", CMD, 13}, {"Reopen Closed Tab", "t", CMD | SHIFT, 17} };
static const Item edit_items[] = { {"Undo", "z", CMD, 6}, {"Redo", "z", CMD | SHIFT, 6}, {0}, {"Cut", "x", CMD, 7}, {"Copy", "c", CMD, 8}, {"Paste", "v", CMD, 9}, {"Select All", "a", CMD, 0} };
static const Item view_items[] = {
    {"Search\u2026", "k", CMD, 40}, {"Go to Folder\u2026", "g", CMD | SHIFT, 5}, {"Goals", "g", CMD | ALT, 5}, {"Disk Cleanup\u2026", "d", CMD | ALT, 2}, {"Add a Note\u2026", "n", CMD | SHIFT, 45}, {0},
    {"Toggle Sidebar", "b", CMD, 11}, {"Toggle Right Panel", "b", CMD | ALT, 11}, {"Toggle Terminal", "`", CTRL, 50}, {0},
    {"Next Tab", "\uf703", CMD | ALT, 124}, {"Previous Tab", "\uf702", CMD | ALT, 123}, {"Next Project", "\uf701", CMD | ALT, 125}, {"Previous Project", "\uf700", CMD | ALT, 126},
    {"Next Session Waiting for You", "\r", CMD | ALT, 36}, {"All Agents", "o", CMD | ALT, 31}, {"Chat or Terminal", "j", CMD | SHIFT, 38} };
static const Item window_items[] = { {"Minimize", "m", CMD, 0, "performMiniaturize:"}, {"Zoom", "", 0, 0, "performZoom:"} };
#define MENUS 5
static const struct { const char *name; const Item *items; int n; } menus[MENUS] = {
    {"Parcel Blood", app_items, sizeof app_items / sizeof *app_items}, {"File", file_items, sizeof file_items / sizeof *file_items}, {"Edit", edit_items, sizeof edit_items / sizeof *edit_items},
    {"View", view_items, sizeof view_items / sizeof *view_items}, {"Window", window_items, sizeof window_items / sizeof *window_items} };

static void menu_pick(id self, SEL cmd, id from) {
    (void)self; (void)cmd;
    long tag = SEND(long)(from, s("tag"));
    const Item *it = &menus[tag / 100].items[tag % 100];
    if (it->say) menu_said = it->say;
    else {
        const unsigned char *k = (const unsigned char *)it->key;
        int key = k[0] < 0x80 ? k[0] : (k[0] & 15) << 12 | (k[1] & 63) << 6 | (k[2] & 63);
        menu_said = 1 << 30 | (it->mods & CMD ? 1 : 0) << 20 | (it->mods & SHIFT ? 2 : 0) << 20 | (it->mods & ALT ? 4 : 0) << 20 | (it->mods & CTRL ? 8 : 0) << 20 | key;
    }
    wake();
}

static void make_menus(void) {
    id app = get((id)objc_getClass("NSApplication"), "sharedApplication");
    if (menu_bar && get(app, "mainMenu") == menu_bar) return;
    if (!menu_bar) {
        Class c = objc_allocateClassPair(objc_getClass("NSObject"), "ParcelMenus", 0);
        class_addMethod(c, s("menuPick:"), (IMP)menu_pick, "v@:@");
        objc_registerClassPair(c);
        menu_target = get(get((id)c, "alloc"), "init");
        menu_bar = get(get((id)objc_getClass("NSMenu"), "alloc"), "init");
        for (int m = 0; m < MENUS; m++) {
            id menu = SEND(id, id)(get((id)objc_getClass("NSMenu"), "alloc"), s("initWithTitle:"), text(menus[m].name));
            for (int i = 0; i < menus[m].n; i++) {
                const Item *it = &menus[m].items[i];
                if (!it->name) { SEND(void, id)(menu, s("addItem:"), get((id)objc_getClass("NSMenuItem"), "separatorItem")); continue; }
                id line = SEND(id, id, SEL, id)(menu, s("addItemWithTitle:action:keyEquivalent:"), text(it->name), it->act ? s(it->act) : s("menuPick:"), text(it->key));
                SEND(void, unsigned long)(line, s("setKeyEquivalentModifierMask:"), it->mods);
                // The keys are the app's own on every keyboard, so the menu shows the same ones.
                if (SEND(BOOL, SEL)(line, s("respondsToSelector:"), s("setAllowsAutomaticKeyEquivalentLocalization:"))) SEND(void, BOOL)(line, s("setAllowsAutomaticKeyEquivalentLocalization:"), NO);
                if (!it->act) { SEND(void, id)(line, s("setTarget:"), menu_target); SEND(void, long)(line, s("setTag:"), m * 100 + i); }
            }
            id top = SEND(id, id, SEL, id)(menu_bar, s("addItemWithTitle:action:keyEquivalent:"), text(menus[m].name), (SEL)0, text(""));
            SEND(void, id)(top, s("setSubmenu:"), menu);
            if (m == MENUS - 1) SEND(void, id)(app, s("setWindowsMenu:"), menu);
            get(menu, "release");
        }
    }
    SEND(void, id)(app, s("setMainMenu:"), menu_bar);
}
int32_t parcel_menu_news(void) { make_menus(); int n = menu_said; menu_said = 0; return n; }

// Where a folder is now, whatever it is called: macOS opens it by its number on the disk of what is left of its old path.
uint64_t parcel_where(const uint8_t *was, size_t n, uint64_t id, uint8_t *out, size_t room) {
    char path[1024], vol[80], now[1024];
    struct stat st;
    if (!id || !n || n >= sizeof path || was[0] != '/') return 0;
    memcpy(path, was, n); path[n] = 0;
    while (stat(path, &st) != 0) {
        char *cut = strrchr(path, '/');
        if (!cut || (cut == path && !path[1])) return 0;
        cut[cut == path] = 0;
    }
    snprintf(vol, sizeof vol, "/.vol/%d/%llu", (int)st.st_dev, (unsigned long long)id);
    int fd = open(vol, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    bool ok = fstat(fd, &st) == 0 && S_ISDIR(st.st_mode) && fcntl(fd, F_GETPATH, now) == 0;
    close(fd);
    size_t len = ok ? strlen(now) : 0;
    if (!len || len > room) return 0;
    memcpy(out, now, len);
    return len;
}

// The process this app started on the terminal whose other end is `fd`.
uint64_t parcel_child_on(int32_t fd) {
    char name[128];
    struct stat st;
    if (ptsname_r(fd, name, sizeof name) != 0 || stat(name, &st) != 0) return 0;
    static pid_t ids[1024];
    memset(ids, 0, sizeof ids);
    if (proc_listchildpids(getpid(), ids, sizeof ids) <= 0) return 0;
    for (size_t i = 0; i < 1024 && ids[i]; i++) {
        struct proc_bsdinfo b;
        if (proc_pidinfo(ids[i], PROC_PIDTBSDINFO, 0, &b, sizeof b) == (int)sizeof b && b.e_tdev == (uint32_t)st.st_rdev) return (uint64_t)ids[i];
    }
    return 0;
}
