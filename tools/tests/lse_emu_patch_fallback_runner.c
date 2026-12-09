// SPDX-License-Identifier: GPL-3.0-or-later
// Load the LSE emulator and a DSO containing LDAPR + LDADDAL. The CI build
// of the emulator can force patch_word() to return an error; the instructions
// must still complete through the SIGILL emulation path.
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef uint64_t (*lse_add_fn)(uint64_t *, uint64_t);

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <liblse_emu.so> <lse-instruction.so>\n", argv[0]);
        return 2;
    }

    void *emu = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL);
    if (!emu) {
        fprintf(stderr, "dlopen LSE emulator: %s\n", dlerror());
        return 1;
    }
    void *instruction = dlopen(argv[2], RTLD_NOW | RTLD_LOCAL);
    if (!instruction) {
        fprintf(stderr, "dlopen LSE test DSO: %s\n", dlerror());
        return 1;
    }

    dlerror();
    lse_add_fn add = (lse_add_fn)dlsym(instruction, "lse_test_add");
    const char *error = dlerror();
    if (error || !add) {
        fprintf(stderr, "dlsym lse_test_add: %s\n", error ? error : "missing symbol");
        return 1;
    }

    uint64_t counter = 0;
    for (uint64_t i = 0; i < 1000; i++) {
        if (add(&counter, 1) != i) {
            fprintf(stderr, "incorrect LSE result at iteration %llu\n", (unsigned long long)i);
            return 1;
        }
    }
    if (counter != 1000) {
        fprintf(stderr, "incorrect final counter: %llu\n", (unsigned long long)counter);
        return 1;
    }

    puts("patch-denied trap fallback ok");
    return 0;
}
