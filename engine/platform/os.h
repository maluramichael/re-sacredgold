#pragma once
// Win32 types and key codes on every system (<windows.h> on Windows), from anvil.
#ifdef _WIN32
#include <windows.h>
// re/os.h removes the empty macros near and far, but SDK headers that come later need them for FAR and NEAR.
#pragma push_macro("near")
#pragma push_macro("far")
#endif
#include "re/os.h"
#ifdef _WIN32
#pragma pop_macro("far")
#pragma pop_macro("near")
#endif
