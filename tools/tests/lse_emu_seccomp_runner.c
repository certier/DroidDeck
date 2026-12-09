// SPDX-License-Identifier: GPL-3.0-or-later
// Install an allow-all seccomp filter before dlopening LSE-Emu. The emulator
// must detect the inherited filter and leave patching disabled, while still
// trapping and emulating an LSE instruction in the subsequently loaded DSO.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/prctl.h>

typedef uint64_t (*lse_add_fn)(uint64_t *, uint64_t);

static void fail(const char *what) {
    perror(what);
    exit(1);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s <liblse_emu.so> <lse-instruction.so>\n", argv[0]);
        return 2;
    }

    struct sock_filter filter[] = {
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
    };
    struct sock_fprog program = {
        .len = (unsigned short)(sizeof(filter) / sizeof(filter[0])),
        .filter = filter,
    };

    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) < 0) fail("PR_SET_NO_NEW_PRIVS");
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) < 0) fail("PR_SET_SECCOMP");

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

    puts("seccomp trap-only ok");
    return 0;
}
