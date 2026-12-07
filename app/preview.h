#pragma once
// Prüfansichten der Pakete: jede app/preview_<modul>.cpp registriert sich mit SACRED_PREVIEW und wird mit
// "sacred.exe -preview <name>" gestartet. So berühren parallele Pakete weder main.cpp noch CMakeLists.txt.
// Eigene Optionen liest eine Ansicht mit arg_value/arg_flag (app.h) selbst.
#include <string>
#include <vector>

#include "app.h"

namespace sacred {

class Vfs;

using PreviewFn = int (*)(const Options& opt, const Vfs& vfs);

struct PreviewRegistry {
    struct Entry {
        const char* name;
        const char* help;
        PreviewFn fn;
    };
    static std::vector<Entry>& all() {
        static std::vector<Entry> entries;
        return entries;
    }
};

struct PreviewRegistrar {
    PreviewRegistrar(const char* name, const char* help, PreviewFn fn) {
        PreviewRegistry::all().push_back({name, help, fn});
    }
};

}  // namespace sacred

#define SACRED_PREVIEW(name, help, fn) static ::sacred::PreviewRegistrar fn##_preview_registrar(name, help, &(fn))
