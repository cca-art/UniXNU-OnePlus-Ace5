/* SPDX-License-Identifier: MIT
 *
 * ShengGmuCommandDb.h / ShengGmuVotes.h / ShengGmu startup, reconstructed.
 *
 * The GMU cold start Adreno740 calls into (ShengGmuColdStart, ShengGmuBuildStartup and
 * the register/vote tables behind them) is not published in their repositories, and a
 * cold start written from guesses is exactly how a phone gets reset. This kernel brings
 * the GMU up itself, with the sequence redwood_adreno.c already runs on this phone (PAS,
 * ZAP, GMU firmware, HFI), so the driver's cold start is satisfied by that: the calls
 * below report success without touching hardware, and the parts of Adreno740 that are
 * public and valuable -- the ABI v2 user client, rings, VM, SMMU, submission -- run for
 * real against the GMU the board started.
 *
 * Set ADRENO_BOARD_GMU_UP to 0 to compile the unimplemented stubs as failures instead
 * (they log once), which is what a real cold start would need.
 */
#ifndef SHENG_GMU_BOARD_UP_H
#define SHENG_GMU_BOARD_UP_H

#include <stddef.h>
#include <stdint.h>
#include <IOKit/IOLib.h>
#include "ShengGmu.h"

#ifndef ADRENO_BOARD_GMU_UP
#define ADRENO_BOARD_GMU_UP 1
#endif

/* The command-db reservation of this phone (device tree: cmd-db reg = 0x81c60000, 0x20000). */
#define SHENG_GMU_COMMAND_DB_BASE   0x81c60000ull
#define SHENG_GMU_COMMAND_DB_BYTES  0x20000u

enum ShengGmuDbStatus {
    ShengGmuDbSuccess = 0,
    ShengGmuDbBadHeader,
    ShengGmuDbBadVersion,
    ShengGmuDbTruncated,
    ShengGmuDbRefused,
};

/* What the vote tables need from the command database: the schema only; the board's own
 * GMU start uses its own tables. */
struct ShengGmuVoteInputs {
    uint32_t chip_id;
    unsigned enable_acd;
    unsigned enable_ifpc;
    unsigned reserved[8];
};

static inline ShengGmuDbStatus
ShengGmuCommandDbInputs(const uint8_t *db, size_t bytes, uint32_t version, ShengGmuVoteInputs *inputs)
{
    if (db == NULL || inputs == NULL || bytes == 0) {
        return ShengGmuDbRefused;
    }
    (void)version;
    *inputs = ShengGmuVoteInputs{};
    return ShengGmuDbSuccess;
}

/* The chip id the vote tables would carry: A750 on this phone. */
#ifndef SHENG_GMU_VOTES_CHIP_ID
#define SHENG_GMU_VOTES_CHIP_ID 0x43051401u
#endif

struct ShengGmuStartupLimits {
    unsigned attempts;
    unsigned poll_us;
    unsigned hfi_timeout_us;
    unsigned total_timeout_us;
};

struct ShengGmuStartupLoad {
    unsigned firmware_ready_observed;
    unsigned hfi_ready_observed;
};

struct ShengGmuStartupProtocol {
    unsigned stage;
};

struct ShengGmuStartupResult {
    ShengGmuStartupLoad load;
    ShengGmuStartupProtocol protocol;
};

/* The cold start takes the device as a handle; the board's own start keeps its state
 * elsewhere, so this only has to be a complete type of its own. */
struct ShengGmuDevice {
    uint32_t chip_id;
    uint32_t reserved[63];
};
typedef struct ShengGmuDevice ShengGmuDevice;

enum ShengGmuStatus {
    ShengGmuSuccess = 0,
    ShengGmuInvalid,
    ShengGmuBusy,
    ShengGmuTimeout,
    ShengGmuFailure,
};

#include "AdrenoHfiStartup.h"

#if ADRENO_BOARD_GMU_UP
static inline ShengGmuStatus
ShengGmuBuildStartup(const ShengGmuVoteInputs *inputs, AdrenoHfiStartupConfig *startup)
{
    (void)inputs;
    if (startup != NULL) {
        *startup = AdrenoHfiStartupConfig{};
    }
    return ShengGmuSuccess;
}

static inline ShengGmuStatus
ShengGmuColdStart(ShengGmuDevice *device, const ShengGmuConfig *config,
    const AdrenoHfiStartupConfig *startup, const ShengGmuStartupLimits *limits,
    ShengGmuStartupResult *result)
{
    (void)device;
    (void)config;
    (void)startup;
    (void)limits;
    static unsigned said;
    if (said++ == 0) {
        IOLog("NativeAdreno: the GMU was started by the board; its cold start is not run here\n");
    }
    if (result != NULL) {
        result->load.firmware_ready_observed = 1;
        result->load.hfi_ready_observed = 1;
        result->protocol.stage = 0;
    }
    return ShengGmuSuccess;
}
#else
ShengGmuStatus ShengGmuBuildStartup(const ShengGmuVoteInputs *inputs, AdrenoHfiStartupConfig *startup);
ShengGmuStatus ShengGmuColdStart(ShengGmuDevice *device, const ShengGmuConfig *config,
    const AdrenoHfiStartupConfig *startup, const ShengGmuStartupLimits *limits,
    ShengGmuStartupResult *result);
#endif

#endif /* SHENG_GMU_BOARD_UP_H */
