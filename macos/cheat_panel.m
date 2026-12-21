// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
#import "cheat_panel.h"
#import "../ios/cheats_parse.h"
#import "../ios/s2a_l10n.h"
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

NSString *s2a_mac_cheat_text(NSString *key, NSString *fallback) {
    static NSBundle *table;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        const char *lang = s2a_ui_lang_pick(getenv("S2A_UI_LANGUAGE"), NSLocale.preferredLanguages.firstObject.UTF8String);
        NSURL *url = [NSBundle.mainBundle URLForResource:@(lang) withExtension:@"lproj"];
        if (url) table = [NSBundle bundleWithURL:url];
    });
    return [table localizedStringForKey:key value:fallback table:@"RaynexHost"] ?: fallback;
}

static NSString *statusText(NSString *status) {
    static NSDictionary<NSString *, NSArray<NSString *> *> *keys;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        keys = @{
            @"关": @[@"cheats.status.off", @"Off"],
            @"生效中": @[@"cheats.status.active", @"Active"],
            @"生效中（编进游戏）": @[@"cheats.status.packed", @"Active"],
            @"版本不符": @[@"cheats.status.versionMismatch", @"Build mismatch"],
            @"格式不对": @[@"cheats.status.badFormat", @"Invalid format"],
            @"指令有误": @[@"cheats.status.badInstruction", @"Invalid instruction"],
            @"地址未就绪": @[@"cheats.status.addressNotReady", @"Address not ready"],
            @"执行出错": @[@"cheats.status.execError", @"Execution error"],
            @"游戏未装载": @[@"cheats.status.gameNotLoaded", @"Game not loaded"],
            @"改代码，不支持": @[@"cheats.status.modifiesCode", @"Changes to game code are unsupported"],
            @"改代码，没编进包": @[@"cheats.status.notPacked", @"Not built into this game"],
        };
    });
    NSArray<NSString *> *text = keys[status];
    return text ? s2a_mac_cheat_text(text[0], text[1]) : status;
}

static BOOL noSuchFile(NSError *error) {
    return [error.domain isEqual:NSCocoaErrorDomain] && error.code == NSFileReadNoSuchFileError;
}

static NSString *readText(NSURL *url, NSError **error) {
    return [NSString stringWithContentsOfURL:url encoding:NSUTF8StringEncoding error:error];
}

static NSMutableSet *enabledEntries(NSURL *dir, NSError **error) {
    NSError *failure = nil;
    NSString *text = readText([dir URLByAppendingPathComponent:@"enabled.txt"], &failure);
    if (!text && !noSuchFile(failure)) {
        if (error) *error = failure;
        return nil;
    }
    NSMutableSet *entries = [NSMutableSet set];
    for (NSString *key in [text componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet])
        if (key.length) [entries addObject:key];
    return entries;
}

// 启动器的 pack/jobs/cheats.py 也锁这个文件，再读、改一条并原子替换 enabled.txt。
static NSError *saveEnabled(NSURL *dir, NSString *key, BOOL on) {
    NSURL *lock = [dir URLByAppendingPathComponent:@".enabled.lock"];
    int fd = open(lock.fileSystemRepresentation, O_CREAT | O_WRONLY | O_CLOEXEC, 0600);
    if (fd < 0) return [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
    NSError *error = nil;
    // 最多等待半秒；在后台队列上，避免设置窗口和游戏输入等待磁盘。
    int rc, attempts = 0;
    do {
        rc = flock(fd, LOCK_EX | LOCK_NB);
        if (rc == 0 || (errno != EWOULDBLOCK && errno != EINTR)) break;
        usleep(10000);
    } while (++attempts < 50);
    if (rc != 0) error = [NSError errorWithDomain:NSPOSIXErrorDomain code:errno userInfo:nil];
    else {
        NSMutableSet *entries = enabledEntries(dir, &error);
        if (entries) {
            if (on) [entries addObject:key];
            else [entries removeObject:key];
            NSArray *sorted = [[entries allObjects] sortedArrayUsingSelector:@selector(compare:)];
            NSString *body = [sorted componentsJoinedByString:@"\n"];
            if (body.length) body = [body stringByAppendingString:@"\n"];
            [body writeToURL:[dir URLByAppendingPathComponent:@"enabled.txt"] atomically:YES encoding:NSUTF8StringEncoding error:&error];
        }
    }
    close(fd);
    return error;
}

static NSString *fileBuild(NSString *name, NSString *text) {
    static NSRegularExpression *headerBuild;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        headerBuild = [NSRegularExpression regularExpressionWithPattern:@"BID\\s*=\\s*([0-9A-F]{16})"
                                                               options:NSRegularExpressionCaseInsensitive error:nil];
    });
    NSString *first = [[text componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet] firstObject];
    NSTextCheckingResult *match = [headerBuild firstMatchInString:first options:0 range:NSMakeRange(0, first.length)];
    if (match) return [first substringWithRange:[match rangeAtIndex:1]].uppercaseString;
    NSString *bid = [name componentsSeparatedByString:@"."].firstObject.uppercaseString;
    if (bid.length != 16) return nil;
    NSCharacterSet *invalid = [[NSCharacterSet characterSetWithCharactersInString:@"0123456789ABCDEF"] invertedSet];
    return [bid rangeOfCharacterFromSet:invalid].location == NSNotFound ? bid : nil;
}

@interface S2ACheatPanel () <NSTableViewDataSource, NSTableViewDelegate>
@end
@implementation S2ACheatPanel {
    NSURL *_dir;
    NSString *_bid;
    NSArray<NSDictionary *> *_rows;
    NSDictionary *_statuses;
    NSSet *_enabled;
    NSTableView *_table;
    NSTextField *_message;
    NSTimer *_timer;
    NSMutableDictionary<NSString *, NSNumber *> *_pending;
    dispatch_queue_t _writes;
    NSInteger _heldDirection;
    NSTimeInterval _heldSince, _nextMove;
    void (^_close)(void);
}

- (instancetype)initWithDirectory:(NSURL *)directory titleID:(uint64_t)titleID buildID:(NSString *)buildID close:(void (^)(void))close {
    if (!(self = [super initWithFrame:NSZeroRect])) return nil;
    _dir = directory;
    _bid = buildID.uppercaseString;
    _close = [close copy];
    _pending = [NSMutableDictionary dictionary];
    _writes = dispatch_queue_create("s2arm.mac.cheats", DISPATCH_QUEUE_SERIAL);
    self.material = NSVisualEffectMaterialHUDWindow;
    self.blendingMode = NSVisualEffectBlendingModeWithinWindow;
    self.state = NSVisualEffectStateActive;
    self.wantsLayer = YES;
    self.layer.cornerRadius = 10;
    self.layer.masksToBounds = YES;
    self.accessibilityIdentifier = @"cheats.panel";

    NSTextField *title = [NSTextField labelWithString:s2a_mac_cheat_text(@"cheats.title", @"Cheats")];
    title.font = [NSFont boldSystemFontOfSize:16];
    NSButton *dismiss = [NSButton buttonWithTitle:s2a_mac_cheat_text(@"common.done", @"Done") target:self action:@selector(closePanel:)];
    dismiss.refusesFirstResponder = YES;
    NSString *identity = [NSString stringWithFormat:@"%016llX   %@", (unsigned long long)titleID, _bid];
    NSTextField *version = [NSTextField labelWithString:identity];
    version.font = [NSFont monospacedSystemFontOfSize:10 weight:NSFontWeightRegular];
    _message = [NSTextField labelWithString:@""];
    _message.lineBreakMode = NSLineBreakByTruncatingTail;

    _table = [NSTableView new];
    _table.headerView = nil;
    _table.rowHeight = 27;
    _table.style = NSTableViewStylePlain;
    _table.dataSource = self;
    _table.delegate = self;
    _table.accessibilityIdentifier = @"cheats.list";
    NSTableColumn *entry = [[NSTableColumn alloc] initWithIdentifier:@"entry"];
    entry.resizingMask = NSTableColumnAutoresizingMask;
    entry.width = 290;
    [_table addTableColumn:entry];
    NSTableColumn *status = [[NSTableColumn alloc] initWithIdentifier:@"status"];
    status.width = 125; status.resizingMask = NSTableColumnNoResizing;
    [_table addTableColumn:status];
    NSScrollView *scroll = [NSScrollView new];
    scroll.hasVerticalScroller = YES;
    scroll.documentView = _table;
    for (NSView *v in @[title, dismiss, version, scroll, _message]) {
        v.translatesAutoresizingMaskIntoConstraints = NO;
        [self addSubview:v];
    }
    [NSLayoutConstraint activateConstraints:@[
        [title.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:12],
        [title.topAnchor constraintEqualToAnchor:self.topAnchor constant:12],
        [dismiss.trailingAnchor constraintEqualToAnchor:self.trailingAnchor constant:-10],
        [dismiss.centerYAnchor constraintEqualToAnchor:title.centerYAnchor],
        [version.leadingAnchor constraintEqualToAnchor:title.leadingAnchor],
        [version.topAnchor constraintEqualToAnchor:title.bottomAnchor constant:4],
        [scroll.topAnchor constraintEqualToAnchor:version.bottomAnchor constant:8],
        [scroll.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:self.trailingAnchor],
        [_message.leadingAnchor constraintEqualToAnchor:title.leadingAnchor],
        [_message.trailingAnchor constraintEqualToAnchor:dismiss.trailingAnchor],
        [_message.topAnchor constraintEqualToAnchor:scroll.bottomAnchor constant:4],
        [_message.bottomAnchor constraintEqualToAnchor:self.bottomAnchor constant:-6]
    ]];
    [self loadEntries];
    [self refreshStatus];
    [self moveBy:1];
    return self;
}

- (void)viewDidMoveToSuperview {
    [super viewDidMoveToSuperview];
    [_timer invalidate]; _timer = nil;
    if (!self.superview) return;
    __weak S2ACheatPanel *weakSelf = self;
    _timer = [NSTimer timerWithTimeInterval:0.15 repeats:YES block:^(NSTimer *t) { [weakSelf refreshStatus]; }];
    [[NSRunLoop mainRunLoop] addTimer:_timer forMode:NSRunLoopCommonModes];
}
- (void)handleKeyDown:(NSEvent *)event {
    switch (event.keyCode) {
        case 53: [self closePanel:nil]; break;
        case 126: [self moveBy:-1]; break;
        case 125: [self moveBy:1]; break;
        case 36: case 49: if (!event.isARepeat) [self toggleSelection]; break;
    }
}
- (void)closePanel:(id)sender { _close(); }

- (void)loadEntries {
    NSMutableArray *rows = [NSMutableArray array];
    NSError *error = nil;
    NSArray *files = _dir ? [NSFileManager.defaultManager contentsOfDirectoryAtPath:_dir.path error:&error] : nil;
    NSData *data = files ? [NSData dataWithContentsOfURL:[_dir URLByAppendingPathComponent:@"sources.json"]] : nil;
    id metadata = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
    NSDictionary *sources = [metadata isKindOfClass:NSDictionary.class] ? metadata : nil;
    NSString *bid = _bid.length >= 16 ? [_bid substringToIndex:16] : nil;
    for (NSString *file in [files sortedArrayUsingSelector:@selector(localizedStandardCompare:)]) {
        if (![file.pathExtension.lowercaseString isEqual:@"txt"] || [file hasPrefix:@"."] ||
            [file isEqual:@"enabled.txt"] || [file isEqual:@"status.txt"]) continue;
        NSString *text = readText([_dir URLByAppendingPathComponent:file], NULL);
        if (!text) continue;
        NSString *want = fileBuild(file, text);
        BOOL mismatch = want && bid && ![bid isEqualToString:want];
        // 与启动器 listing() 同口径：隐藏公开库的错版本文件，玩家导入的保留并显示原因。
        id source = sources[file];
        if (mismatch && [source isKindOfClass:NSDictionary.class] && [source[@"from"] isEqual:@"library"]) continue;
        NSArray *entries = s2a_cheats_parse(text);
        if (!entries) {
            [rows addObject:@{@"label": file, @"notice": @"格式不对"}];
            continue;
        }
        if (!entries.count) continue;
        [rows addObject:@{@"label": file}];
        NSMutableSet *seen = [NSMutableSet set];
        for (NSDictionary *entry in entries) {
            if ([entry[@"master"] boolValue]) continue;
            NSString *name = entry[@"name"];
            NSInteger folder = [entry[@"folder"] integerValue];
            if (folder == 1) [rows addObject:@{@"label": name}];
            if (folder || [seen containsObject:name]) continue;
            [seen addObject:name];
            [rows addObject:@{@"label": name, @"key": [NSString stringWithFormat:@"%@/%@", file, name], @"mismatch": @(mismatch)}];
        }
    }
    _rows = rows;
    [_table reloadData];
    if (error && !noSuchFile(error)) [self showError:error key:@"cheats.mac.readError" fallback:@"Couldn’t read cheats"];
    else if (!rows.count) _message.stringValue = s2a_mac_cheat_text(@"cheats.mac.empty", @"No cheats for this game");
}

- (void)refreshStatus {
    if (!_dir) return;
    NSError *error = nil;
    NSSet *enabled = enabledEntries(_dir, &error);
    if (!enabled) {
        [self showError:error key:@"cheats.mac.readError" fallback:@"Couldn’t read cheats"];
        return;
    }
    NSMutableDictionary *status = [NSMutableDictionary dictionary];
    NSString *text = readText([_dir URLByAppendingPathComponent:@"status.txt"], NULL);
    for (NSString *line in [text componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet]) {
        NSRange tab = [line rangeOfString:@"\t"];
        if (tab.location != NSNotFound) status[[line substringToIndex:tab.location]] = [line substringFromIndex:NSMaxRange(tab)];
    }
    if ([_enabled isEqual:enabled] && [_statuses isEqual:status]) return;
    NSMutableIndexSet *changed = [NSMutableIndexSet indexSet];
    for (NSUInteger n = 0; n < _rows.count; n++) {
        NSString *key = _rows[n][@"key"];
        if (!key) continue;
        NSString *before = _statuses[key], *after = status[key];
        if ([_enabled containsObject:key] != [enabled containsObject:key] ||
            (before != after && ![before isEqual:after])) [changed addIndex:n];
    }
    _enabled = enabled; _statuses = status;
    if (changed.count) [_table reloadDataForRowIndexes:changed
        columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, _table.numberOfColumns)]];
}

- (NSInteger)numberOfRowsInTableView:(NSTableView *)table { return _rows.count; }
- (BOOL)tableView:(NSTableView *)table shouldSelectRow:(NSInteger)row { return _rows[row][@"key"] != nil; }
- (NSView *)tableView:(NSTableView *)table viewForTableColumn:(NSTableColumn *)column row:(NSInteger)n {
    NSDictionary *row = _rows[n];
    NSString *key = row[@"key"];
    BOOL on = key && (_pending[key] ? _pending[key].boolValue : [_enabled containsObject:key]);
    BOOL mismatch = [row[@"mismatch"] boolValue];
    if ([column.identifier isEqual:@"status"]) {
        NSString *state = key ? _statuses[key] : row[@"notice"];
        if (mismatch) state = @"版本不符";
        else if (key && ((on && (!state || [state isEqual:@"关"])) || (!on && [state hasPrefix:@"生效中"])))
            return [NSTextField labelWithString:s2a_mac_cheat_text(@"cheats.status.pending", @"Waiting to take effect…")];
        else if (key && !state) state = @"关";
        return [NSTextField labelWithString:state ? statusText(state) : @""];
    }
    if (!key) {
        NSTextField *header = [NSTextField labelWithString:row[@"label"]];
        header.font = [NSFont boldSystemFontOfSize:12]; header.toolTip = header.stringValue;
        return header;
    }
    NSButton *button = [NSButton checkboxWithTitle:row[@"label"] target:self action:@selector(toggleRow:)];
    button.state = on ? NSControlStateValueOn : NSControlStateValueOff;
    button.enabled = !_pending[key] && (on || !mismatch);
    button.tag = n; button.refusesFirstResponder = YES;
    button.lineBreakMode = NSLineBreakByTruncatingTail; button.toolTip = row[@"label"];
    return button;
}
- (void)navigateHeld:(NSInteger)direction atTime:(NSTimeInterval)now {
    if (direction != _heldDirection) {
        _heldDirection = direction;
        _heldSince = now;
        _nextMove = now + 0.26;
    } else {
        if (!direction || now < _nextMove) return;
        _nextMove = now + (now - _heldSince < 1.0 ? 0.065 : 0.035);
    }
    if (direction) [self moveBy:direction];
}
- (void)moveBy:(NSInteger)delta {
    NSInteger n = _table.selectedRow;
    if (n < 0 && delta < 0) n = _rows.count;
    for (n += delta; n >= 0 && n < (NSInteger)_rows.count; n += delta) {
        if (!_rows[n][@"key"]) continue;
        [_table selectRowIndexes:[NSIndexSet indexSetWithIndex:n] byExtendingSelection:NO];
        [_table scrollRowToVisible:n]; return;
    }
}
- (void)showError:(NSError *)error key:(NSString *)key fallback:(NSString *)fallback {
    _message.stringValue = [NSString stringWithFormat:@"%@ — %@", s2a_mac_cheat_text(key, fallback), error.localizedDescription];
}
- (void)toggleRow:(NSButton *)button {
    [_table selectRowIndexes:[NSIndexSet indexSetWithIndex:button.tag] byExtendingSelection:NO];
    [self setRow:button.tag enabled:button.state == NSControlStateValueOn];
}
- (void)toggleSelection {
    NSInteger n = _table.selectedRow;
    if (n < 0 || n >= (NSInteger)_rows.count) return;
    NSString *key = _rows[n][@"key"];
    if (key) [self setRow:n enabled:![_enabled containsObject:key]];
}
- (void)reloadSwitch:(NSInteger)row {
    [_table reloadDataForRowIndexes:[NSIndexSet indexSetWithIndex:row]
                      columnIndexes:[NSIndexSet indexSetWithIndexesInRange:NSMakeRange(0, _table.numberOfColumns)]];
}
- (void)setRow:(NSInteger)row enabled:(BOOL)on {
    NSDictionary *entry = _rows[row];
    NSString *key = entry[@"key"];
    if (!key || _pending[key] || (on && [entry[@"mismatch"] boolValue])) return;
    _pending[key] = @(on);
    [self reloadSwitch:row];
    NSURL *dir = _dir;
    dispatch_async(_writes, ^{
        NSError *error = saveEnabled(dir, key, on);
        dispatch_async(dispatch_get_main_queue(), ^{
            [self->_pending removeObjectForKey:key];
            if (error) [self showError:error key:@"cheats.error.toggleNotSaved" fallback:@"Couldn’t save the switch"];
            else self->_message.stringValue = @"";
            [self refreshStatus];
            [self reloadSwitch:row];
        });
    });
}
@end
