#pragma once
// Command line and environment of the process without the header of Windows. The arguments are UTF-8 on every system
// and live as long as the process: on Windows they come from re::command_line, elsewhere main() sets them with
// set_process_args.
namespace sacred {

int process_argc();
char** process_argv();
// Nur außerhalb von Windows: vom main() der Exe gerufen, bevor jemand die Kommandozeile liest.
void set_process_args(int argc, char** argv);

// Setzt eine Umgebungsvariable im eigenen Prozess (Windows: _putenv_s, sonst setenv).
void set_process_env(const char* name, const char* value);

// Ob die Oberfläche des Systems deutsch ist (Windows: Anzeigesprache, sonst LC_ALL, LC_MESSAGES oder LANG).
bool system_language_is_german();

}  // namespace sacred
