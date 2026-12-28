// @coop: forced into every game source file (src/engine, src/overlays, src/sys, src/audio, src/mods and the files
// directly in src), never the port's own: all the game's variables then live in two sections of their own, which a
// save state copies whole (see SaveState.cpp). Constant data stays where it is.
#ifdef _MSC_VER
#pragma data_seg(".gdata")
#pragma bss_seg(".gbss")
#elif defined(__clang__) && defined(__ELF__)
// @lan: Android. (The linker knows where sections with such names begin and end. For GCC see SaveStateSections.ld.in)
#pragma clang section data = "gdata" bss = "gbss"
#endif
