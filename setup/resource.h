// Ressourcen-IDs von re-sacredgold-setup.exe, gemeinsam für setup.rc und setup.cpp
#define IDD_SETUP 100
#define IDC_GAME 1001
#define IDC_BROWSE 1002
#define IDC_STATUS 1003
#define IDC_TARGET 1004
#define IDC_DESKTOP 1005
#define IDC_UNINSTALL 1006
// re-sacredgold.exe als Payload (payload-<config>.rc, von setup/CMakeLists.txt erzeugt)
#define IDR_PAYLOAD 2000
// re-sacredgold-launcher.exe (launcher/, docs/launcher.md), ebenfalls aus payload-<config>.rc
#define IDR_LAUNCHER 2001
// LICENSE und NOTICE des Repos, liegen nach der Installation als LICENSE.txt und NOTICE.txt neben der Exe
#define IDR_LICENSE 2002
#define IDR_NOTICE 2003
