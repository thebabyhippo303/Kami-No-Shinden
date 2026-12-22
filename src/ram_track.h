// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Guest RAM write tracking for the renderer's GPU copy of guest RAM (NimbusRamTracker in Eye of Providence's gx_api.h).
//
// Every view the guest or the host writes guest RAM through is registered with one userfaultfd in write-protect mode.
// arm() marks pages unchanged and write-protects them in every view. The first write to an armed page stops the writer
// in the kernel; the tracking thread marks the page dirty, lifts its protection in every view (the writer goes on) and
// marks it dirty again, so the renderer never sees a page as unchanged once its protection is gone.
//
// Kernel-mode writes into an armed page would fail (UFFD_USER_MODE_ONLY): the host must write guest RAM from user mode,
// which it does (discs are held in memory and copied). Linux only; where the kernel refuses, tracking is simply off.

#include "cpu_abi.h"

#include <atomic>
#include <cstddef>
#include <memory>
#include <vector>

#if defined(__linux__)
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/userfaultfd.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#endif

namespace kami {

struct RamTrackerAbi {   // NimbusRamTracker
    void* user;
    int (*arm)(void* user, uint32_t page, uint32_t count);
    const volatile uint8_t* dirty;   // one byte per 4 KiB page: 0 = unchanged since armed
};

class RamTracker {
  public:
    static constexpr size_t kPage = 4096;

    RamTracker() = default;
    RamTracker(const RamTracker&) = delete;
    RamTracker& operator=(const RamTracker&) = delete;
    ~RamTracker() { stop(); }

    // `views`: every mapping of the same `size` bytes that is ever written through.
    bool start(const std::vector<uint8_t*>& views, size_t size) {
#if defined(__linux__) && defined(UFFDIO_WRITEPROTECT) && defined(UFFD_USER_MODE_ONLY)
        if (fd_ >= 0 || views.empty() || size == 0 || size % kPage) return false;
        const int fd = int(syscall(SYS_userfaultfd, O_CLOEXEC | O_NONBLOCK | UFFD_USER_MODE_ONLY));
        if (fd < 0) return false;
        uffdio_api api{};
        api.api = UFFD_API;
        api.features = UFFD_FEATURE_WP_HUGETLBFS_SHMEM;
#ifdef UFFD_FEATURE_WP_UNPOPULATED
        api.features |= UFFD_FEATURE_WP_UNPOPULATED;
#endif
        if (ioctl(fd, UFFDIO_API, &api)) { close(fd); return false; }
        for (uint8_t* v : views) {
            uffdio_register reg{};
            reg.range.start = reinterpret_cast<uintptr_t>(v);
            reg.range.len = size;
            reg.mode = UFFDIO_REGISTER_MODE_WP;
            if (ioctl(fd, UFFDIO_REGISTER, &reg)) { close(fd); return false; }   // closing drops the earlier ones
        }
        const int wake = eventfd(0, EFD_CLOEXEC);
        if (wake < 0) { close(fd); return false; }
        pages_ = uint32_t(size / kPage);
        dirty_ = std::make_unique<std::atomic<uint8_t>[]>(pages_);
        for (uint32_t p = 0; p < pages_; ++p) dirty_[p].store(2, std::memory_order_relaxed);
        views_ = views;
        size_ = size;
        fd_ = fd;
        wake_ = wake;
        dead_ = false;
        thread_ = std::thread([this] { run(); });
        return true;
#else
        (void)views; (void)size;
        return false;
#endif
    }

    void stop() {
#if defined(__linux__) && defined(UFFDIO_WRITEPROTECT) && defined(UFFD_USER_MODE_ONLY)
        if (fd_ < 0) return;
        const uint64_t one = 1;
        dead_.store(true, std::memory_order_release);
        if (write(wake_, &one, sizeof one) != ssize_t(sizeof one)) {}
        if (thread_.joinable()) thread_.join();
        close(fd_);
        close(wake_);
        fd_ = wake_ = -1;
#endif
    }

    bool on() const { return fd_ >= 0 && !dead_.load(std::memory_order_acquire); }
    uint64_t faults() const { return faults_.load(std::memory_order_relaxed); }
    uint64_t armed() const { return armed_.load(std::memory_order_relaxed); }
    bool dirty(uint32_t page) const { return dirty_[page].load() != 0; }

    // dirty[] is read as plain bytes by the renderer; an atomic<uint8_t> is one byte.
    RamTrackerAbi abi() {
        static_assert(sizeof(std::atomic<uint8_t>) == 1);
        return {this, [](void* u, uint32_t page, uint32_t count) { return static_cast<RamTracker*>(u)->arm(page, count); },
                reinterpret_cast<const volatile uint8_t*>(dirty_.get())};
    }

    int arm(uint32_t page, uint32_t count) {
#if defined(__linux__) && defined(UFFDIO_WRITEPROTECT) && defined(UFFD_USER_MODE_ONLY)
        if (!on() || uint64_t(page) + count > pages_) return -1;
        for (uint32_t p = page; p < page + count; ++p) dirty_[p].store(0);
        for (size_t v = 0; v < views_.size(); ++v)
            if (protect(v, page, count, true)) {
                for (uint32_t p = page; p < page + count; ++p) dirty_[p].store(2);
                return -1;
            }
        if (!on()) {   // stopped meanwhile: nobody would answer a fault
            release_all();
            return -1;
        }
        armed_.fetch_add(count, std::memory_order_relaxed);
        return 0;
#else
        (void)page; (void)count;
        return -1;
#endif
    }

  private:
#if defined(__linux__) && defined(UFFDIO_WRITEPROTECT) && defined(UFFD_USER_MODE_ONLY)
    int protect(size_t view, uint64_t page, uint64_t count, bool on) {
        uffdio_writeprotect w{};
        w.range.start = reinterpret_cast<uintptr_t>(views_[view]) + page * kPage;
        w.range.len = count * kPage;
        w.mode = on ? UFFDIO_WRITEPROTECT_MODE_WP : 0;
        int r;
        do r = ioctl(fd_, UFFDIO_WRITEPROTECT, &w); while (r && errno == EAGAIN);
        return r;
    }
    void release_all() {
        for (uint32_t p = 0; p < pages_; ++p) dirty_[p].store(2);
        for (size_t v = 0; v < views_.size(); ++v) protect(v, 0, pages_, false);
        for (uint32_t p = 0; p < pages_; ++p) dirty_[p].store(2);
    }
    void run() {
        pthread_setname_np(pthread_self(), "kami-ramtrack");
        uffd_msg m[32];
        pollfd pf[2] = {{fd_, POLLIN, 0}, {wake_, POLLIN, 0}};
        while (!dead_.load(std::memory_order_acquire)) {
            if (poll(pf, 2, -1) < 0) {
                if (errno == EINTR) continue;
                break;
            }
            if (pf[1].revents) break;
            const ssize_t got = read(fd_, m, sizeof m);
            if (got < 0) {
                if (errno == EINTR || errno == EAGAIN) continue;
                std::fprintf(stderr, "kami-gc: guest RAM write tracking stopped (%s): the renderer copies from now on\n",
                             std::strerror(errno));
                break;
            }
            for (size_t k = 0; k < size_t(got) / sizeof m[0]; ++k) {
                if (m[k].event != UFFD_EVENT_PAGEFAULT) continue;
                const uint64_t a = m[k].arg.pagefault.address;
                for (size_t v = 0; v < views_.size(); ++v) {
                    const uint64_t off = a - reinterpret_cast<uintptr_t>(views_[v]);
                    if (off >= size_) continue;
                    const uint32_t p = uint32_t(off / kPage);
                    dirty_[p].store(1);             // dirty before the writer goes on
                    protect(v, p, 1, false);        // the faulting view first: wakes the writer
                    for (size_t o = 0; o < views_.size(); ++o)
                        if (o != v) protect(o, p, 1, false);
                    dirty_[p].store(2);             // an arm racing this one sees the page written
                    faults_.fetch_add(1, std::memory_order_relaxed);
                    break;
                }
            }
        }
        dead_.store(true, std::memory_order_release);
        release_all();
    }
    std::thread thread_;
#endif
    int fd_ = -1, wake_ = -1;
    uint32_t pages_ = 0;
    size_t size_ = 0;
    std::vector<uint8_t*> views_;
    std::unique_ptr<std::atomic<uint8_t>[]> dirty_;
    std::atomic<bool> dead_{false};
    std::atomic<uint64_t> faults_{0}, armed_{0};
};

} // namespace kami
