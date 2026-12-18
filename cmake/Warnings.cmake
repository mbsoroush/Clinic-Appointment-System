# An INTERFACE library holds no code, only settings that targets can link to.
add_library(clinic_warnings INTERFACE)
target_compile_options(clinic_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Werror
  -Wshadow -Wconversion -Wsign-conversion
  -Wold-style-cast -Wnon-virtual-dtor -Woverloaded-virtual
  -Wnull-dereference -Wimplicit-fallthrough)
