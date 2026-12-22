#include "MidiDrag.h"
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

@interface DRM3RDragView : UIView <UIDragInteractionDelegate>
@property (nonatomic, copy) NSURL* (^makeFile)(void);
@property (nonatomic, copy) void (^onActive)(BOOL);
@end

@implementation DRM3RDragView

- (instancetype) initWithFrame: (CGRect) frame
{
    if ((self = [super initWithFrame: frame]))
    {
        self.backgroundColor = UIColor.clearColor;
        self.userInteractionEnabled = YES;
        UIDragInteraction* drag = [[UIDragInteraction alloc] initWithDelegate: self];
        drag.enabled = YES;
        [self addInteraction: drag];
        [self addGestureRecognizer: [[UITapGestureRecognizer alloc] initWithTarget: self action: @selector (share:)]];
        self.isAccessibilityElement = YES;
        self.accessibilityLabel = @"Drag MIDI to track";
        self.accessibilityHint = @"Hold and drag to drop the pattern on a track. Tap to share the file.";
    }
    return self;
}

- (void) touchesBegan: (NSSet<UITouch*>*) t withEvent: (UIEvent*) e     { [super touchesBegan: t withEvent: e];     if (self.onActive) self.onActive (YES); }
- (void) touchesEnded: (NSSet<UITouch*>*) t withEvent: (UIEvent*) e     { [super touchesEnded: t withEvent: e];     if (self.onActive) self.onActive (NO); }
- (void) touchesCancelled: (NSSet<UITouch*>*) t withEvent: (UIEvent*) e { [super touchesCancelled: t withEvent: e]; if (self.onActive) self.onActive (NO); }

- (UIViewController*) controller
{
    for (UIResponder* r = self; r != nil; r = r.nextResponder)
        if ([r isKindOfClass: UIViewController.class])
            return (UIViewController*) r;
    return self.window.rootViewController;
}

- (void) share: (UITapGestureRecognizer*) tap
{
    NSURL* file = self.makeFile ? self.makeFile() : nil;
    UIViewController* host = [self controller];
    if (file == nil || host == nil)
        return;
    UIActivityViewController* sheet = [[UIActivityViewController alloc] initWithActivityItems: @[ file ] applicationActivities: nil];
    sheet.popoverPresentationController.sourceView = self;
    sheet.popoverPresentationController.sourceRect = self.bounds;
    [host presentViewController: sheet animated: YES completion: nil];
}

- (NSArray<UIDragItem*>*) dragInteraction: (UIDragInteraction*) interaction itemsForBeginningSession: (id<UIDragSession>) session
{
    NSURL* file = self.makeFile ? self.makeFile() : nil;
    NSData* data = file != nil ? [NSData dataWithContentsOfURL: file] : nil;
    if (data == nil)
        return @[];

    NSItemProvider* provider = [[NSItemProvider alloc] init];
    provider.suggestedName = file.lastPathComponent;
    NSString* midi = UTTypeMIDI.identifier;

    // Hosts differ in what they ask for, so offer both the file and its raw bytes.
    [provider registerFileRepresentationForTypeIdentifier: midi
                                              fileOptions: 0
                                               visibility: NSItemProviderRepresentationVisibilityAll
                                              loadHandler: ^NSProgress* (void (^done) (NSURL*, BOOL, NSError*)) { done (file, NO, nil); return nil; }];
    [provider registerDataRepresentationForTypeIdentifier: midi
                                               visibility: NSItemProviderRepresentationVisibilityAll
                                              loadHandler: ^NSProgress* (void (^done) (NSData*, NSError*)) { done (data, nil); return nil; }];

    UIDragItem* item = [[UIDragItem alloc] initWithItemProvider: provider];
    item.localObject = file.lastPathComponent;
    return @[ item ];
}

- (UITargetedDragPreview*) dragInteraction: (UIDragInteraction*) interaction previewForLiftingItem: (UIDragItem*) item session: (id<UIDragSession>) session
{
    UILabel* chip = [[UILabel alloc] init];
    chip.text = [NSString stringWithFormat: @"   %@   ", item.localObject];
    chip.font = [UIFont boldSystemFontOfSize: 15];
    chip.textColor = UIColor.blackColor;
    chip.backgroundColor = [UIColor colorWithRed: 0.635 green: 0.294 blue: 1.0 alpha: 1.0];
    [chip sizeToFit];
    chip.frame = CGRectMake (0, 0, chip.frame.size.width, 38);
    chip.layer.cornerRadius = 8;
    chip.clipsToBounds = YES;
    UIDragPreviewParameters* look = [[UIDragPreviewParameters alloc] init];
    look.backgroundColor = UIColor.clearColor;
    UIDragPreviewTarget* target = [[UIDragPreviewTarget alloc] initWithContainer: self center: CGPointMake (CGRectGetMidX (self.bounds), CGRectGetMidY (self.bounds))];
    return [[UITargetedDragPreview alloc] initWithView: chip parameters: look target: target];
}

- (void) dragInteraction: (UIDragInteraction*) interaction session: (id<UIDragSession>) session didEndWithOperation: (UIDropOperation) operation
{
    if (self.onActive) self.onActive (NO);
}
@end

struct MidiDrag::Native
{
    juce::UIViewComponent holder;
    DRM3RDragView* view = nil;
};

MidiDrag::MidiDrag() : native (std::make_unique<Native>())
{
    native->view = [[DRM3RDragView alloc] initWithFrame: CGRectMake (0, 0, 100, 40)];
    juce::Component::SafePointer<MidiDrag> safe (this);
    native->view.makeFile = ^NSURL*
    {
        if (safe == nullptr || ! safe->makeFile) return nil;
        const auto f = safe->makeFile();
        return f.existsAsFile() ? [NSURL fileURLWithPath: [NSString stringWithUTF8String: f.getFullPathName().toRawUTF8()]] : nil;
    };
    native->view.onActive = ^(BOOL down) { if (safe != nullptr && safe->onActive) safe->onActive (down); };
    native->holder.setView ((__bridge void*) native->view);
    addAndMakeVisible (native->holder);
}

MidiDrag::~MidiDrag()
{
    native->view.makeFile = nil;
    native->view.onActive = nil;
    native->holder.setView (nullptr);
}

void MidiDrag::resized() { native->holder.setBounds (getLocalBounds()); }
