/*
 * AdrenoGiulia.cpp: the giulia (OnePlus Ace 5, SM8650) nodes Adreno740's services are
 * started on.
 *
 * UniXNU matches those services against an IOPlatformDevice built from a device tree;
 * this kernel has no IOPlatformDevice and no kext loading, so the same nodes are built
 * here directly: an IOService carrying the properties the driver reads (compatible,
 * reg, #address-cells, #size-cells, iommus) and one IODeviceMemory child per register
 * window, which is what getDeviceMemoryWithIndex() returns.
 *
 * Addresses are the phone's own, from its device tree:
 *   GPU   qcom,adreno-gpu-gen7-9-1: 0x3d00000/0x40000 (GPU), 0x3d61000/0x3000 (cx_dbgc),
 *         0x3d50000/0x10000 (rscc), 0x3d9e000/0x2000 (cx_misc), qdss windows after that
 *   GMU   qcom,gmu@3d69000:         0x3d68000/0x37000, 0xb280000/0x10000, 0x3d40000/0x10000
 *   SMMU  kgsl-smmu@3da0000:        0x3da0000/0x40000, 0x3de6000/0x40, #iommu-cells = 2
 *
 * The order matters: the GPU service looks the GMU and SMMU services up by name, so they
 * are started (and registered) first. Nothing here powers anything: the board's own GPU
 * sequence (redwood_adreno.c) has already brought the GPU and its GMU up; boot-arg
 * adreno_v2=1 asks for these services, 0 (the default) leaves the kernel as it was.
 */
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSArray.h>
#include <libkern/c++/OSNumber.h>
#include <pexpert/pexpert.h>
#include <sys/vnode.h>
#include <sys/vnode_internal.h>
#include <sys/uio_internal.h>
#include <sys/fcntl.h>
#include <sys/namei.h>
#include <sys/kauth.h>
#include <sys/mount.h>
#include <libkern/c++/OSBoolean.h>
#include <kern/thread.h>

#include "NativeAdrenoGmuService.h"
#include "NativeAdrenoSmmuService.h"
#include "NativeAdrenoBoard.h"

struct giuliaWindow {
    uint64_t base;
    uint64_t bytes;
};

/* ---- properties, in the shape the driver's parser expects (big-endian 32-bit cells) ---- */
static OSData *
bigEndianProperty(const uint32_t *cells, unsigned count)
{
    OSData *data = OSData::withCapacity(count * sizeof(uint32_t));
    if (data == NULL) {
        return NULL;
    }
    for (unsigned i = 0; i < count; i++) {
        uint32_t big = OSSwapHostToBigInt32(cells[i]);
        data->appendBytes(&big, sizeof(big));
    }
    return data;
}

static bool
setRegWindows(IOService *node, const struct giuliaWindow *windows, unsigned count)
{
    uint32_t cells[4 * 8];
    if (count == 0 || count > 8) {
        return false;
    }
    for (unsigned i = 0; i < count; i++) {
        cells[i * 4 + 0] = (uint32_t)(windows[i].base >> 32);
        cells[i * 4 + 1] = (uint32_t)windows[i].base;
        cells[i * 4 + 2] = (uint32_t)(windows[i].bytes >> 32);
        cells[i * 4 + 3] = (uint32_t)windows[i].bytes;
    }
    OSData *reg = bigEndianProperty(cells, count * 4);
    if (reg == NULL) {
        return false;
    }
    node->setProperty("reg", reg);
    reg->release();
    /* #address-cells/#size-cells are read back with a host-order uint32 load
     * (NativeAdrenoGmuService::start), not a big-endian one like reg's cells. */
    uint32_t two = 2;
    OSData *cellsProperty = OSData::withBytes(&two, sizeof(two));
    if (cellsProperty != NULL) {
        node->setProperty("#address-cells", cellsProperty);
        node->setProperty("#size-cells", cellsProperty);
        cellsProperty->release();
    }
    return true;
}

static void
setCompatible(IOService *node, const char *compatible)
{
    OSData *data = OSData::withBytes(compatible, (unsigned)strlen(compatible) + 1);
    if (data != NULL) {
        node->setProperty("compatible", data);
        data->release();
    }
}

/*
 * The windows as the IOService property getDeviceMemoryWithIndex() reads: an OSArray
 * of IODeviceMemory under "IODeviceMemory" (see IOService::getDeviceMemoryWithIndex).
 */
static bool
attachWindows(IOService *node, const struct giuliaWindow *windows, unsigned count)
{
    OSArray *array = OSArray::withCapacity(count);
    if (array == NULL) {
        return false;
    }
    for (unsigned i = 0; i < count; i++) {
        IODeviceMemory *memory = IODeviceMemory::withRange((IOPhysicalAddress)windows[i].base,
            (IOByteCount)windows[i].bytes);
        if (memory == NULL) {
            IOLog("AdrenoGiulia: window %u of %s did not allocate\n", i, node->getName());
            array->release();
            return false;
        }
        array->setObject(i, memory);
        memory->release();
    }
    node->setDeviceMemory(array);
    array->release();
    return true;
}

static IOService *
makeNode(const char *name, const char *compatible, const struct giuliaWindow *windows, unsigned count)
{
    IOService *node = new IOService;
    if (node == NULL || !node->init()) {
        if (node != NULL) {
            node->release();
        }
        return NULL;
    }
    node->setName(name);
    setCompatible(node, compatible);
    if (!setRegWindows(node, windows, count) || !attachWindows(node, windows, count)) {
        node->release();
        return NULL;
    }
    /* registerService() only publishes entries whose parent chain reaches the
     * registry root; a bare node would be "not registry member" and every
     * service attached to it would be invisible to serviceMatching(). */
    IOService *root = IOService::getServiceRoot();
    if (root == NULL || !node->attach(root)) {
        IOLog("AdrenoGiulia: %s has no registry root\n", name);
        node->release();
        return NULL;
    }
    node->registerService();
    return node;
}

static const struct giuliaWindow gmuWindows[] = {
    { 0x3d68000ull, 0x37000ull },
    { 0xb280000ull, 0x10000ull },
    { 0x3d40000ull, 0x10000ull },
};

static const struct giuliaWindow smmuWindows[] = {
    { 0x3da0000ull, 0x40000ull },
    { 0x3de6000ull, 0x40ull },
};

static const struct giuliaWindow gpuWindows[] = {
    { 0x3d00000ull, 0x40000ull },       /* the GPU registers */
    { 0x3d61000ull, 0x3000ull },        /* cx_dbgc: the second window the driver needs */
    { 0x3d50000ull, 0x10000ull },
    { 0x3d9e000ull, 0x2000ull },
};


/* ---------------------------------------------------------------------------
 * Root-volume probe. WSL, the Android kernel and Windows all lack HFS+, so the
 * only place this image can be edited is here, where it is mounted read/write.
 * The probe reports the state that decides whether Setup or SpringBoard runs;
 * with boot argument seed_display_prefs=1 it also writes the watchdog
 * preferences documented by the upstream branch.
 * ------------------------------------------------------------------------- */
static bool
giuliaPathExists(const char *path)
{
    struct vnode *vp = NULL;
    vfs_context_t ctx = vfs_context_create(NULL);
    int error = vnode_lookup(path, 0, &vp, ctx);
    if (vp != NULL) {
        vnode_put(vp);
    }
    vfs_context_rele(ctx);
    return error == 0;
}

static int
giuliaWriteFile(const char *path, const char *bytes, size_t length, int uid, int mode)
{
    struct vnode *vp = NULL;
    vfs_context_t ctx = vfs_context_create(NULL);
    int error = vnode_open(path, FWRITE | O_CREAT | O_TRUNC, mode, 0, &vp, ctx);
    if (error == 0) {
        uio_t uio = uio_create(1, 0, UIO_SYSSPACE, UIO_WRITE);
        if (uio == NULL) {
            error = ENOMEM;
        } else {
            uio_addiov(uio, (uintptr_t)bytes, length);
            error = VNOP_WRITE(vp, uio, 0, ctx);
            uio_free(uio);
        }
        struct vnode_attr va;
        VATTR_INIT(&va);
        VATTR_WANTED(&va, va_uid);
        VATTR_WANTED(&va, va_gid);
        VATTR_WANTED(&va, va_mode);
        va.va_uid = uid;
        va.va_gid = uid;
        va.va_mode = (mode_t)mode;
        (void)VNOP_SETATTR(vp, &va, ctx);
        (void)VNOP_FSYNC(vp, MNT_WAIT, ctx);
        vnode_close(vp, FWRITE, ctx);
    }
    vfs_context_rele(ctx);
    return error;
}

static const char gSpringBoardPrefs[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
    "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
    "<plist version=\"1.0\">\n"
    "<dict>\n"
    "\t<key>BKNoWatchdogs</key>\n"
    "\t<true/>\n"
    "\t<key>FBLaunchWatchdogExceptions</key>\n"
    "\t<dict>\n"
    "\t\t<key>com.apple.purplebuddy</key>\n"
    "\t\t<integer>100</integer>\n"
    "\t</dict>\n"
    "</dict>\n"
    "</plist>\n";

static const char gSpringBoardPrefsPath[] =
    "/private/var/mobile/Library/Preferences/com.apple.springboard.plist";

static void
giuliaSeedDisplayPrefs(void *, wait_result_t)
{
    unsigned seed = 0;
    (void)PE_parse_boot_argn("seed_display_prefs", &seed, sizeof(seed));
    /* Wait for the root mount; before that every lookup fails. */
    for (unsigned attempt = 0; attempt < 90; attempt++) {
        if (giuliaPathExists("/System/Library/CoreServices/SystemVersion.plist")) {
            break;
        }
        IOSleep(2000);
    }
    bool setupDone = giuliaPathExists("/private/var/db/.AppleSetupDone");
    bool migrated = giuliaPathExists("/private/var/datamigrator/migrate");
    bool prefs = giuliaPathExists(gSpringBoardPrefsPath);
    bool buddy = giuliaPathExists("/private/var/mobile/Library/Preferences/com.apple.purplebuddy.plist");
    IOLog("AdrenoGiulia: root: setup_done=%d migrated=%d springboard_prefs=%d buddy_prefs=%d seed=%u\n",
        setupDone ? 1 : 0, migrated ? 1 : 0, prefs ? 1 : 0, buddy ? 1 : 0, seed);
    if (seed != 0 && !prefs) {
        int error = giuliaWriteFile(gSpringBoardPrefsPath, gSpringBoardPrefs,
            sizeof(gSpringBoardPrefs) - 1, 501, 0600);
        IOLog("AdrenoGiulia: root: wrote springboard prefs -> %d\n", error);
    }
    thread_terminate(current_thread());
}

static void
giuliaStartDisplayProbe(void)
{
    thread_t thread;
    if (kernel_thread_start(giuliaSeedDisplayPrefs, NULL, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
}

/* backboardd's first display query is IOPropertyMatch {backlight-control: true}.
 * AppleCLCD never published it, so backboardd skipped the display path and
 * SpringBoard's display monitor found no CADisplay. Retry until the panel
 * service exists (it starts around the same time as this hook). */
static void
giuliaBacklightHint(void *, wait_result_t)
{
    for (unsigned attempt = 0; attempt < 120; attempt++) {
        OSDictionary *matching = IOService::serviceMatching("IOMobileFramebuffer");
        IOService *panel = matching ? IOService::copyMatchingService(matching) : NULL;
        if (matching != NULL) {
            matching->release();
        }
        if (panel != NULL) {
            bool ok = panel->setProperty("backlight-control", kOSBooleanTrue);
            IOLog("AdrenoGiulia: display: backlight-control=%d on %s\n", ok ? 1 : 0, panel->getName());
            panel->release();
            break;
        }
        IOSleep(500);
    }
    thread_terminate(current_thread());
}

static void
giuliaStartBacklightHint(void)
{
    thread_t thread;
    if (kernel_thread_start(giuliaBacklightHint, NULL, &thread) == KERN_SUCCESS) {
        thread_deallocate(thread);
    }
}
static IOService *
startGmuService(void)
{
    IOService *node = makeNode("adreno-gmu", "qcom,gen7-gmu", gmuWindows,
        sizeof(gmuWindows) / sizeof(gmuWindows[0]));
    if (node == NULL) {
        return NULL;
    }
    NativeAdrenoGmuService *service = new NativeAdrenoGmuService;
    if (service == NULL || !service->init()) {
        if (service != NULL) {
            service->release();
        }
        node->release();
        return NULL;
    }
    /* getDeviceMemoryWithIndex() reads "IODeviceMemory" from the object it is called on,
     * which is the service, not its provider: give it the same array. */
    service->setDeviceMemory(node->getDeviceMemory());
    if (!service->attach(node) || !service->start(node)) {
        IOLog("AdrenoGiulia: the GMU service did not start\n");
        service->release();
        node->release();
        return NULL;
    }
    IOLog("AdrenoGiulia: GMU service started\n");
    return service;
}

extern "C" IOService * native_adreno_create_gpu_service(void);
extern "C" void native_adreno_set_peer_services(IOService *gmu, IOService *smmu);
static IOService *gGpuService;   /* kept: the service outlives this call */

static bool
startGpuService(void)
{
    IOService *node = makeNode("adreno-gpu", "qcom,adreno-gpu-gen7-9-1",
        gpuWindows, sizeof(gpuWindows) / sizeof(gpuWindows[0]));
    if (node == NULL) {
        return false;
    }
    /* iommus = <&smmu 5 0>: one phandle and the two specifier cells of #iommu-cells. */
    uint32_t iommus[3] = { 0xff, 0x05, 0x00 };
    OSData *data = bigEndianProperty(iommus, 3);
    if (data != NULL) {
        node->setProperty("iommus", data);
        data->release();
    }
    IOLog("AdrenoGiulia: creating the GPU service\n");
    IOService *service = gGpuService = native_adreno_create_gpu_service();
    if (service == NULL) {
        IOLog("AdrenoGiulia: the GPU service was not made\n");
        node->release();
        return false;
    }
    IOLog("AdrenoGiulia: GPU service made, starting it\n");
    /* The driver reads the windows from the object it is called on, which is the service. */
    service->setDeviceMemory(node->getDeviceMemory());
    IOLog("AdrenoGiulia: GPU service windows set, attaching\n");
    if (!service->attach(node) || !service->start(node)) {
        IOLog("AdrenoGiulia: the GPU service did not start\n");
        service->release();
        node->release();
        return false;
    }
    IOLog("AdrenoGiulia: GPU service started\n");
    return true;
}

static IOService *
startSmmuService(void)
{
    IOService *node = makeNode("adreno-smmu", "qcom,qsmmu-v500",
        smmuWindows, sizeof(smmuWindows) / sizeof(smmuWindows[0]));
    if (node == NULL) {
        return NULL;
    }
    /* NativeAdrenoSmmuService reads this as OSData bytes and republishes it as
     * an OSNumber, so hand it the raw cells rather than an OSNumber. */
    uint32_t cellsValue = 2;
    OSData *cells = OSData::withBytes(&cellsValue, sizeof(cellsValue));
    if (cells != NULL) {
        node->setProperty("#iommu-cells", cells);
        cells->release();
    }
    NativeAdrenoSmmuService *service = new NativeAdrenoSmmuService;
    if (service == NULL || !service->init()) {
        if (service != NULL) {
            service->release();
        }
        node->release();
        return NULL;
    }
    service->setDeviceMemory(node->getDeviceMemory());
    if (!service->attach(node) || !service->start(node)) {
        IOLog("AdrenoGiulia: the SMMU service did not start\n");
        service->release();
        node->release();
        return NULL;
    }
    IOLog("AdrenoGiulia: SMMU service started\n");
    return service;
}

/*
 * The GPU service itself is not started here yet: NativeAdrenoGpuService is defined
 * inside NativeAdrenoService.cpp, not in a header, so the next step is a factory in
 * that file (or a header for the class) once the GMU and SMMU services are known to
 * come up on this phone.
 */

static unsigned gGmuState = 0xffffffffu;
static unsigned gGpuState = 0xffffffffu;
static unsigned gSmmuState = 0xffffffffu;

/* The kernel log is a ring: what is said while the kernel starts is gone by the time a
 * run of a minute is read back (the capture begins around 150 s). Say it again later. */
static void
giuliaAdrenoLateLog(void *, wait_result_t)
{
    /* The ring keeps about fifty seconds of log, so say the state every half minute:
     * whichever run is read back, one of these is in the window. */
    for (unsigned said = 0;; said++) {
        IOSleep(30 * 1000);
        IOLog("AdrenoGiulia: report %u: GMU %s, SMMU %s, GPU %s\n", said,
            gGmuState == 1 ? "up" : gGmuState == 0 ? "down" : "not asked",
            gSmmuState == 1 ? "up" : gSmmuState == 0 ? "down" : "not asked",
            gGpuState == 1 ? "up" : gGpuState == 0 ? "down" : "not asked");
        {
            /* Where the display stack stands: who publishes the framebuffer service
             * CoreAnimation asks for, and what the boot console left us. */
            OSDictionary *m = IOService::serviceMatching("IOMobileFramebuffer");
            IOService *f = m ? IOService::copyMatchingService(m) : NULL;
            if (m) m->release();
            OSDictionary *m2 = IOService::serviceMatching("AppleCLCD");
            IOService *c = m2 ? IOService::copyMatchingService(m2) : NULL;
            if (m2) m2->release();
            PE_Video console = {};
            bool haveConsole = PE_current_console(&console) == 0;
            IOLog("AdrenoGiulia: display: IOMobileFramebuffer=%s AppleCLCD=%s console=%d %ux%u\n",
                f ? f->getName() : "none", c ? c->getName() : "none",
                haveConsole ? 1 : 0, haveConsole ? (unsigned)console.v_width : 0,
                haveConsole ? (unsigned)console.v_height : 0);
            if (f) f->release();
            if (c) c->release();
        }
        if (said == 0) {
            /* What the driver's own parser makes of the windows we hand it. */
            struct NativeAdrenoWindow parsed[8] = {};
            size_t count = 0;
            uint32_t cells[4 * 3] = {
                0, (uint32_t)gmuWindows[0].base, 0, (uint32_t)gmuWindows[0].bytes,
                0, (uint32_t)gmuWindows[1].base, 0, (uint32_t)gmuWindows[1].bytes,
                0, (uint32_t)gmuWindows[2].base, 0, (uint32_t)gmuWindows[2].bytes,
            };
            uint8_t bytes[sizeof(cells)];
            for (unsigned i = 0; i < sizeof(cells) / sizeof(cells[0]); i++) {
                bytes[i * 4 + 0] = (uint8_t)(cells[i] >> 24);
                bytes[i * 4 + 1] = (uint8_t)(cells[i] >> 16);
                bytes[i * 4 + 2] = (uint8_t)(cells[i] >> 8);
                bytes[i * 4 + 3] = (uint8_t)cells[i];
            }
            IOReturn result = NativeAdrenoBoard::parseReg(bytes, sizeof(bytes), 2, 2,
                parsed, 8, &count);
            IOLog("AdrenoGiulia: parse check: 0x%x, %u windows, first %#llx/%#llx\n",
                result, (unsigned)count, (unsigned long long)parsed[0].base,
                (unsigned long long)parsed[0].bytes);
        }
    }
    thread_terminate(current_thread());
}

extern "C" int
giulia_adreno_services_start(void)
{
    unsigned on = 0;
    if (!PE_parse_boot_argn("adreno_v2", &on, sizeof(on)) || on == 0) {
        gGmuState = gSmmuState = 0xffffffffu;
        return 0;
    }
    IOLog("AdrenoGiulia: adreno_v2=1: starting the ABI v2 services\n");
    IOService *gmu = startGmuService();
    IOService *smmu = startSmmuService();
    gGmuState = gmu != NULL ? 1u : 0u;
    gSmmuState = smmu != NULL ? 1u : 0u;
    if (gmu != NULL && smmu != NULL) {
        /* A hand-built service is not matched by serviceMatching() on this kernel. */
        native_adreno_set_peer_services(gmu, smmu);
        gGpuState = startGpuService() ? 1u : 0u;
    } else {
        gGpuState = 0;
    }
    IOLog("AdrenoGiulia: GMU %s, SMMU %s\n", gGmuState ? "up" : "down", gSmmuState ? "up" : "down");
    {
        thread_t thread;
        if (kernel_thread_start(giuliaAdrenoLateLog, NULL, &thread) == KERN_SUCCESS) {
            thread_deallocate(thread);
        }
    }
    giuliaStartDisplayProbe();
    giuliaStartBacklightHint();
    return gGpuState ? 1 : 0;
}

/* ---------------------------------------------------------------------------
 * The IOKit service the personality table starts (iokit/KernelConfigTables.cpp).
 * This kernel has neither IOPlatformDevice nor kext loading, so the board nodes
 * are built by hand in this file and the services are started from here.
 * ------------------------------------------------------------------------- */
class AdrenoGiulia : public IOService {
    OSDeclareDefaultStructors(AdrenoGiulia)
public:
    bool start(IOService *provider) APPLE_KEXT_OVERRIDE;
};

OSDefineMetaClassAndStructors(AdrenoGiulia, IOService)

bool
AdrenoGiulia::start(IOService *provider)
{
    if (!IOService::start(provider)) {
        return false;
    }
    int started = giulia_adreno_services_start();
    IOLog("AdrenoGiulia: service start=%d (adreno_v2 boot argument selects the ABI v2 stack)\n", started);
    registerService();
    return true;
}
