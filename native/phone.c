// The phone's link: one outgoing WebSocket, made by the system's own networking, so TLS, proxies and certificates are the
// system's. It lives on the system's threads; what comes in waits here as a list until the loop takes it. Also the
// pairing code's squares, from the system's own generator.
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SEND(ret, ...) ((ret (*)(id, SEL, ##__VA_ARGS__))objc_msgSend)
static SEL s(const char *n) { return sel_registerName(n); }
static id get(id o, const char *n) { return SEND(id)(o, s(n)); }
static id cls(const char *n) { return (id)objc_getClass(n); }

void parcel_wake(void);

// 'o' it opened, 'c' it is gone (and why), 't' a text, 'b' bytes, 'p' an answer to a ping.
struct news { struct news *next; size_t n; uint8_t data[]; };
static struct news *first, *last;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static id session, task;

static void told(id from, char kind, const void *data, size_t n) {
    struct news *e = malloc(sizeof *e + n + 1);
    if (!e) return;
    e->next = NULL; e->n = n + 1; e->data[0] = (uint8_t)kind;
    if (n) memcpy(e->data + 1, data, n);
    pthread_mutex_lock(&lock);
    bool ours = from == task;
    if (ours) { if (last) last->next = e; else first = e; last = e; }
    pthread_mutex_unlock(&lock);
    if (!ours) { free(e); return; }
    // Only a window that runs has a loop to wake.
    id *app = (id *)dlsym(RTLD_DEFAULT, "NSApp");
    if (app && *app) parcel_wake();
}

static void told_text(id from, char kind, id text) {
    const char *t = text ? SEND(const char *)(text, s("UTF8String")) : NULL;
    told(from, kind, t ? t : "", t ? strlen(t) : 0);
}

static void opened(id self, SEL cmd, id ses, id t, id protocol) { (void)self; (void)cmd; (void)ses; (void)protocol; told(t, 'o', NULL, 0); }
static void closed(id self, SEL cmd, id ses, id t, long code, id reason) { (void)self; (void)cmd; (void)ses; (void)code; (void)reason; told(t, 'c', NULL, 0); }
static void ended(id self, SEL cmd, id ses, id t, id error) { (void)self; (void)cmd; (void)ses; told_text(t, 'c', error ? get(error, "localizedDescription") : nil); }

static void listen_on(id t) {
    SEND(void, id)(t, s("receiveMessageWithCompletionHandler:"), (id)^(id msg, id error) {
        if (error || !msg) return;
        if (SEND(long)(msg, s("type")) == 0) {
            id data = get(msg, "data");
            told(t, 'b', SEND(const void *)(data, s("bytes")), SEND(unsigned long)(data, s("length")));
        } else told_text(t, 't', get(msg, "string"));
        listen_on(t);
    });
}

void parcel_link_close(void) {
    pthread_mutex_lock(&lock);
    id old = task;
    struct news *e = first;
    task = nil; first = last = NULL;
    pthread_mutex_unlock(&lock);
    while (e) { struct news *next = e->next; free(e); e = next; }
    if (old) { SEND(void, long, id)(old, s("cancelWithCloseCode:reason:"), 1000, nil); get(old, "release"); }
}

// Opens the link, ending the one before. 0 when the address can't be one.
int32_t parcel_link_open(const uint8_t *url, size_t n) {
    parcel_link_close();
    char line[2048];
    if (n == 0 || n >= sizeof line) return 0;
    memcpy(line, url, n); line[n] = 0;
    id text = SEND(id, const char *)(cls("NSString"), s("stringWithUTF8String:"), line);
    id address = text ? SEND(id, id)(cls("NSURL"), s("URLWithString:"), text) : nil;
    if (!address || !get(address, "host")) return 0;
    if (!session) {
        Class c = objc_allocateClassPair(objc_getClass("NSObject"), "ParcelLink", 0);
        if (!c) return 0;
        class_addMethod(c, s("URLSession:webSocketTask:didOpenWithProtocol:"), (IMP)opened, "v@:@@@");
        class_addMethod(c, s("URLSession:webSocketTask:didCloseWithCode:reason:"), (IMP)closed, "v@:@@q@");
        class_addMethod(c, s("URLSession:task:didCompleteWithError:"), (IMP)ended, "v@:@@@");
        objc_registerClassPair(c);
        id how = get(cls("NSURLSessionConfiguration"), "ephemeralSessionConfiguration");
        SEND(void, double)(how, s("setTimeoutIntervalForRequest:"), 75.0);
        id ears = get(get((id)c, "alloc"), "init");
        session = get(SEND(id, id, id, id)(cls("NSURLSession"), s("sessionWithConfiguration:delegate:delegateQueue:"), how, ears, nil), "retain");
    }
    id t = get(SEND(id, id)(session, s("webSocketTaskWithURL:"), address), "retain");
    if (!t) return 0;
    // Photos come from the phone in one message.
    SEND(void, long)(t, s("setMaximumMessageSize:"), 64l << 20);
    pthread_mutex_lock(&lock);
    task = t;
    pthread_mutex_unlock(&lock);
    listen_on(t);
    SEND(void)(t, s("resume"));
    return 1;
}

void parcel_link_send(int32_t as_text, const uint8_t *data, size_t n) {
    if (!task) return;
    id msg = get(cls("NSURLSessionWebSocketMessage"), "alloc");
    if (as_text) {
        id text = SEND(id, const void *, unsigned long, unsigned long)(get(cls("NSString"), "alloc"), s("initWithBytes:length:encoding:"), data, n, 4);
        if (!text) { get(msg, "release"); return; }
        msg = SEND(id, id)(msg, s("initWithString:"), text);
        get(text, "release");
    } else {
        id bytes = SEND(id, const void *, unsigned long)(cls("NSData"), s("dataWithBytes:length:"), data, n);
        msg = SEND(id, id)(msg, s("initWithData:"), bytes);
    }
    SEND(void, id, id)(task, s("sendMessage:completionHandler:"), msg, (id)^(id error) { (void)error; });
    get(msg, "release");
}

void parcel_link_ping(void) {
    id t = task;
    if (!t) return;
    SEND(void, id)(t, s("sendPingWithPongReceiveHandler:"), (id)^(id error) { if (!error) told(t, 'p', NULL, 0); });
}

// How long the next piece of news is, 0 for none; `next` takes it.
uint64_t parcel_link_due(void) {
    pthread_mutex_lock(&lock);
    uint64_t n = first ? first->n : 0;
    pthread_mutex_unlock(&lock);
    return n;
}
uint64_t parcel_link_next(uint8_t *out, size_t cap) {
    pthread_mutex_lock(&lock);
    struct news *e = first;
    if (e && e->n <= cap) { first = e->next; if (!first) last = NULL; } else e = NULL;
    pthread_mutex_unlock(&lock);
    if (!e) return 0;
    uint64_t n = e->n;
    memcpy(out, e->data, e->n);
    free(e);
    return n;
}

// A text as a QR code, a byte for each square (1 dark), with a border of one light square. Its side, 0 when it can't.
uint64_t parcel_qr(const uint8_t *text, size_t n, uint8_t *out, size_t cap) {
    static void *lib;
    if (!lib) lib = dlopen("/System/Library/Frameworks/CoreImage.framework/CoreImage", RTLD_LAZY);
    if (!lib) return 0;
    id make = SEND(id, id)(cls("CIFilter"), s("filterWithName:"), SEND(id, const char *)(cls("NSString"), s("stringWithUTF8String:"), "CIQRCodeGenerator"));
    if (!make) return 0;
    id key = SEND(id, const char *)(cls("NSString"), s("stringWithUTF8String:"), "inputMessage");
    id level = SEND(id, const char *)(cls("NSString"), s("stringWithUTF8String:"), "inputCorrectionLevel");
    SEND(void, id, id)(make, s("setValue:forKey:"), SEND(id, const void *, unsigned long)(cls("NSData"), s("dataWithBytes:length:"), text, n), key);
    SEND(void, id, id)(make, s("setValue:forKey:"), SEND(id, const char *)(cls("NSString"), s("stringWithUTF8String:"), "M"), level);
    id image = get(make, "outputImage");
    if (!image) return 0;
    CGRect box = SEND(CGRect)(image, s("extent"));
    size_t side = (size_t)box.size.width;
    if (side == 0 || side > 200 || side * side > cap) return 0;
    id ctx = SEND(id, id)(cls("CIContext"), s("contextWithOptions:"), nil);
    CGImageRef drawn = SEND(CGImageRef, id, CGRect)(ctx, s("createCGImage:fromRect:"), image, box);
    if (!drawn) return 0;
    uint8_t *rgba = calloc(side * side, 4);
    CGColorSpaceRef rgb = CGColorSpaceCreateDeviceRGB();
    CGContextRef c = rgba ? CGBitmapContextCreate(rgba, side, side, 8, side * 4, rgb, kCGImageAlphaPremultipliedLast) : NULL;
    if (c) {
        CGContextSetInterpolationQuality(c, kCGInterpolationNone);
        CGContextDrawImage(c, CGRectMake(0, 0, side, side), drawn);
        CGContextRelease(c);
        for (size_t i = 0; i < side * side; i++) out[i] = rgba[i * 4] < 128 ? 1 : 0;
    }
    CGColorSpaceRelease(rgb);
    CGImageRelease(drawn);
    free(rgba);
    return c ? side : 0;
}
