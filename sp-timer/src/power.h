#pragma once

void powerCheckWake();   // call first in setup(): back to sleep unless the knob is held
void powerOff();         // switch everything off, deep sleep until the knob is held
