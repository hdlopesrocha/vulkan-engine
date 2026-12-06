// RenderDoc trigger shim for the iteration-4 capture.
//
// The Vulkan loader loads RenderDoc's capture layer (librenderdoc.so) into the
// app with local visibility, so dlsym(RTLD_DEFAULT) cannot see
// RENDERDOC_GetAPI. This shim finds the loaded layer with dl_iterate_phdr and
// calls RENDERDOC_GetAPI at its exported offset (passed in RDT_GETAPI_OFFSET,
// computed by the run script with `nm -D`). Only the application process
// triggers, and only once.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <link.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "renderdoc_app.h"

static RENDERDOC_API_1_7_0* api = NULL;
static const char* g_done = NULL;
static uintptr_t g_base = 0;

static void note(const char* text) {
    if (!g_done) return;
    FILE* f = fopen(g_done, "a");
    if (!f) return;
    fprintf(f, "%s\n", text);
    fclose(f);
}

static int findCb(struct dl_phdr_info* info, size_t size, void* data) {
    (void)size;
    (void)data;
    if (info->dlpi_name && strstr(info->dlpi_name, "librenderdoc.so")) {
        g_base = (uintptr_t)info->dlpi_addr;
        return 1;
    }
    return 0;
}

static bool isAppProcess(void) {
    char path[4096];
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (n <= 0) return false;
    path[n] = '\0';
    const char* slash = strrchr(path, '/');
    return slash && strcmp(slash + 1, "app") == 0;
}

static void* watcher(void* unused) {
    (void)unused;
    g_done = getenv("RDT_DONE");
    const char* lockPath = getenv("RDT_LOCK");
    if (lockPath) {
        int fd = open(lockPath, O_CREAT | O_EXCL | O_WRONLY, 0644);
        if (fd < 0) return NULL; // another thread/process already triggers
        close(fd);
    }
    note("shim: watcher start (app process)");

    for (int i = 0; i < 600 && g_base == 0; ++i) {
        dl_iterate_phdr(findCb, NULL);
        if (!g_base) usleep(50000);
    }
    if (!g_base) {
        note("shim: librenderdoc base not found");
        return NULL;
    }
    char buf[128];
    snprintf(buf, sizeof(buf), "shim: base=%p", (void*)g_base);
    note(buf);

    const char* offEnv = getenv("RDT_GETAPI_OFFSET");
    if (!offEnv) {
        note("shim: no RDT_GETAPI_OFFSET");
        return NULL;
    }
    uintptr_t offset = (uintptr_t)strtoull(offEnv, NULL, 0);
    pRENDERDOC_GetAPI getAPI = (pRENDERDOC_GetAPI)(g_base + offset);
    int ok = getAPI(eRENDERDOC_API_Version_1_6_0, (void**)&api);
    note(ok == 1 && api ? "shim: API 1.6 ok" : "shim: API 1.6 failed");
    if (ok != 1 || !api) {
        ok = getAPI(eRENDERDOC_API_Version_1_5_0, (void**)&api);
        note(ok == 1 && api ? "shim: API 1.5 ok" : "shim: API 1.5 failed");
        if (ok != 1 || !api) return NULL;
    }
    const char* tmpl = getenv("RDT_TEMPLATE");
    api->SetCaptureFilePathTemplate(tmpl ? tmpl : "/tmp/opencode/prof/rdoc/capture");

    const char* delayEnv = getenv("RDT_DELAY");
    int delay = delayEnv ? atoi(delayEnv) : 45;
    const char* marker = getenv("RDT_MARKER");
    if (marker) {
        // Wait for the run script's readiness marker (scene content + first
        // raymarch revision), with a hard cap so a failed run cannot hang.
        const char* timeoutEnv = getenv("RDT_TIMEOUT");
        int timeout = timeoutEnv ? atoi(timeoutEnv) : 240;
        note("shim: waiting for marker");
        for (int i = 0; i < timeout * 10; ++i) {
            if (access(marker, F_OK) == 0) break;
            usleep(100000);
        }
    } else {
        for (int i = 0; i < delay * 10; ++i) usleep(100000);
    }
    usleep(700000);
    note("shim: triggering");
    api->TriggerCapture();
    for (int i = 0; i < 2400; ++i) {
        if (!api->IsFrameCapturing()) break;
        usleep(50000);
    }
    snprintf(buf, sizeof(buf), "shim: captures=%u", api->GetNumCaptures());
    note(buf);
    return NULL;
}

__attribute__((constructor)) static void init(void) {
    if (!isAppProcess()) return;
    pthread_t t;
    pthread_create(&t, NULL, watcher, NULL);
    pthread_detach(t);
}
