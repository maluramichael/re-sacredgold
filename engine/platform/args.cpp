#include "platform/args.h"

#include <cstdlib>
#include <initializer_list>
#include <string>
#include <vector>

#include "platform/os.h"
#ifdef _WIN32
#include "re/os.h"  // elsewhere its key names clash with those of platform/os.h
#endif

namespace sacred {

#ifdef _WIN32

namespace {

struct Arguments {
    std::vector<std::string> text = re::command_line();
    std::vector<char*> pointers;

    Arguments() {
        text.insert(text.begin(), "sacred");  // the place of the program name, nobody reads it
        for (std::string& argument : text) pointers.push_back(&argument[0]);
        pointers.push_back(nullptr);
    }
};

Arguments& arguments() {
    static Arguments kept;
    return kept;
}

}  // namespace

int process_argc() {
    return int(arguments().text.size());
}

char** process_argv() {
    return arguments().pointers.data();
}

void set_process_args(int, char**) {}

bool system_language_is_german() {
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
}

void set_process_env(const char* name, const char* value) {
    _putenv_s(name, value);
}

#else

namespace {
int g_argc = 0;
char** g_argv = nullptr;
}  // namespace

int process_argc() {
    return g_argc;
}

char** process_argv() {
    return g_argv;
}

void set_process_args(int argc, char** argv) {
    g_argc = argc;
    g_argv = argv;
}

void set_process_env(const char* name, const char* value) {
    setenv(name, value, 1);
}

bool system_language_is_german() {
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* v = std::getenv(name);
        if (v && *v) return v[0] == 'd' && v[1] == 'e';
    }
    return false;
}

#endif

}  // namespace sacred
