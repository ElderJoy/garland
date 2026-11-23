# PlatformIO: link the native test build with the same sanitizers it compiles with.
Import("env")  # noqa: F821
env.Append(LINKFLAGS=["-fsanitize=address,undefined"])  # noqa: F821
