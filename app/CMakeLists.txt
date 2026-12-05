add_executable(sacred WIN32 main.cpp options.cpp app.h)
target_link_libraries(sacred PRIVATE sacred_engine)
set_target_properties(sacred PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /LARGEADDRESSAWARE")
