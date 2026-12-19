// rosetta_shim: makes native (arm64) Pro Tools talk to its legacy control surfaces again
// (ICON D-Control and D-Command, C|24 and the like).
//
// Pro Tools asks macOS "am I running under Rosetta?" (sysctl.proc_translated) and disables its
// Ethernet control surfaces when the answer is no. This library is loaded into Pro Tools and
// answers "yes" to that one question, but only when the question comes from the control-surface
// code. Everything else (audio engine, Qt, crash reporter, analytics) still gets the real answer.
//
// Pro Tools itself is not modified. Avid signs it with the entitlements
// allow-dyld-environment-variables and disable-library-validation, so DYLD_INSERT_LIBRARIES is
// something Pro Tools allows by itself. The copy protection is not involved.
//
// Build: clang -arch arm64 -dynamiclib -o rosetta_shim.dylib rosetta_shim.c
// Run:   ./start.sh, or build the starter app with ./make_app.sh
// Log:   /tmp/rosetta_shim.log gets every proc_translated query with its call stack and the
//        answer given. It is appended to on every launch, delete it when you like.
// Knob:  ROSETTA_SHIM_MATCH, comma-separated substrings of (mangled) caller symbols that get
//        "yes". Default below. "*" answers yes to everyone, "" only logs and always tells the
//        truth. The log-only mode is how I found the callers, and how you check your own
//        hardware or find them again after an update renames things.
#include <dlfcn.h>
#include <execinfo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>

// THWCMgr restores and detects the controllers, TPeripheralsDialog is Setup > Peripherals,
// TEtherman starts the Ethernet transport. All three check for Rosetta, and none of them is
// specific to one controller model.
#define DEFAULT_MATCH "THWCMgr,PeripheralsDialog,Ether"

#define DEPTH 12  // frames to inspect; the deepest match in my logs sits at frame 8

// Does this symbol contain one of the comma-separated substrings in match?
static int wanted(const char *sym, const char *match) {
    if (!strcmp(match, "*")) return 1;
    for (const char *p = match; *p;) {
        size_t n = strcspn(p, ",");
        if (n && sym && n < 64) {
            char pat[64];
            memcpy(pat, p, n); pat[n] = 0;
            if (strstr(sym, pat)) return 1;
        }
        p += n + (p[n] == ',');
    }
    return 0;
}

static int shim_sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen) {
    if (name && !strcmp(name, "sysctl.proc_translated") && oldp && oldlenp && *oldlenp >= sizeof(int)) {
        const char *match = getenv("ROSETTA_SHIM_MATCH");
        if (!match) match = DEFAULT_MATCH;
        void *bt[DEPTH];
        const char *sym[DEPTH] = {0}, *img[DEPTH] = {0};
        unsigned long off[DEPTH] = {0};
        int n = backtrace(bt, DEPTH), lie = !strcmp(match, "*");
        for (int i = 1; i < n; i++) {  // frame 0 is this function
            Dl_info d;
            if (!dladdr(bt[i], &d) || !d.dli_fname) continue;
            const char *s = strrchr(d.dli_fname, '/');
            img[i] = s ? s + 1 : d.dli_fname;
            off[i] = (unsigned long)((char *)bt[i] - (char *)d.dli_fbase);
            sym[i] = d.dli_sname;
            if (wanted(sym[i], match)) lie = 1;
        }
        FILE *f = fopen("/tmp/rosetta_shim.log", "a");
        if (f) {
            fprintf(f, "proc_translated -> %s\n", lie ? "1" : "real");
            for (int i = 1; i < n; i++) fprintf(f, "  %s+0x%lx  %s\n", img[i] ? img[i] : "?", off[i], sym[i] ? sym[i] : "?");
            fclose(f);
        }
        if (lie) { *(int *)oldp = 1; *oldlenp = sizeof(int); return 0; }
    }
    return sysctlbyname(name, oldp, oldlenp, newp, newlen);
}

// dyld interposing: inside this process, calls to sysctlbyname from other images land in
// shim_sysctlbyname. The call above comes from this image, so it reaches the real one.
__attribute__((used, section("__DATA,__interpose"))) static struct { const void *repl, *orig; } interposers[] = {
    {(const void *)shim_sysctlbyname, (const void *)sysctlbyname},
};
