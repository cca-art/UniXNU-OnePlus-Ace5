/* SPDX-License-Identifier: MIT
 *
 * AdrenoCompat.h: the few XNU interfaces Adreno740 expects that this kernel does not
 * carry, defined the way the driver uses them.
 *
 * task_get_gpu_role(): Apple's per-task GPU role, used here only to choose between a
 * foreground and a background submission priority. This kernel implements no
 * PRIO_DARWIN_GPU tracking, so every task reports the default role.
 */
#ifndef ADRENO_COMPAT_H
#define ADRENO_COMPAT_H

#include <kern/task.h>

#ifndef PRIO_DARWIN_GPU_DEFAULT
#define PRIO_DARWIN_GPU_DEFAULT     0x0
#endif
#ifndef PRIO_DARWIN_GPU_ALLOW
#define PRIO_DARWIN_GPU_ALLOW       0x1
#endif
#ifndef PRIO_DARWIN_GPU_DENY
#define PRIO_DARWIN_GPU_DENY        0x2
#endif
#ifndef PRIO_DARWIN_GPU_BACKGROUND
#define PRIO_DARWIN_GPU_BACKGROUND  0x3
#endif
#ifndef PRIO_DARWIN_GPU_UTILITY
#define PRIO_DARWIN_GPU_UTILITY     0x4
#endif

static inline int
task_get_gpu_role(task_t task)
{
    (void)task;
    return PRIO_DARWIN_GPU_DEFAULT;
}

#endif /* ADRENO_COMPAT_H */
