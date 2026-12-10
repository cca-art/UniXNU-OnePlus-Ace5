/* SPDX-License-Identifier: MIT
 *
 * ShengGmu.h, reconstructed: the GMU interface Adreno740 was written against is not
 * published in their repository, so this file carries exactly the types its sources
 * use. Field order and names come from the way they are filled in
 * (NativeAdrenoGmuPlatform::bind/services, NativeAdrenoAssembleGmuConfig) and from
 * the five windows the cold start takes: GMU core, RSCC, PDC, the GPU register
 * window and CX misc.
 */
#ifndef SHENG_GMU_H
#define SHENG_GMU_H

#include <stddef.h>
#include <stdint.h>

enum {
    ShengGmuCore = 0,
    ShengGmuRscc,
    ShengGmuPdc,
    ShengGmuGpu,
    ShengGmuCxMisc,
    ShengGmuWindows
};

struct ShengGmuIo {
    void *cookie;
    size_t bytes[ShengGmuWindows];
    int (*read32)(void *cookie, unsigned window, size_t at, uint32_t *value);
    int (*write32)(void *cookie, unsigned window, size_t at, uint32_t value);
    int (*barrier)(void *cookie);
};

struct ShengGmuServices {
    void *cookie;
    int (*sha256)(void *cookie, const void *bytes, size_t length, uint8_t digest[32]);
    int (*now_us)(void *cookie, uint64_t *microseconds);
    int (*wait_us)(void *cookie, unsigned microseconds);
};

struct ShengGmuMemory {
    volatile uint32_t *cpu;
    size_t bytes;
    uint64_t iova;
};

struct ShengGmuConfig {
    ShengGmuMemory icache;
    ShengGmuMemory dummy;
    ShengGmuMemory debug;
    ShengGmuMemory log;
    ShengGmuMemory hfi;
    uint32_t chip_id;
    const void *firmware;
    size_t firmware_bytes;
    unsigned poll_budget;
};

#endif /* SHENG_GMU_H */
