/*
    BluetoothMidi - the system's own window for pairing Bluetooth MIDI
    devices, as JUCE's BluetoothMidiDevicePairingDialogue (0199, layer 7,
    piece 5b): on the Mac, CoreAudioKit's CABTLEMIDIWindowController, which
    the Audio tab's Bluetooth MIDI button opens; elsewhere there's none, as
    with JUCE. A device paired there becomes a MIDI port like any other.
    docs/framework/device-manager.md.
*/

#pragma once

namespace kf::midi
{
// Whether this system has a pairing window (JUCE's isAvailable): the Mac's only.
bool bluetoothPairingAvailable();

// Shows it, over Kalibre's own windows when they float (JUCE's open with no
// bounds). Nothing happens where there's none. Message thread.
void openBluetoothPairing();
} // namespace kf::midi
