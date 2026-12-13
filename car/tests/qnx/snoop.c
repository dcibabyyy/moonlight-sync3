/* SPDX-License-Identifier: GPL-3.0-or-later
 * Only for the emulator: says in the system page that the caches are coherent
 * (QEMU has none), without which io-pkt refuses to start there. */
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>

int main(void)
{
    struct cacheattr_entry *c = SYSPAGE_ENTRY(cacheattr);
    unsigned n = _syspage_ptr->cacheattr.entry_size / sizeof(*c), i;
    off64_t phys = 0;
    size_t run = 0, off = (size_t)((char *)c - (char *)_syspage_ptr);
    char *page;

    if (ThreadCtl(_NTO_TCTL_IO, 0) == -1 ||
        mem_offset64(_syspage_ptr, NOFD, 1, &phys, &run) == -1) {
        perror("snoop");
        return 1;
    }
    page = mmap_device_memory(0, 8192, PROT_READ | PROT_WRITE, 0, (uint64_t)phys & ~0xfffULL);
    if (page == MAP_FAILED) {
        perror("snoop map");
        return 1;
    }
    c = (struct cacheattr_entry *)(page + (phys & 0xfff) + off);
    for (i = 0; i < n; i++)
        c[i].flags |= CACHE_FLAG_SNOOPED;
    printf("snoop: %u caches, flags %x\n", n, (unsigned)SYSPAGE_ENTRY(cacheattr)->flags);
    return 0;
}
