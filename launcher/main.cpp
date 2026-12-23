// re-sacredgold-launcher.exe: the launcher of anvil ("Big Box", docs/launcher.md) with the controls of sacred.h. Play
// writes what was changed to sacred.ini beside the program and starts re-sacredgold.exe (else sacred.exe).
#include <windows.h>

#include <cstdlib>

#include "sacred.h"

#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    sacred::launcher::View view(sacred::launcher::theme());
    sacred::launcher::Launcher launcher(sacred::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, __argc, __argv);
}
