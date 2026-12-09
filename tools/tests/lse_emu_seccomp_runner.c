// SPDX-License-Identifier: GPL-3.0-or-later
// Install a seccomp filter before dlopening LSE-Emu. RWX mprotect receives
// EPERM; the emulator must fall back to SIGILL emulation for the test DSO.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>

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

    /* Deny only RWX mprotect requests with EPERM. This models a filter
       that refuses code-page patching but permits ordinary linker mprotects. */
    struct sock_filter filter[] = {
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_mprotect, 0, 4),
        BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, args[2])),
        BPF_STMT(BPF_ALU | BPF_AND | BPF_K, PROT_WRITE | PROT_EXEC),
        BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, PROT_WRITE | PROT_EXEC, 0, 1),
        BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA)),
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

    puts("seccomp mprotect-denied fallback ok");
    return 0;
}
