#include "mac_titlebar.h"
#include <QActionGroup>
#include <QPointer>
#include <QWidget>
#import <AppKit/AppKit.h>

@interface FastmarkViewSelector : NSTitlebarAccessoryViewController {
@public
    QPointer<QActionGroup> modes;
}
- (void)selectMode:(NSSegmentedControl *)sender;
@end

@implementation FastmarkViewSelector
- (void)selectMode:(NSSegmentedControl *)sender {
    if (modes && sender.selectedSegment >= 0)
        modes->actions().at(sender.selectedSegment)->trigger();
}
@end

bool installMacViewSelector(QWidget *window, QActionGroup *modes) {
    NSView *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
    if (!view.window)
        return false;

    auto *accessory = [FastmarkViewSelector new];
    accessory->modes = modes;
    auto *segments = [NSSegmentedControl new];
    segments.segmentStyle = NSSegmentStyleTexturedRounded;
    segments.trackingMode = NSSegmentSwitchTrackingSelectOne;
    segments.target = accessory;
    segments.action = @selector(selectMode:);
    const auto actions = modes->actions();
    segments.segmentCount = actions.size();
    auto *container = [NSView new];
    auto resize = [segments, container] {
        [segments sizeToFit];
        const NSSize size = segments.frame.size;
        [container setFrameSize:NSMakeSize(size.width + 12, size.height + 6)];
    };
    for (qsizetype i = 0; i < actions.size(); ++i) {
        QAction *action = actions.at(i);
        [segments setLabel:action->text().toNSString() forSegment:i];
        if (action->isChecked())
            segments.selectedSegment = i;
        QObject::connect(action, &QAction::changed, action, [segments, action, i, resize] {
            NSString *label = action->text().toNSString();
            if (![[segments labelForSegment:i] isEqualToString:label]) {
                [segments setLabel:label forSegment:i];
                resize();
            }
            if (action->isChecked())
                segments.selectedSegment = i;
        });
    }
    resize();
    [segments setFrameOrigin:NSMakePoint(0, 3)];
    segments.autoresizingMask = NSViewMinYMargin | NSViewMaxYMargin;
    [container addSubview:segments];
    accessory.layoutAttribute = NSLayoutAttributeTrailing;
    accessory.view = container;
    [view.window addTitlebarAccessoryViewController:accessory];
    return true;
}
