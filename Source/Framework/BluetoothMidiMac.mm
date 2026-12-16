// The Mac's Bluetooth MIDI pairing window, as JUCE's BluetoothMidiDevicePairingDialogue_mac.mm
// (0199, layer 7, piece 5b): CoreAudioKit's own controller, shown, one at a time, kept
// until its window closes. Compiled with ARC.
#include "BluetoothMidi.h"

#import <AppKit/AppKit.h>
#import <CoreAudioKit/CoreAudioKit.h>

namespace
{
CABTLEMIDIWindowController* shown = nil;
id closing = nil;
}

namespace kf::midi
{
bool bluetoothPairingAvailable() { return true; }

void openBluetoothPairing()
{
    if (shown == nil)
    {
        shown = [CABTLEMIDIWindowController new];
        closing = [[NSNotificationCenter defaultCenter] addObserverForName: NSWindowWillCloseNotification
                                                                    object: [shown window]
                                                                     queue: nil
                                                                usingBlock: ^(NSNotification*)
        {
            [[NSNotificationCenter defaultCenter] removeObserver: closing];
            closing = nil;
            shown = nil;   // as JUCE's helper, deleted once its window closes
        }];
    }
    [shown showWindow: nil];
    // As JUCE's: above Kalibre's windows when any of them stays on top.
    for (NSWindow* w in [NSApp windows])
        if ([w isVisible] && [w level] > NSNormalWindowLevel && w != [shown window])
        {
            [[shown window] setLevel: NSFloatingWindowLevel];
            break;
        }
}
} // namespace kf::midi
