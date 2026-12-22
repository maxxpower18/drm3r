// Test host for the iPad simulator: loads DRM3R's AUv3 the way a DAW does (out of process),
// runs a transport through it, checks the MIDI that comes back, then shows its screen.
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudioKit/CoreAudioKit.h>
#import <UIKit/UIKit.h>
#include <atomic>
#include <vector>

static AUAudioUnit* unit;
static std::atomic<int> noteOns { 0 }, noteOffs { 0 }, lowVel { 0 }, highVel { 0 };

static void say (NSString* s) { fprintf (stderr, "SIMHOST %s\n", s.UTF8String); fflush (stderr); }

@interface Scene : UIResponder <UIWindowSceneDelegate>
@property (strong, nonatomic) UIWindow* window;
@end
@implementation Scene
- (void) scene: (UIScene*) scene willConnectToSession: (UISceneSession*) s options: (UISceneConnectionOptions*) o
{
    self.window = [[UIWindow alloc] initWithWindowScene: (UIWindowScene*) scene];
    self.window.rootViewController = [UIViewController new];
    self.window.rootViewController.view.backgroundColor = UIColor.darkGrayColor;
    [self.window makeKeyAndVisible];
    dispatch_after (dispatch_time (DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ [self load]; });
}

- (void) load
{
    AudioComponentDescription d = { 'aumi', 'Drm3', 'Mxpw', 0, 0 };
    NSArray* found = [AVAudioUnitComponentManager.sharedAudioUnitComponentManager componentsMatchingDescription: d];
    say ([NSString stringWithFormat: @"components found: %lu", (unsigned long) found.count]);
    [AUAudioUnit instantiateWithComponentDescription: d options: kAudioComponentInstantiation_LoadOutOfProcess completionHandler: ^(AUAudioUnit* au, NSError* e)
    {
        if (au == nil) { say ([NSString stringWithFormat: @"FAILED to load: %@", e]); return; }
        unit = au;
        say ([NSString stringWithFormat: @"loaded: %@, MIDI outputs: %@", au.audioUnitName, au.MIDIOutputNames]);
        dispatch_async (dispatch_get_main_queue(), ^{ [self run]; });
    }];
}

- (void) run
{
    __block double beat = 0;
    unit.MIDIOutputEventBlock = ^OSStatus (AUEventSampleTime, uint8_t, NSInteger n, const uint8_t* m)
    {
        if (n >= 3 && (m[0] & 0xF0) == 0x90 && m[2] > 0) { ++noteOns; if (m[2] < 50) ++lowVel; if (m[2] > 95) ++highVel; }
        else if (n >= 3 && ((m[0] & 0xF0) == 0x80 || (m[0] & 0xF0) == 0x90)) ++noteOffs;
        return noErr;
    };
    unit.musicalContextBlock = ^BOOL (double* tempo, double* num, NSInteger* den, double* pos, NSInteger* off, double* down)
    {
        if (tempo) *tempo = 120; if (num) *num = 4; if (den) *den = 4; if (pos) *pos = beat; if (off) *off = 0; if (down) *down = floor (beat / 4) * 4;
        return YES;
    };
    unit.transportStateBlock = ^BOOL (AUHostTransportStateFlags* f, double* sample, double*, double*)
    { if (f) *f = AUHostTransportStateMoving; if (sample) *sample = beat * 24000; return YES; };

    NSError* e = nil;
    unit.maximumFramesToRender = 512;
    if (! [unit allocateRenderResourcesAndReturnError: &e]) { say ([NSString stringWithFormat: @"FAILED to allocate: %@", e]); return; }
    const double sr = unit.outputBusses.count > 0 ? unit.outputBusses[0].format.sampleRate : 48000;
    const UInt32 ch = unit.outputBusses.count > 0 ? unit.outputBusses[0].format.channelCount : 2;
    AURenderBlock render = unit.renderBlock;
    std::vector<std::vector<float>> data (ch, std::vector<float> (512));
    std::vector<uint8_t> mem (sizeof (AudioBufferList) + ch * sizeof (AudioBuffer));
    auto* abl = (AudioBufferList*) mem.data();
    AudioTimeStamp ts = {}; ts.mFlags = kAudioTimeStampSampleTimeValid;
    OSStatus worst = noErr;
    for (int i = 0; i < (int) (sr * 16 / 512); ++i)
    {
        abl->mNumberBuffers = ch;
        for (UInt32 c = 0; c < ch; ++c) abl->mBuffers[c] = { 1, 512 * sizeof (float), data[c].data() };
        AudioUnitRenderActionFlags flags = 0;
        const OSStatus r = render (&flags, &ts, 512, 0, abl, nil);
        if (r != noErr) worst = r;
        ts.mSampleTime += 512; beat += 512.0 / sr * 2.0;
    }
    say ([NSString stringWithFormat: @"rendered 8 bars at %.0f Hz, status %d, note-ons %d, note-offs %d, quiet %d, loud %d", sr, (int) worst, noteOns.load(), noteOffs.load(), lowVel.load(), highVel.load()]);

    NSDictionary* state = unit.fullState;
    say ([NSString stringWithFormat: @"saved state: %@", state.count > 3 ? @"yes" : @"NO"]);
    unit.fullState = state;

    [unit requestViewControllerWithCompletionHandler: ^(AUViewControllerBase* vc)
    {
        dispatch_async (dispatch_get_main_queue(), ^
        {
            if (vc == nil) { say (@"FAILED: no view"); return; }
            UIViewController* root = self.window.rootViewController;
            [root addChildViewController: vc];
            vc.view.frame = root.view.bounds; vc.view.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
            [root.view addSubview: vc.view]; [vc didMoveToParentViewController: root];
            say ([NSString stringWithFormat: @"%@", noteOns > 60 && worst == noErr && noteOns == noteOffs + 0 ? @"PASS" : (noteOns > 60 && worst == noErr ? @"PASS (notes still ringing)" : @"FAILED")]);
        });
    }];
}
@end

@interface App : UIResponder <UIApplicationDelegate> @end
@implementation App
- (UISceneConfiguration*) application: (UIApplication*) a configurationForConnectingSceneSession: (UISceneSession*) s options: (UISceneConnectionOptions*) o
{ UISceneConfiguration* c = [[UISceneConfiguration alloc] initWithName: nil sessionRole: s.role]; c.delegateClass = Scene.class; return c; }
@end
int main (int c, char** v) { @autoreleasepool { return UIApplicationMain (c, v, nil, NSStringFromClass (App.class)); } }
