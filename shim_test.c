// Self-test for the shim: a caller with "THWCMgr" in its name gets 1, any other caller gets
// the truth. Run it natively on Apple Silicon (the truth has to be 0):
//   clang -arch arm64 -dynamiclib -o rosetta_shim.dylib rosetta_shim.c
//   clang -arch arm64 -o shim_test shim_test.c
//   DYLD_INSERT_LIBRARIES=$PWD/rosetta_shim.dylib ./shim_test
#include <assert.h>
#include <stdio.h>
#include <sys/sysctl.h>

static int query(void) {
    int v = 0;
    size_t len = sizeof v;
    assert(!sysctlbyname("sysctl.proc_translated", &v, &len, 0, 0));
    return v;
}

// noinline and the empty asm keep both callers as real frames on the stack. Without them an
// optimising compiler may inline or tail-call, and the shim never sees their names.
__attribute__((noinline)) int THWCMgr_fake(void) { int v = query(); __asm__(""); return v; }
__attribute__((noinline)) int audio_engine(void) { int v = query(); __asm__(""); return v; }

int main(void) {
    int a = THWCMgr_fake(), b = audio_engine();
    printf("THWCMgr=%d other=%d\n", a, b);
    assert(a == 1 && b == 0);
    return 0;
}
