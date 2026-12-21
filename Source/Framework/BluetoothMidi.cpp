// No pairing window off the Mac, as JUCE's isAvailable() is false on Windows and Linux.
#include "BluetoothMidi.h"

namespace kf::midi
{
bool bluetoothPairingAvailable() { return false; }
void openBluetoothPairing() {}
} // namespace kf::midi
