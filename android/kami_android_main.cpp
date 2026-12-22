// SPDX-License-Identifier: GPL-3.0-only
// Android bootstrap for Kami-No-Shinden: runs kami_host_main as SDL_main on SDL's thread.
// Ports compile this file (or provide their own JNI bridge) with:
//   -DKAMI_JNI_SURFACE_FN=Java_org_nimbusrecomp_<game>_GameActivity_nativeSurfaceReady
//   -DKAMI_LOG_TAG="<game>"
#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifndef KAMI_JNI_SURFACE_FN
#define KAMI_JNI_SURFACE_FN Java_org_nimbusrecomp_kami_GameActivity_nativeSurfaceReady
#endif
#ifndef KAMI_LOG_TAG
#define KAMI_LOG_TAG "kami-gc"
#endif

int kami_host_main(int argc, char** argv);

namespace {
std::atomic<int> g_surface{0};
std::string g_renderer;

void surface_to_renderer(int ready) {
    if (g_renderer.empty()) return;
    void* lib = dlopen(g_renderer.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (!lib) return;
    if (auto fn = reinterpret_cast<void (*)(int)>(dlsym(lib, "sagas_gx_android_surface_ready"))) fn(ready);
    dlclose(lib);
}
} // namespace

extern "C" JNIEXPORT void JNICALL KAMI_JNI_SURFACE_FN(JNIEnv*, jclass, jboolean ready) {
    g_surface.store(ready ? 1 : 0);
    surface_to_renderer(ready ? 1 : 0);
}

extern "C" void kami_android_renderer_loaded(const char* path) {
    g_renderer = path ? path : "";
    surface_to_renderer(g_surface.load());
}

extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char** argv) {
    std::vector<char*> args(argv, argv + argc);
    if (args.size() >= 3 && !std::strcmp(args[1], "--log")) {
        if (std::freopen(args[2], "w", stderr)) std::setvbuf(stderr, nullptr, _IOLBF, 0);
        std::freopen(args[2], "a", stdout);
        args.erase(args.begin() + 1, args.begin() + 3);
    }
    for (size_t i = 1; i + 1 < args.size(); ++i) {
        if (!std::strcmp(args[i], "--eop")) g_renderer = args[i + 1];
        // An app starts in "/", where nothing can be written. The renderer's menu and the host keep the cheats in user/cheats.
        if (!std::strcmp(args[i], "--eop-dir") && chdir(args[i + 1]))
            __android_log_print(ANDROID_LOG_WARN, KAMI_LOG_TAG, "%s: %s", args[i + 1], std::strerror(errno));
    }
    __android_log_print(ANDROID_LOG_INFO, KAMI_LOG_TAG, "kami-gc starting (%zu arguments)", args.size());
    args.push_back(nullptr);
    const int rc = kami_host_main(int(args.size() - 1), args.data());
    std::fflush(stderr);
    __android_log_print(ANDROID_LOG_INFO, KAMI_LOG_TAG, "kami-gc stopped (%d)", rc);
    return rc;
}
