# Prüf-Builds für tools/check.ps1 (HANDBUCH.md Abschnitt 26). Vorlage: re-playbook/templates/cmake/ReCheck.cmake.
# Einbinden nach project() und NACH den eigenen Compiler-Einstellungen, vor add_subdirectory:
#   include(cmake/ReCheck.cmake)
# Der Wächter auf das Toolset (v141_xp, 32 Bit; Abschnitt 1) muss die Prüf-Builds durchlassen:
#   if(NOT RE_CHECK AND NOT ...) message(FATAL_ERROR ...)
# RE_CHECK steht beim ersten Lauf schon im Cache, weil check.ps1 es mit -D übergibt.
set(RE_CHECK "" CACHE STRING "leer (normaler Build), asan oder leak; nur über tools/check.ps1")
if(RE_CHECK)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
  if(RE_CHECK STREQUAL "asan")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    add_compile_options(/fsanitize=address /Zi)
    add_link_options(/INCREMENTAL:NO /DEBUG)
  elseif(RE_CHECK STREQUAL "leak")
    # Debug-Heap der CRT (tests/leak_check.h). Verträgt sich nicht mit ASan, deshalb ein eigener Build.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDebug")
  else()
    message(FATAL_ERROR "RE_CHECK muss asan oder leak sein, nicht '${RE_CHECK}'")
  endif()
endif()
