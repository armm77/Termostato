/* Dibuja el icono. Uso: icono carpeta.iconset */
#import <Cocoa/Cocoa.h>
static NSColor *C(int hex) { return [NSColor colorWithSRGBRed:(hex >> 16) / 255.0 green:(hex >> 8 & 255) / 255.0 blue:(hex & 255) / 255.0 alpha:1]; }
static void Draw(void) {                       /* lienzo de 1024 */
    NSBezierPath *box = [NSBezierPath bezierPathWithRoundedRect:NSMakeRect(100, 100, 824, 824) xRadius:186 yRadius:186];
    [NSGraphicsContext saveGraphicsState];
    NSShadow *sh = [NSShadow new];
    sh.shadowColor = [NSColor colorWithWhite:0 alpha:0.35]; sh.shadowBlurRadius = 24; sh.shadowOffset = NSMakeSize(0, -12);
    [sh set];
    [C(0x1c2733) setFill];
    [box fill];
    [NSGraphicsContext restoreGraphicsState];
    [[[NSGradient alloc] initWithStartingColor:C(0x3c4d60) endingColor:C(0x141c26)] drawInBezierPath:box angle:-90];

    NSPoint c = NSMakePoint(512, 480);
    /* Esfera: de frio a caliente, 240 grados. */
    NSGradient *g = [[NSGradient alloc] initWithColors:@[ C(0x35b6ff), C(0x3ddc97), C(0xffd23f), C(0xff8a2b), C(0xff3b30) ]];
    for (int i = 0; i < 240; i++) {
        NSBezierPath *p = [NSBezierPath bezierPath];
        [p appendBezierPathWithArcWithCenter:c radius:292 startAngle:210 - i endAngle:210 - i - 1.6 clockwise:YES];
        p.lineWidth = 78;
        [[g interpolatedColorAtLocation:i / 239.0] setStroke];
        [p stroke];
    }
    for (int k = 0; k < 2; k++) {
        double a = (k ? -30 : 210) * M_PI / 180;
        [(k ? C(0xff3b30) : C(0x35b6ff)) setFill];
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(c.x + 292 * cos(a) - 39, c.y + 292 * sin(a) - 39, 78, 78)] fill];
    }
    /* Termometro. */
    [NSColor.whiteColor setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(452, 330, 120, 360) xRadius:60 yRadius:60] fill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(407, 235, 210, 210)] fill];
    [C(0xff3b30) setFill];
    [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(442, 270, 140, 140)] fill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(484, 330, 56, 240) xRadius:28 yRadius:28] fill];
}
int main(int argc, char **argv) {
    @autoreleasepool {
        if (argc < 2) return 2;
        int sizes[] = { 16, 32, 128, 256, 512 };
        for (int i = 0; i < 5; i++) for (int x = 1; x <= 2; x++) {
            int n = sizes[i] * x;
            NSBitmapImageRep *r = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:n pixelsHigh:n bitsPerSample:8
                samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
            NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:r];
            NSAffineTransform *t = [NSAffineTransform transform];
            [t scaleBy:n / 1024.0];
            [t concat];
            Draw();
            NSString *f = [NSString stringWithFormat:@"%s/icon_%dx%d%s.png", argv[1], sizes[i], sizes[i], x == 2 ? "@2x" : ""];
            if (![[r representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:f atomically:YES]) return 1;
        }
    }
    return 0;
}
