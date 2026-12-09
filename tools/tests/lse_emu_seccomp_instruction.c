// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdint.h>

uint64_t lse_test_add(uint64_t *address, uint64_t value) {
    uint64_t old;
    __asm__ volatile("ldaddal %x1, %x0, [%2]" : "=&r"(old) : "r"(value), "r"(address) : "memory");
    return old;
}
