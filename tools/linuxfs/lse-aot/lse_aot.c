// SPDX-License-Identifier: GPL-3.0-or-later
// Ahead-of-time ARMv8.1 LSE & LDAPR rewriter for ARMv8.0-A ELF64 binaries.

#define _POSIX_C_SOURCE 200809L
#include <elf.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAX_STUB_WORDS 28
#define BRANCH_LIMIT   0x08000000LL
#define MIN_SEG_ALIGN  0x10000ULL

#define STP_PRE(a, b, sz) (0xA9800000u | ((((uint32_t)(-(sz) / 8)) & 0x7Fu) << 15) | ((b) << 10) | (31u << 5) | (a))
#define LDP_POST(a, b, sz) (0xA8C00000u | ((((uint32_t)((sz) / 8)) & 0x7Fu) << 15) | ((b) << 10) | (31u << 5) | (a))
#define STP_OFF(a, b, off) (0xA9000000u | ((((uint32_t)((off) / 8)) & 0x7Fu) << 15) | ((b) << 10) | (31u << 5) | (a))
#define LDP_OFF(a, b, off) (0xA9400000u | ((((uint32_t)((off) / 8)) & 0x7Fu) << 15) | ((b) << 10) | (31u << 5) | (a))
#define STR_SP(r, off)     (0xF9000000u | (((uint32_t)((off) / 8)) << 10) | (31u << 5) | (r))
#define LDR_SP(r, off)     (0xF9400000u | (((uint32_t)((off) / 8)) << 10) | (31u << 5) | (r))
#define ADD_SP(d, imm)     (0x91000000u | (((uint32_t)(imm)) << 10) | (31u << 5) | (d))
#define MOVX(d, m)         (0xAA0003E0u | ((m) << 16) | (d))
#define W(x)               do { uint32_t _v = (x); w[n++] = _v; } while (0)

static uint64_t align_up(uint64_t v, uint64_t a) {
    return (v + (a - 1)) & ~(a - 1);
}

static uint32_t rd32(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}

static void wr32(uint8_t *p, uint32_t v) {
    memcpy(p, &v, sizeof v);
}

static uint32_t ldx(unsigned sz, unsigned acq, unsigned rt, unsigned rn) {
    return (sz << 30) | 0x085F7C00u | (acq << 15) | (rn << 5) | rt;
}

static uint32_t stx(unsigned sz, unsigned rel, unsigned rs, unsigned rt, unsigned rn) {
    return (sz << 30) | 0x08007C00u | (rs << 16) | (rel << 15) | (rn << 5) | rt;
}

static uint32_t alu(unsigned op, unsigned d, unsigned n, unsigned m) {
    static const uint32_t base[4] = { 0x8B000000u, 0x8A200000u, 0xCA000000u, 0xAA000000u };
    return base[op] | (m << 16) | (n << 5) | d;
}

enum insn_kind {
    KIND_NONE = 0,
    KIND_LDAPR,
    KIND_LDOP,
    KIND_MINMAX,
    KIND_SWP,
    KIND_CAS,
    KIND_CASP
};

struct decoded {
    enum insn_kind kind;
    unsigned size, rt, rn, rs, acq, rel, op;
};

static struct decoded decode_lse(uint32_t i) {
    struct decoded d = {0};
    d.size = i >> 30;
    d.rt = i & 31u;
    d.rn = (i >> 5) & 31u;
    d.rs = (i >> 16) & 31u;

    if ((i & 0x3FFFFC00u) == 0x38BFC000u) {
        d.kind = KIND_LDAPR;
        return d;
    }
    if ((i & 0x3F200C00u) == 0x38200000u) {
        unsigned o3 = (i >> 15) & 1u, opc = (i >> 12) & 7u;
        if (!o3 && opc <= 3u) {
            d.kind = KIND_LDOP;
            d.op = opc;
        } else if (!o3) {
            d.kind = KIND_MINMAX;
            d.op = opc;
        } else if (o3 && opc == 0u) {
            d.kind = KIND_SWP;
        } else {
            return d;
        }
        d.acq = (i >> 23) & 1u;
        d.rel = (i >> 22) & 1u;
        return d;
    }
    if ((i & 0x3FA07C00u) == 0x08A07C00u) {
        d.kind = KIND_CAS;
        d.acq = (i >> 22) & 1u;
        d.rel = (i >> 15) & 1u;
        return d;
    }
    if ((i & 0xBFA07C00u) == 0x08207C00u) {
        if (d.size > 1u || (d.rs & 1u) || (d.rt & 1u) || d.rs >= 30u || d.rt >= 30u)
            return d;
        d.kind = KIND_CASP;
        d.acq = (i >> 22) & 1u;
        d.rel = (i >> 15) & 1u;
        return d;
    }
    return d;
}

static bool encode_branch(uint64_t from, uint64_t to, uint32_t *out) {
    int64_t off = (int64_t)to - (int64_t)from;
    if ((off & 3) != 0 || off < -BRANCH_LIMIT || off >= BRANCH_LIMIT)
        return false;
    *out = 0x14000000u | (((uint32_t)(off >> 2)) & 0x03FFFFFFu);
    return true;
}

static int gen_casp(uint32_t *w, uint64_t stub, uint64_t ret, const struct decoded *d, bool use_yield) {
    const uint32_t LDXP = d->size ? 0xC87F0000u : 0x887F0000u;
    const uint32_t STXP = d->size ? 0xC8200000u : 0x88200000u;
    const uint32_t EOR  = d->size ? 0xCA000000u : 0x4A000000u;
    const uint32_t ORR  = d->size ? 0xAA000000u : 0x2A000000u;
    unsigned need = (d->rn == 31u) ? 5u : 4u;
    unsigned t[5], k = 0;
    for (unsigned r = 9; r <= 17 && k < need; r++) {
        if (r != d->rs && r != d->rs + 1 && r != d->rt && r != d->rt + 1 && r != d->rn)
            t[k++] = r;
    }
    if (k < need) return 0;

    unsigned t0 = t[0], t1 = t[1], t2 = t[2], t3 = t[3];
    unsigned base = d->rn;
    int frame = (d->rn == 31u) ? 48 : 32;
    int n = 0;

    W(STP_PRE(t0, t1, frame));
    W(STP_OFF(t2, t3, 16));
    if (d->rn == 31u) {
        W(STR_SP(t[4], 32));
        W(ADD_SP(t[4], frame));
        base = t[4];
    }

    int loop = n;
    W(LDXP | (d->acq << 15) | (t1 << 10) | (base << 5) | t0);
    W(EOR | (d->rs << 16) | (t0 << 5) | t2);
    W(EOR | ((d->rs + 1) << 16) | (t1 << 5) | t3);
    W(ORR | (t3 << 16) | (t2 << 5) | t2);
    W(0xB4000000u | (3u << 5) | t2);                                          // cbz t2, match
    W(STXP | (t2 << 16) | (d->rel << 15) | (t1 << 10) | (base << 5) | t0);    // store-back keeps ldxp atomic
    W(0x14000002u);                                                           // b check
    W(STXP | (t2 << 16) | (d->rel << 15) | ((d->rt + 1) << 10) | (base << 5) | d->rt);

    int retry_br = n;
    if (use_yield) W(0x35000000u | (1u << 5) | t2);
    else           W(0x35000000u | (((unsigned)(loop - n) & 0x7FFFFu) << 5) | t2);

    W(MOVX(d->rs, t0));
    W(MOVX(d->rs + 1, t1));
    if (d->rn == 31u) W(LDR_SP(t[4], 32));
    W(LDP_OFF(t2, t3, 16));
    W(LDP_POST(t0, t1, frame));

    uint32_t back = 0;
    if (stub && !encode_branch(stub + 4ULL * (uint64_t)n, ret, &back)) return -1;
    W(back);

    if (use_yield) {
        int retry_lbl = n;
        w[retry_br] = 0x35000000u | (((unsigned)(retry_lbl - retry_br) & 0x7FFFFu) << 5) | t2;
        W(0xD503203Fu);                                                       // yield
        W(0x14000000u | (((uint32_t)(loop - n)) & 0x03FFFFFFu));
    }
    return n;
}

static int gen_stub(uint32_t *w, uint64_t stub, uint64_t ret, const struct decoded *d, bool use_yield) {
    if (d->kind == KIND_CASP) return gen_casp(w, stub, ret, d, use_yield);
    if (d->kind == KIND_NONE || d->kind == KIND_LDAPR) return 0;

    unsigned need = (d->rn == 31u) ? 4u : 3u;
    unsigned t[4], k = 0;
    for (unsigned r = 9; r <= 17 && k < need; r++) {
        if (r != d->rs && r != d->rt && r != d->rn)
            t[k++] = r;
    }
    if (k < need) return 0;

    unsigned t0 = t[0], t1 = t[1], t2 = t[2];
    unsigned base = d->rn;
    bool save_nzcv = (d->kind == KIND_MINMAX);
    int frame = (d->rn == 31u || save_nzcv) ? 48 : 32;
    int n = 0;

    W(STP_PRE(t0, t1, frame));
    W(STR_SP(t2, 16));
    if (d->rn == 31u) {
        W(STR_SP(t[3], 24));
        W(ADD_SP(t[3], frame));
        base = t[3];
    }
    if (save_nzcv) {
        W(0xD53B4200u | t2);                                                  // mrs t2, nzcv
        W(STR_SP(t2, 32));
    }

    int loop = n;
    W(ldx(d->size, d->acq, t0, base));
    if (d->kind == KIND_SWP) {
        W(stx(d->size, d->rel, t2, d->rs, base));
    } else if (d->kind == KIND_MINMAX) {
        static const unsigned cc[4] = { 0xC, 0xB, 0x8, 0x3 };
        unsigned sgn = !(d->op & 2u), sf = (d->size == 3u), cmpn = t0;
        if (d->size < 2u && sgn) {
            W((d->size == 1u ? 0x13003C00u : 0x13001C00u) | (t0 << 5) | t1);
            cmpn = t1;
        }
        if (d->size < 2u) {
            unsigned ext = sgn ? (d->size == 1u ? 5u : 4u) : (d->size == 1u ? 1u : 0u);
            W(0x6B20001Fu | (d->rs << 16) | (ext << 13) | (cmpn << 5));
        } else {
            W((sf ? 0xEB00001Fu : 0x6B00001Fu) | (d->rs << 16) | (t0 << 5));
        }
        W((sf ? 0x9A800000u : 0x1A800000u) | (d->rs << 16) | (cc[d->op - 4u] << 12) | (t0 << 5) | t1);
        W(stx(d->size, d->rel, t2, t1, base));
    } else if (d->kind == KIND_LDOP) {
        W(alu(d->op, t1, t0, d->rs));
        W(stx(d->size, d->rel, t2, t1, base));
    } else {
        if (d->size == 3u)      W(0xCA000000u | (d->rs << 16) | (t0 << 5) | t1);
        else if (d->size == 2u) W(0x4A000000u | (d->rs << 16) | (t0 << 5) | t1);
        else {
            W((d->size == 1u ? 0x53003C00u : 0x53001C00u) | (d->rs << 5) | t1);
            W(0xCA000000u | (t1 << 16) | (t0 << 5) | t1);
        }
        W(0xB5000000u | (3u << 5) | t1);                                      // cbnz t1, fail
        W(stx(d->size, d->rel, t2, d->rt, base));
    }

    int retry_br = n;
    if (use_yield) W(0x35000000u | (1u << 5) | t2);
    else           W(0x35000000u | (((unsigned)(loop - n) & 0x7FFFFu) << 5) | t2);

    if (d->kind == KIND_CAS) W(0xD5033F5Fu);                                  // fail: clrex
    if (d->kind == KIND_CAS) { if (d->rs != 31u) W(MOVX(d->rs, t0)); }
    else if (d->rt != 31u) W(MOVX(d->rt, t0));
    if (save_nzcv) {
        W(LDR_SP(t2, 32));
        W(0xD51B4200u | t2);                                                  // msr nzcv, t2
    }
    if (d->rn == 31u) W(LDR_SP(t[3], 24));
    W(LDR_SP(t2, 16));
    W(LDP_POST(t0, t1, frame));

    uint32_t back = 0;
    if (stub && !encode_branch(stub + 4ULL * (uint64_t)n, ret, &back)) return -1;
    W(back);

    if (use_yield) {
        int retry_lbl = n;
        w[retry_br] = 0x35000000u | (((unsigned)(retry_lbl - retry_br) & 0x7FFFFu) << 5) | t2;
        W(0xD503203Fu);                                                       // yield
        W(0x14000000u | (((uint32_t)(loop - n)) & 0x03FFFFFFu));
    }
    return n;
}

struct map_sym {
    uint16_t shndx;
    uint64_t addr;
    bool is_data;
};

static int cmp_map_sym(const void *a, const void *b) {
    const struct map_sym *x = (const struct map_sym *)a;
    const struct map_sym *y = (const struct map_sym *)b;
    if (x->shndx != y->shndx) return (x->shndx < y->shndx) ? -1 : 1;
    if (x->addr != y->addr) return (x->addr < y->addr) ? -1 : 1;
    return 0;
}

struct site {
    uint64_t file_off;
    uint64_t vaddr;
    uint32_t insn;
    struct decoded dec;
};

struct stats {
    size_t ldapr, ldop, minmax, swp, cas, casp, unsupported;
};

static void count_site(struct stats *s, enum insn_kind k) {
    switch (k) {
    case KIND_LDAPR:  s->ldapr++;  break;
    case KIND_LDOP:   s->ldop++;   break;
    case KIND_MINMAX: s->minmax++; break;
    case KIND_SWP:    s->swp++;    break;
    case KIND_CAS:    s->cas++;    break;
    case KIND_CASP:   s->casp++;   break;
    default: break;
    }
}

static bool load_file(const char *path, uint8_t **out_buf, size_t *out_len) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) { fprintf(stderr, "lse-aot: open %s: %s\n", path, strerror(errno)); return false; }
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size < (off_t)sizeof(Elf64_Ehdr)) {
        close(fd);
        fprintf(stderr, "lse-aot: invalid file %s\n", path);
        return false;
    }
    size_t len = (size_t)st.st_size;
    uint8_t *buf = malloc(len);
    if (!buf) { close(fd); return false; }
    size_t got = 0;
    while (got < len) {
        ssize_t r = read(fd, buf + got, len - got);
        if (r <= 0) { free(buf); close(fd); return false; }
        got += (size_t)r;
    }
    close(fd);
    *out_buf = buf;
    *out_len = len;
    return true;
}

static bool write_all(int fd, const void *buf, size_t len) {
    const uint8_t *p = (const uint8_t *)buf;
    size_t put = 0;
    while (put < len) {
        ssize_t w = write(fd, p + put, len - put);
        if (w <= 0) return false;
        put += (size_t)w;
    }
    return true;
}

static bool is_valid_elf64_aarch64(const uint8_t *buf, size_t len, const Elf64_Ehdr **out_ehdr) {
    if (len < sizeof(Elf64_Ehdr)) return false;
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)buf;
    if (memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0) return false;
    if (eh->e_ident[EI_CLASS] != ELFCLASS64 || eh->e_ident[EI_DATA] != ELFDATA2LSB) return false;
    if (eh->e_machine != EM_AARCH64) return false;
    if (eh->e_type != ET_EXEC && eh->e_type != ET_DYN) return false;
    if (eh->e_phentsize != sizeof(Elf64_Phdr) || eh->e_phoff > len ||
        (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr) > len - eh->e_phoff) return false;
    if (eh->e_shnum > 0 && (eh->e_shentsize != sizeof(Elf64_Shdr) || eh->e_shoff > len ||
        (uint64_t)eh->e_shnum * sizeof(Elf64_Shdr) > len - eh->e_shoff)) return false;
    *out_ehdr = eh;
    return true;
}

static bool is_data_addr(const struct map_sym *syms, size_t nsyms, uint16_t shndx, uint64_t addr) {
    size_t lo = 0, hi = nsyms;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (syms[mid].shndx < shndx || (syms[mid].shndx == shndx && syms[mid].addr <= addr))
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo == 0 || syms[lo - 1].shndx != shndx) return false;
    return syms[lo - 1].is_data;
}

static void collect_mapping_symbols(const uint8_t *buf, size_t len, const Elf64_Ehdr *eh,
                                    struct map_sym **out_syms, size_t *out_nsyms) {
    *out_syms = NULL;
    *out_nsyms = 0;
    if (eh->e_shnum == 0) return;
    const Elf64_Shdr *shdrs = (const Elf64_Shdr *)(buf + eh->e_shoff);
    size_t cap = 0, n = 0;
    struct map_sym *syms = NULL;

    for (uint16_t si = 0; si < eh->e_shnum; si++) {
        const Elf64_Shdr *sh = &shdrs[si];
        if (sh->sh_type != SHT_SYMTAB || sh->sh_entsize != sizeof(Elf64_Sym)) continue;
        if (sh->sh_link >= eh->e_shnum) continue;
        if (sh->sh_offset > len || sh->sh_size > len - sh->sh_offset) continue;
        const Elf64_Shdr *strsh = &shdrs[sh->sh_link];
        if (strsh->sh_offset > len || strsh->sh_size > len - strsh->sh_offset) continue;
        const char *strs = (const char *)(buf + strsh->sh_offset);
        size_t strsz = (size_t)strsh->sh_size;
        size_t count = (size_t)(sh->sh_size / sizeof(Elf64_Sym));
        const Elf64_Sym *tab = (const Elf64_Sym *)(buf + sh->sh_offset);
        for (size_t k = 0; k < count; k++) {
            uint32_t noff = tab[k].st_name;
            if (noff >= strsz) continue;
            const char *name = strs + noff;
            bool is_x = (name[0] == '$' && name[1] == 'x' && (name[2] == '\0' || name[2] == '.'));
            bool is_d = (name[0] == '$' && name[1] == 'd' && (name[2] == '\0' || name[2] == '.'));
            if (!is_x && !is_d) continue;
            if (tab[k].st_shndx == SHN_UNDEF || tab[k].st_shndx >= SHN_LORESERVE) continue;
            if (n == cap) {
                size_t ncap = cap ? cap * 2 : 64;
                struct map_sym *tmp = realloc(syms, ncap * sizeof(*syms));
                if (!tmp) break;
                syms = tmp;
                cap = ncap;
            }
            syms[n].shndx = tab[k].st_shndx;
            syms[n].addr = tab[k].st_value;
            syms[n].is_data = is_d;
            n++;
        }
    }
    if (n > 1) qsort(syms, n, sizeof(*syms), cmp_map_sym);
    *out_syms = syms;
    *out_nsyms = n;
}

static bool collect_sites(const uint8_t *buf, size_t len, const Elf64_Ehdr *eh,
                          const struct map_sym *syms, size_t nsyms,
                          struct site **out_sites, size_t *out_nsites, struct stats *st) {
    *out_sites = NULL;
    *out_nsites = 0;
    size_t cap = 0, n = 0;
    struct site *sites = NULL;
    const Elf64_Shdr *shdrs = eh->e_shnum ? (const Elf64_Shdr *)(buf + eh->e_shoff) : NULL;

    if (shdrs) {
        for (uint16_t si = 0; si < eh->e_shnum; si++) {
            const Elf64_Shdr *sh = &shdrs[si];
            if (!(sh->sh_flags & SHF_EXECINSTR) || sh->sh_type == SHT_NOBITS) continue;
            if (sh->sh_offset > len || sh->sh_size > len - sh->sh_offset) continue;
            for (uint64_t off = 0; off + 4 <= sh->sh_size; off += 4) {
                uint64_t vaddr = sh->sh_addr + off;
                if (nsyms && is_data_addr(syms, nsyms, si, vaddr)) continue;
                uint32_t insn = rd32(buf + sh->sh_offset + off);
                struct decoded d = decode_lse(insn);
                if (d.kind == KIND_NONE) continue;
                if (n == cap) {
                    size_t ncap = cap ? cap * 2 : 64;
                    struct site *tmp = realloc(sites, ncap * sizeof(*sites));
                    if (!tmp) { free(sites); return false; }
                    sites = tmp;
                    cap = ncap;
                }
                sites[n].file_off = sh->sh_offset + off;
                sites[n].vaddr = vaddr;
                sites[n].insn = insn;
                sites[n].dec = d;
                n++;
                count_site(st, d.kind);
            }
        }
    } else {
        const Elf64_Phdr *phdrs = (const Elf64_Phdr *)(buf + eh->e_phoff);
        for (uint16_t pi = 0; pi < eh->e_phnum; pi++) {
            if (phdrs[pi].p_type != PT_LOAD || !(phdrs[pi].p_flags & PF_X)) continue;
            if (phdrs[pi].p_offset > len || phdrs[pi].p_filesz > len - phdrs[pi].p_offset) continue;
            for (uint64_t off = 0; off + 4 <= phdrs[pi].p_filesz; off += 4) {
                uint32_t insn = rd32(buf + phdrs[pi].p_offset + off);
                struct decoded d = decode_lse(insn);
                if (d.kind == KIND_NONE) continue;
                if (n == cap) {
                    size_t ncap = cap ? cap * 2 : 64;
                    struct site *tmp = realloc(sites, ncap * sizeof(*sites));
                    if (!tmp) { free(sites); return false; }
                    sites = tmp;
                    cap = ncap;
                }
                sites[n].file_off = phdrs[pi].p_offset + off;
                sites[n].vaddr = phdrs[pi].p_vaddr + off;
                sites[n].insn = insn;
                sites[n].dec = d;
                n++;
                count_site(st, d.kind);
            }
        }
    }
    *out_sites = sites;
    *out_nsites = n;
    return true;
}

static void usage(FILE *out) {
    fprintf(out,
        "Usage: lse-aot [options] <input.elf> [output.elf]\n"
        "  --scan            Audit binary and print LSE/LDAPR counts (no output written)\n"
        "  --json            Emit JSON output in --scan mode\n"
        "  --in-place-only   Only lower LDAPR[B|H] to LDAR[B|H] in place (no segment added)\n"
        "  --no-yield        Omit YIELD hint on contended LL/SC retries\n"
        "  --require-maps    Refuse to rewrite binaries without $x/$d mapping symbols\n");
}

int main(int argc, char **argv) {
    bool scan_only = false, json = false, in_place_only = false, use_yield = true, require_maps = false;
    const char *in_path = NULL, *out_path = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--scan") == 0) scan_only = true;
        else if (strcmp(argv[i], "--json") == 0) json = true;
        else if (strcmp(argv[i], "--in-place-only") == 0) in_place_only = true;
        else if (strcmp(argv[i], "--no-yield") == 0) use_yield = false;
        else if (strcmp(argv[i], "--require-maps") == 0) require_maps = true;
        else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) { usage(stdout); return 0; }
        else if (argv[i][0] == '-') { fprintf(stderr, "lse-aot: unknown option %s\n", argv[i]); usage(stderr); return 2; }
        else if (!in_path) in_path = argv[i];
        else if (!out_path) out_path = argv[i];
        else { usage(stderr); return 2; }
    }
    if (!in_path || (!scan_only && !out_path)) { usage(stderr); return 2; }

    uint8_t *buf = NULL;
    size_t len = 0;
    if (!load_file(in_path, &buf, &len)) return 1;

    const Elf64_Ehdr *eh = NULL;
    if (!is_valid_elf64_aarch64(buf, len, &eh)) {
        fprintf(stderr, "lse-aot: %s is not a supported little-endian AArch64 ELF64 binary\n", in_path);
        free(buf);
        return 1;
    }

    struct map_sym *syms = NULL;
    size_t nsyms = 0;
    collect_mapping_symbols(buf, len, eh, &syms, &nsyms);
    if (require_maps && nsyms == 0) {
        fprintf(stderr, "lse-aot: %s has no $x/$d mapping symbols\n", in_path);
        free(syms);
        free(buf);
        return 1;
    }

    struct site *sites = NULL;
    size_t nsites = 0;
    struct stats st = {0};
    if (!collect_sites(buf, len, eh, syms, nsyms, &sites, &nsites, &st)) {
        fprintf(stderr, "lse-aot: out of memory scanning %s\n", in_path);
        free(syms);
        free(buf);
        return 1;
    }

    size_t need_stubs = st.ldop + st.minmax + st.swp + st.cas + st.casp;
    if (scan_only) {
        if (json) {
            printf("{\"file\":\"%s\",\"mapping_symbols\":%zu,\"total\":%zu,\"in_place\":%zu,\"stubs\":%zu,"
                   "\"ldapr\":%zu,\"ldop\":%zu,\"minmax\":%zu,\"swp\":%zu,\"cas\":%zu,\"casp\":%zu}\n",
                   in_path, nsyms, nsites, st.ldapr, need_stubs,
                   st.ldapr, st.ldop, st.minmax, st.swp, st.cas, st.casp);
        } else {
            printf("%s: total=%zu in_place=%zu stubs=%zu (ldapr=%zu ldop=%zu minmax=%zu swp=%zu cas=%zu casp=%zu) mapping_symbols=%zu\n",
                   in_path, nsites, st.ldapr, need_stubs,
                   st.ldapr, st.ldop, st.minmax, st.swp, st.cas, st.casp, nsyms);
        }
        free(sites);
        free(syms);
        free(buf);
        return 0;
    }

    size_t lowered_in_place = 0, stubbed = 0;
    for (size_t i = 0; i < nsites; i++) {
        if (sites[i].dec.kind == KIND_LDAPR) {
            uint32_t ldar = (sites[i].insn & 0xC0000000u) | 0x08DFFC00u | (sites[i].insn & 0x3FFu);
            wr32(buf + sites[i].file_off, ldar);
            lowered_in_place++;
        }
    }

    uint8_t *extra = NULL;
    size_t extra_off = 0, extra_len = 0;

    if (!in_place_only && need_stubs > 0) {
        uint64_t seg_align = MIN_SEG_ALIGN;
        uint64_t max_end = 0;
        const Elf64_Phdr *old_ph = (const Elf64_Phdr *)(buf + eh->e_phoff);
        for (uint16_t pi = 0; pi < eh->e_phnum; pi++) {
            if (old_ph[pi].p_type != PT_LOAD) continue;
            if (old_ph[pi].p_align > seg_align) seg_align = old_ph[pi].p_align;
            uint64_t end = old_ph[pi].p_vaddr + old_ph[pi].p_memsz;
            if (end > max_end) max_end = end;
        }
        if ((seg_align & (seg_align - 1)) != 0) seg_align = MIN_SEG_ALIGN;

        int note_idx = -1;
        for (uint16_t pi = 0; pi < eh->e_phnum; pi++) {
            if (old_ph[pi].p_type == PT_NOTE) { note_idx = (int)pi; break; }
        }

        bool reuse_note = (note_idx >= 0);
        uint16_t new_phnum = reuse_note ? eh->e_phnum : (uint16_t)(eh->e_phnum + 1);
        size_t phdrs_bytes = reuse_note ? 0 : (size_t)new_phnum * sizeof(Elf64_Phdr);
        uint64_t stub_rel_off = reuse_note ? 0 : align_up(phdrs_bytes, 16);
        uint64_t new_seg_off = align_up(len > max_end ? len : max_end, seg_align);
        uint64_t new_seg_vaddr = new_seg_off;
        uint64_t stub_base_vaddr = new_seg_vaddr + stub_rel_off;

        size_t max_stub_bytes = need_stubs * MAX_STUB_WORDS * 4ULL;
        size_t new_seg_size = (size_t)align_up(stub_rel_off + max_stub_bytes, 16);
        extra = calloc(1, new_seg_size);
        if (!extra) {
            fprintf(stderr, "lse-aot: out of memory allocating stub segment\n");
            free(sites); free(syms); free(buf); return 1;
        }

        uint64_t cur = stub_rel_off;
        for (size_t i = 0; i < nsites; i++) {
            if (sites[i].dec.kind == KIND_LDAPR) continue;
            uint32_t w[MAX_STUB_WORDS];
            uint64_t stub_vaddr = new_seg_vaddr + cur;
            int nw = gen_stub(w, stub_vaddr, sites[i].vaddr + 4, &sites[i].dec, use_yield);
            if (nw < 0) {
                fprintf(stderr, "lse-aot: branch out of +-128 MiB range for site 0x%" PRIx64 " -> 0x%" PRIx64 "\n",
                        sites[i].vaddr, stub_vaddr);
                free(extra); free(sites); free(syms); free(buf); return 1;
            }
            if (nw == 0) {
                fprintf(stderr, "lse-aot: unsupported encoding 0x%08x at 0x%" PRIx64 "\n",
                        sites[i].insn, sites[i].vaddr);
                st.unsupported++;
                continue;
            }
            uint32_t br = 0;
            if (!encode_branch(sites[i].vaddr, stub_vaddr, &br)) {
                fprintf(stderr, "lse-aot: branch out of +-128 MiB range at 0x%" PRIx64 "\n", sites[i].vaddr);
                free(extra); free(sites); free(syms); free(buf); return 1;
            }
            for (int k = 0; k < nw; k++) wr32(extra + cur + (size_t)k * 4, w[k]);
            wr32(buf + sites[i].file_off, br);
            cur += align_up((uint64_t)nw * 4ULL, 4);
            stubbed++;
        }

        extra_len = (size_t)cur;
        Elf64_Phdr seg = {0};
        seg.p_type   = PT_LOAD;
        seg.p_flags  = PF_R | PF_X;
        seg.p_offset = new_seg_off;
        seg.p_vaddr  = new_seg_vaddr;
        seg.p_paddr  = new_seg_vaddr;
        seg.p_filesz = extra_len;
        seg.p_memsz  = extra_len;
        seg.p_align  = seg_align;

        if (reuse_note) {
            // Reusing the PT_NOTE slot keeps e_phoff and PT_PHDR untouched inside PT_LOAD[0].
            Elf64_Phdr *wph = (Elf64_Phdr *)(buf + eh->e_phoff);
            wph[note_idx] = seg;
        } else {
            Elf64_Phdr *new_ph = (Elf64_Phdr *)extra;
            memcpy(new_ph, old_ph, (size_t)eh->e_phnum * sizeof(Elf64_Phdr));
            for (uint16_t pi = 0; pi < eh->e_phnum; pi++) {
                if (new_ph[pi].p_type == PT_PHDR) {
                    new_ph[pi].p_offset = new_seg_off;
                    new_ph[pi].p_vaddr  = new_seg_vaddr;
                    new_ph[pi].p_paddr  = new_seg_vaddr;
                    new_ph[pi].p_filesz = phdrs_bytes;
                    new_ph[pi].p_memsz  = phdrs_bytes;
                }
            }
            new_ph[eh->e_phnum] = seg;
            Elf64_Ehdr *weh = (Elf64_Ehdr *)buf;
            weh->e_phoff = new_seg_off;
            weh->e_phnum = new_phnum;
        }
        extra_off = (size_t)new_seg_off;
        (void)stub_base_vaddr;
    }

    struct stat inst;
    mode_t mode = (stat(in_path, &inst) == 0) ? (inst.st_mode & 0777) : 0755;
    char tmp_path[1024];
    int tn = snprintf(tmp_path, sizeof tmp_path, "%s.lse-aot.%ld", out_path, (long)getpid());
    if (tn < 0 || (size_t)tn >= sizeof tmp_path) {
        free(extra); free(sites); free(syms); free(buf); return 1;
    }
    int fd = open(tmp_path, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (fd < 0) {
        fprintf(stderr, "lse-aot: create %s: %s\n", tmp_path, strerror(errno));
        free(extra); free(sites); free(syms); free(buf); return 1;
    }
    bool ok = write_all(fd, buf, len);
    if (ok && extra && extra_len > 0) {
        size_t pad = extra_off - len;
        uint8_t zeros[4096];
        memset(zeros, 0, sizeof zeros);
        while (ok && pad > 0) {
            size_t chunk = pad < sizeof zeros ? pad : sizeof zeros;
            ok = write_all(fd, zeros, chunk);
            pad -= chunk;
        }
        if (ok) ok = write_all(fd, extra, extra_len);
    }
    if (close(fd) != 0) ok = false;
    if (!ok || rename(tmp_path, out_path) != 0) {
        unlink(tmp_path);
        fprintf(stderr, "lse-aot: failed writing %s: %s\n", out_path, strerror(errno));
        free(extra); free(sites); free(syms); free(buf); return 1;
    }
    if (chmod(out_path, mode) != 0) {
        fprintf(stderr, "lse-aot: chmod %s: %s\n", out_path, strerror(errno));
    }

    printf("lse-aot: wrote %s (in_place=%zu stubbed=%zu unsupported=%zu yield=%d)\n",
           out_path, lowered_in_place, stubbed, st.unsupported, use_yield ? 1 : 0);
    free(extra);
    free(sites);
    free(syms);
    free(buf);
    return 0;
}
