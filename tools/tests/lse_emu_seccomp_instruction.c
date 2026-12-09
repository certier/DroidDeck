// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdint.h>

uint64_t lse_test_add(uint64_t *address, uint64_t value) {
    uint64_t loaded, old;
    /* LDAPR is the emulator's file-backed patchable form; LDADDAL remains
       on the trap path. Denying RWX mprotect must not break either form. */
    __asm__ volatile("ldapr %0, [%1]" : "=&r"(loaded) : "r"(address) : "memory");
    __asm__ volatile("ldaddal %x1, %x0, [%2]" : "=&r"(old) : "r"(value), "r"(address) : "memory");
    if (loaded == UINT64_MAX) return loaded;
    return old;
}
