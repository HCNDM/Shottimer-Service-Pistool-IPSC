#pragma once
#include "app.h"

// Text for every list screen - shared by the engine (row counts) and the UI.
int  menuCount(const AppState& a, Scr s);
void menuText(const AppState& a, Scr s, int i, char* label, char* value); // buffers >= 32
const char* menuTitle(Scr s);
