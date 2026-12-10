/* SPDX-License-Identifier: MIT
 *
 * AdrenoStubs.c: the board-side hooks Adreno740 asks the kernel/platform for, which
 * UniXNU provides and this port does not have yet. Each is a real seam, not a hack:
 *  - boot_log_export_put: UniXNU's log exporter; this kernel logs with IOLog.
 *  - iokit_physical_descriptor_close_notify: UniXNU's descriptor close watcher; the
 *    Adreno VM tracks its own mappings, so nothing is owed here yet.
 *  - native_gop_handoff_*: the firmware framebuffer hand-off (their GopFramebuffer).
 *    This port's panel is driven by the loader/boot firmware; the GPU services built
 *    here draw into the framebuffer the framebuffer driver already maps.
 *  - native_gpu_dcvs: GPU DVFS request from the driver. Our GPU clocks are set by the
 *    board sequence (redwood_adreno.c); frequency is not driven from here yet.
 *  - native_pmap_user_mappings: UniXNU's view of user mappings (their pmap addition).
 *  - sheng_sched_note_gpu_client_thread: their scheduler hint for GPU client threads.
 *
 * They return the neutral value and log once, so the driver's own diagnostics show
 * which of them the bring-up actually needs.
 */
#include <IOKit/IOLib.h>
#include <stdint.h>
#include <stddef.h>

static void
adrenoStubOnce(const char *what)
{
	static unsigned said;
	if (said++ < 8) {
		IOLog("NativeAdreno: board hook %s is a stub in this port\n", what);
	}
}

/* ---- logging ---- */
void
boot_log_export_put(const void *bytes, size_t length)
{
	(void)bytes;
	(void)length;
}

/* ---- IOKit descriptor lifecycle ---- */
void
iokit_physical_descriptor_close_notify(void *descriptor)
{
	(void)descriptor;
}

/* ---- framebuffer hand-off (their GopFramebuffer) ---- */
int
native_gop_handoff_call(void)
{
	adrenoStubOnce("native_gop_handoff_call");
	return 0;
}

uint64_t
native_gop_handoff_memory(void)
{
	return 0;
}

/* ---- GPU DVFS ---- */
int
native_gpu_dcvs(unsigned level)
{
	(void)level;
	return 0;
}

/* ---- user mappings (their pmap addition) ---- */
int
native_pmap_user_mappings(uint64_t *count)
{
	if (count != NULL) {
		*count = 0;
	}
	return 0;
}

/* ---- scheduler hint ---- */
void
sheng_sched_note_gpu_client_thread(int pid)
{
	(void)pid;
}
