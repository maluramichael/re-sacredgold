// re-sacredgold-launcher (.exe on Windows): the launcher of anvil ("Big Box", docs/launcher.md) with the controls of
// sacred.h. Play writes what was changed to sacred.ini beside the program and starts re-sacredgold (else sacred).
#ifdef _WIN32
#include <windows.h>

#include <cstdlib>
#endif

#include "sacred.h"

#ifdef _WIN32
#pragma comment(linker,                                                                        \
                "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' " \
                "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#endif

namespace {

int run(int argc, char** argv) {
    sacred::launcher::View view(sacred::launcher::theme());
    sacred::launcher::Launcher launcher(sacred::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, argc, argv);
}

}  // namespace

#ifdef _WIN32
// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return run(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return run(argc, argv);
}
#endif
