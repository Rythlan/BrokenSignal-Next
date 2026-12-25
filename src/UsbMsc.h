#pragma once
#include "State.h"

// USB disk mode: shares the SD card with a PC over USB MSC.
void enterUsbMode();
void exitUsbMode();
void handleUsbInput(Keyboard_Class::KeysState &ks);
bool usbMscHostConnected();