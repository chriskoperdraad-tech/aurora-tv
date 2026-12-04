/*
 * Own variant: pbnjson on webOS 3 (LG C7, webOS 3.9.3) has no jboolean_true() / jboolean_false().
 * smp_player.c calls both, so ss4s-smp-webos3 failed to load there ("undefined symbol: jboolean_true")
 * and Spark fell back to ndl-webos4, which only does H.264. CMakeLists.txt adds this file to the
 * webOS 3 and 4 SMP modules. Where pbnjson does export them, the dynamic linker finds those first
 * (the app itself links pbnjson), so this only fills the gap.
 */
#include <stdbool.h>

#include <pbnjson.h>

jvalue_ref jboolean_true() {
    return jboolean_create(true);
}

jvalue_ref jboolean_false() {
    return jboolean_create(false);
}
