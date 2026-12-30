// Passwords the person chose to remember, in the macOS keychain. A run that only draws pictures (tests) keeps them in
// memory instead and never touches the keychain.
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SERVICE CFSTR("com.insya.parcel.blood.connections")

static struct { char who[200]; char what[600]; size_t n; } fake[16];
// The stand-in begins with what PARCEL_BLOOD_VAULT says, "who=what".
static int fakes(void) {
    static int begun = 0;
    if (!getenv("PARCEL_BLOOD_SHOT")) return 0;
    const char *e = getenv("PARCEL_BLOOD_VAULT"), *eq = e ? strchr(e, '=') : NULL;
    if (!begun && eq && (size_t)(eq - e) < sizeof fake[0].who && strlen(eq + 1) <= sizeof fake[0].what) {
        memcpy(fake[0].who, e, (size_t)(eq - e)); fake[0].n = strlen(eq + 1); memcpy(fake[0].what, eq + 1, fake[0].n);
    }
    begun = 1;
    return 1;
}
static int fake_place(const uint8_t *who, size_t n) {
    for (int i = 0; i < 16; i++) if (strlen(fake[i].who) == n && n && !memcmp(fake[i].who, who, n)) return i;
    return -1;
}

static CFMutableDictionaryRef item(const uint8_t *who, size_t n) {
    CFStringRef name = CFStringCreateWithBytes(NULL, who, (CFIndex)n, kCFStringEncodingUTF8, false);
    if (!name) return NULL;
    CFMutableDictionaryRef d = CFDictionaryCreateMutable(NULL, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(d, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(d, kSecAttrService, SERVICE);
    CFDictionarySetValue(d, kSecAttrAccount, name);
    CFRelease(name);
    return d;
}

// 1 when it is there now.
int32_t parcel_vault_keep(const uint8_t *who, size_t wn, const uint8_t *what, size_t n) {
    if (fakes()) {
        int i = fake_place(who, wn);
        for (int k = 0; i < 0 && k < 16; k++) if (!fake[k].who[0]) i = k;
        if (i < 0 || !wn || wn >= sizeof fake[i].who || n > sizeof fake[i].what) return 0;
        memcpy(fake[i].who, who, wn); fake[i].who[wn] = 0; memcpy(fake[i].what, what, n); fake[i].n = n;
        return 1;
    }
    CFMutableDictionaryRef q = item(who, wn);
    if (!q) return 0;
    CFDataRef data = CFDataCreate(NULL, what, (CFIndex)n);
    const void *k[] = { kSecValueData }, *v[] = { data };
    CFDictionaryRef change = CFDictionaryCreate(NULL, k, v, 1, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    OSStatus r = SecItemUpdate(q, change);
    if (r == errSecItemNotFound) {
        CFDictionarySetValue(q, kSecValueData, data);
        CFDictionarySetValue(q, kSecAttrLabel, CFSTR("Parcel Blood connection"));
        r = SecItemAdd(q, NULL);
    }
    CFRelease(change); CFRelease(data); CFRelease(q);
    return r == errSecSuccess;
}

// How long it is, with it in `out`; 0 when there is none or the person said no.
uint64_t parcel_vault_read(const uint8_t *who, size_t wn, uint8_t *out, size_t cap) {
    if (fakes()) {
        int i = fake_place(who, wn);
        if (i < 0 || fake[i].n > cap) return 0;
        memcpy(out, fake[i].what, fake[i].n);
        return fake[i].n;
    }
    CFMutableDictionaryRef q = item(who, wn);
    if (!q) return 0;
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFTypeRef found = NULL;
    uint64_t n = 0;
    if (SecItemCopyMatching(q, &found) == errSecSuccess && found) {
        CFIndex len = CFDataGetLength((CFDataRef)found);
        if ((size_t)len <= cap) { memcpy(out, CFDataGetBytePtr((CFDataRef)found), (size_t)len); n = (uint64_t)len; }
    }
    if (found) CFRelease(found);
    CFRelease(q);
    return n;
}

int32_t parcel_vault_drop(const uint8_t *who, size_t wn) {
    if (fakes()) { int i = fake_place(who, wn); if (i >= 0) memset(&fake[i], 0, sizeof fake[i]); return 1; }
    CFMutableDictionaryRef q = item(who, wn);
    if (!q) return 0;
    OSStatus r = SecItemDelete(q);
    CFRelease(q);
    return r == errSecSuccess || r == errSecItemNotFound;
}
