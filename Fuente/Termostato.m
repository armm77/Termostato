/* Termostato: muestra las temperaturas en la barra de menus y fija el limite.
   Solo habla con el servicio termostatod; no toca el hardware. */
#import <Cocoa/Cocoa.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#define SOCKET_PATH "/var/run/termostato.sock"

static NSString *Ask(NSString *order) {
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    strlcpy(a.sun_path, SOCKET_PATH, sizeof a.sun_path);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return nil;
    struct timeval tv = { 2, 0 };
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
    NSMutableData *data = [NSMutableData data];
    if (!connect(fd, (struct sockaddr *)&a, sizeof a)) {
        const char *s = order.UTF8String;
        char buf[4096];
        ssize_t n;
        if (write(fd, s, strlen(s)) > 0)
            while ((n = read(fd, buf, sizeof buf)) > 0) [data appendBytes:buf length:(NSUInteger)n];
    }
    close(fd);
    return data.length ? [[NSString alloc] initWithData:data encoding:NSUTF8StringEncoding] : nil;
}

@interface App : NSObject <NSApplicationDelegate, NSMenuDelegate>
@end

@implementation App {
    NSStatusItem *item;
    NSMenu *menu;
    NSMenuItem *cpuItem, *gpuItem, *fanItem, *stateItem, *autoItem, *saverItem, *partsItem;
    NSSlider *slider;
    NSTextField *limitLabel;
    NSTimer *pending;
    dispatch_queue_t queue;
    BOOL editing, busy;
}

- (NSMenuItem *)info {
    NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:@"—" action:@selector(nothing:) keyEquivalent:@""];
    i.target = self;
    [menu addItem:i];
    return i;
}
- (void)nothing:(id)sender { }

- (void)applicationDidFinishLaunching:(NSNotification *)n {
    queue = dispatch_queue_create("termostato", DISPATCH_QUEUE_SERIAL);
    item = [NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    item.button.font = [NSFont monospacedDigitSystemFontOfSize:13 weight:NSFontWeightRegular];
    item.button.title = @"--°";
    menu = [NSMenu new];
    menu.autoenablesItems = NO;
    cpuItem = [self info];
    gpuItem = [self info];
    fanItem = [self info];
    [menu addItem:NSMenuItem.separatorItem];

    NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 290, 66)];
    limitLabel = [NSTextField labelWithString:@"Mantener la CPU por debajo de 70 °C"];
    limitLabel.frame = NSMakeRect(14, 40, 268, 18);
    slider = [NSSlider sliderWithValue:70 minValue:50 maxValue:95 target:self action:@selector(moved:)];
    slider.frame = NSMakeRect(46, 10, 198, 24);
    slider.continuous = YES;
    slider.accessibilityLabel = @"Temperatura máxima de la CPU";
    NSTextField *lo = [NSTextField labelWithString:@"50°"], *hi = [NSTextField labelWithString:@"95°"];
    lo.frame = NSMakeRect(14, 13, 32, 17);
    hi.frame = NSMakeRect(250, 13, 32, 17);
    lo.textColor = hi.textColor = NSColor.secondaryLabelColor;
    v.subviews = @[ limitLabel, slider, lo, hi ];
    NSMenuItem *s = [NSMenuItem new];
    s.view = v;
    [menu addItem:s];

    autoItem = [[NSMenuItem alloc] initWithTitle:@"Control automático" action:@selector(toggle:) keyEquivalent:@""];
    autoItem.target = self;
    [menu addItem:autoItem];
    saverItem = [[NSMenuItem alloc] initWithTitle:@"Bajar la potencia si no basta con ventilar" action:@selector(toggleSaver:) keyEquivalent:@""];
    saverItem.target = self;
    [menu addItem:saverItem];
    stateItem = [self info];
    [menu addItem:NSMenuItem.separatorItem];
    partsItem = [[NSMenuItem alloc] initWithTitle:@"Todos los sensores" action:nil keyEquivalent:@""];
    partsItem.submenu = [NSMenu new];
    partsItem.submenu.autoenablesItems = NO;
    [menu addItem:partsItem];
    [menu addItem:NSMenuItem.separatorItem];
    NSMenuItem *remove = [[NSMenuItem alloc] initWithTitle:@"Desinstalar Termostato…" action:@selector(uninstall:) keyEquivalent:@""];
    remove.target = self;
    [menu addItem:remove];
    [menu addItem:[[NSMenuItem alloc] initWithTitle:@"Salir (el control sigue activo)" action:@selector(terminate:) keyEquivalent:@"q"]];
    item.menu = menu;

    /* Modo comun: asi tambien se actualiza con el menu abierto. */
    NSTimer *t = [NSTimer timerWithTimeInterval:2 target:self selector:@selector(refresh) userInfo:nil repeats:YES];
    [NSRunLoop.mainRunLoop addTimer:t forMode:NSRunLoopCommonModes];
    [self refresh];
}

/* Al abrirla otra vez desde Aplicaciones se despliega el menu. */
- (BOOL)applicationShouldHandleReopen:(NSApplication *)a hasVisibleWindows:(BOOL)v {
    [item.button performClick:nil];
    return NO;
}

- (void)uninstall:(id)sender {
    NSAlert *a = [NSAlert new];
    a.messageText = @"¿Desinstalar Termostato?";
    a.informativeText = @"Se quitarán la aplicación, el servicio y sus ajustes. Los ventiladores volverán a llevarlos macOS.";
    [a addButtonWithTitle:@"Desinstalar"];
    [a addButtonWithTitle:@"Cancelar"];
    [NSApp activateIgnoringOtherApps:YES];
    if ([a runModal] != NSAlertFirstButtonReturn) return;
    /* La aplicacion y su script son de root: nadie mas puede cambiarlos. */
    NSString *path = [NSBundle.mainBundle pathForResource:@"desinstalar" ofType:@"sh"];
    NSDictionary *error = nil;
    NSString *source = [NSString stringWithFormat:@"do shell script \"/bin/sh \" & quoted form of \"%@\" with administrator privileges", path];
    if ([[[NSAppleScript alloc] initWithSource:source] executeAndReturnError:&error]) { [NSApp terminate:nil]; return; }
    if ([error[NSAppleScriptErrorNumber] intValue] == -128) return;     /* cancelado */
    NSAlert *e = [NSAlert new];
    e.messageText = @"No se pudo desinstalar";
    e.informativeText = error[NSAppleScriptErrorMessage] ?: @"";
    [e runModal];
}

- (void)refresh {
    if (busy) return;
    busy = YES;
    [self send:@"estado\n"];
}

- (void)send:(NSString *)order {
    dispatch_async(queue, ^{
        NSString *r = Ask(order);
        /* performSelector en modos comunes: el bloque principal no corre con el menu abierto. */
        [self performSelectorOnMainThread:@selector(show:) withObject:r waitUntilDone:NO
                                    modes:@[ NSRunLoopCommonModes ]];
    });
}

- (void)showLimit { limitLabel.stringValue = [NSString stringWithFormat:@"Mantener la CPU por debajo de %ld °C", (long)slider.integerValue]; }

- (void)moved:(id)sender {
    editing = YES;
    [self showLimit];
    [pending invalidate];
    pending = [NSTimer timerWithTimeInterval:0.4 target:self selector:@selector(apply) userInfo:nil repeats:NO];
    [NSRunLoop.mainRunLoop addTimer:pending forMode:NSRunLoopCommonModes];
}
- (void)apply {
    pending = nil;
    [self send:[NSString stringWithFormat:@"limite %ld\n", (long)slider.integerValue]];
    editing = NO;
}
- (void)toggle:(id)sender { [self send:autoItem.state == NSControlStateValueOn ? @"activo 0\n" : @"activo 1\n"]; }

- (void)toggleSaver:(id)sender { [self send:saverItem.state == NSControlStateValueOn ? @"ahorro 0\n" : @"ahorro 1\n"]; }

- (void)show:(NSString *)text {
    busy = NO;
    if (!text) {
        item.button.title = @"--°";
        item.button.contentTintColor = nil;
        cpuItem.title = @"El servicio no responde";
        gpuItem.title = fanItem.title = @"—";
        stateItem.title = @"Los ventiladores los lleva macOS";
        slider.enabled = autoItem.enabled = saverItem.enabled = NO;
        return;
    }
    slider.enabled = autoItem.enabled = YES;
    NSMutableDictionary *d = [NSMutableDictionary dictionary];
    NSMutableArray *fans = [NSMutableArray array], *parts = [NSMutableArray array];
    for (NSString *line in [text componentsSeparatedByString:@"\n"]) {
        NSArray<NSString *> *f = [line componentsSeparatedByString:@"\t"];
        if ([f[0] isEqual:@"ventilador"] && f.count == 5) [fans addObject:[NSString stringWithFormat:@"%@", f[2]]];
        else if ([f[0] isEqual:@"sensor"] && f.count == 4)
            [parts addObject:[NSString stringWithFormat:@"%@:  %.0f °C", f[2], f[3].doubleValue]];
        else if (f.count == 2) d[f[0]] = f[1];
    }
    double cpu = [d[@"cpu"] doubleValue], gpu = [d[@"gpu"] doubleValue];
    NSInteger limit = [d[@"limite"] integerValue];
    BOOL on = [d[@"activo"] boolValue], forced = [d[@"forzado"] boolValue];
    item.button.title = cpu > 0 ? [NSString stringWithFormat:@"%.0f°", cpu] : @"--°";
    item.button.toolTip = @"Temperatura de la CPU";
    cpuItem.title = cpu > 0 ? [NSString stringWithFormat:@"CPU:  %.0f °C", cpu] : @"CPU:  sin lectura";
    gpuItem.title = gpu > 0 ? [NSString stringWithFormat:@"GPU:  %.0f °C", gpu] : @"GPU:  sin lectura";
    fanItem.title = [NSString stringWithFormat:@"Ventiladores:  %@ rpm", [fans componentsJoinedByString:@" / "]];
    if (!editing) { slider.integerValue = limit; [self showLimit]; }
    autoItem.state = on ? NSControlStateValueOn : NSControlStateValueOff;
    saverItem.state = [d[@"ahorro"] boolValue] ? NSControlStateValueOn : NSControlStateValueOff;
    saverItem.enabled = on;
    double power = [d[@"potencia"] doubleValue];
    stateItem.title = !on ? @"Apagado: los ventiladores los lleva macOS"
        : !forced ? @"CPU fresca: ventiladores en automático"
        : [d[@"ahorrando"] boolValue] ? [NSString stringWithFormat:@"Ventilando al %.0f %%, con la potencia reducida", power]
        : power >= 99.5 && cpu > limit ? @"Ventiladores al máximo: no pueden bajar más"
        : [NSString stringWithFormat:@"Ventilando al %.0f %%", power];
    NSMenu *sub = partsItem.submenu;
    while (sub.numberOfItems > (NSInteger)parts.count) [sub removeItemAtIndex:sub.numberOfItems - 1];
    while (sub.numberOfItems < (NSInteger)parts.count) {
        NSMenuItem *i = [[NSMenuItem alloc] initWithTitle:@"" action:@selector(nothing:) keyEquivalent:@""];
        i.target = self;
        [sub addItem:i];
    }
    [parts enumerateObjectsUsingBlock:^(NSString *p, NSUInteger i, BOOL *stop) { [sub itemAtIndex:(NSInteger)i].title = p; }];
}
@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = NSApplication.sharedApplication;
        App *delegate = [App new];
        app.delegate = delegate;
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        [app run];
    }
    return 0;
}
