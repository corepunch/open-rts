#include <CoreText/CoreText.h>

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const uint8_t *pixels;
    int width, height;
} FilmGlyphs;

static struct {
    char text[440];
    int size, weight;
    FilmGlyphs mask;
} cache[140];
static size_t count;

FilmGlyphs FilmText(const char *text, int size, int weight)
{
    for (size_t i = 0; i < count; ++i)
        if (cache[i].size == size && cache[i].weight == weight && !strcmp(cache[i].text, text))
            return cache[i].mask;
    if (count == sizeof cache / sizeof *cache || strlen(text) >= sizeof cache[0].text)
        return (FilmGlyphs){0};

    CFStringRef string = CFStringCreateWithCString(NULL, text, kCFStringEncodingUTF8);
    if (!string) return (FilmGlyphs){0};
    CFArrayRef rows = CFStringCreateArrayBySeparatingStrings(NULL, string, CFSTR("\n"));
    CFRelease(string);
    CTFontRef font = CTFontCreateWithName(
        weight ? CFSTR("HelveticaNeue-Medium") : CFSTR("HelveticaNeue"), size, NULL);
    if (!rows || !font) {
        if (rows) CFRelease(rows);
        if (font) CFRelease(font);
        return (FilmGlyphs){0};
    }

    const void *keys[] = { kCTFontAttributeName, kCTForegroundColorFromContextAttributeName };
    const void *values[] = { font, kCFBooleanTrue };
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2,
        &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFMutableArrayRef lines = CFArrayCreateMutable(NULL, 0, &kCFTypeArrayCallBacks);
    int advance = (int)ceil(CTFontGetAscent(font) + CTFontGetDescent(font) + 3);
    int ascent = (int)ceil(CTFontGetAscent(font));
    CFIndex row_count = CFArrayGetCount(rows);
    int w = 0, h = (int)row_count * advance + 4;
    for (CFIndex row = 0; row < row_count; ++row) {
        CFAttributedStringRef run = CFAttributedStringCreate(
            NULL, CFArrayGetValueAtIndex(rows, row), attributes);
        CTLineRef line = CTLineCreateWithAttributedString(run);
        CFRelease(run);
        CFArrayAppendValue(lines, line);
        int width = (int)ceil(CTLineGetTypographicBounds(line, NULL, NULL, NULL));
        CFRelease(line);
        if (width > w) w = width;
    }
    CFRelease(attributes);
    CFRelease(rows);
    CFRelease(font);

    w += 4;
    uint8_t *pixels = calloc((size_t)w, (size_t)h);
    CGColorSpaceRef grey = CGColorSpaceCreateDeviceGray();
    CGContextRef ctx = pixels ? CGBitmapContextCreate(pixels, w, h, 8, w, grey, kCGImageAlphaNone) : NULL;
    CGColorSpaceRelease(grey);
    if (!ctx) {
        CFRelease(lines);
        free(pixels);
        return (FilmGlyphs){0};
    }

    CGContextSetShouldAntialias(ctx, true);
    CGContextSetShouldSmoothFonts(ctx, false);
    CGContextSetGrayFillColor(ctx, 1, 1);
    CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
    for (CFIndex row = 0; row < row_count; ++row) {
        CGContextSetTextPosition(ctx, 2, h - 2 - ascent - row * advance);
        CTLineDraw(CFArrayGetValueAtIndex(lines, row), ctx);
    }
    CGContextRelease(ctx);
    CFRelease(lines);
    size_t index = count++;
    strcpy(cache[index].text, text);
    cache[index].size = size;
    cache[index].weight = weight;
    cache[index].mask = (FilmGlyphs){pixels, w, h};
    return cache[index].mask;
}
