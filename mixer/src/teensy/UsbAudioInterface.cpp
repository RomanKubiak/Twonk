// The multichannel USB audio core adds this source, which the framework's own core does not have,
// so the build that swaps in the patched core (tools/uac2_core.py) never sees it: compiled here,
// from the patched copy on the include path.
#include "usb_audio_interface.cpp"
