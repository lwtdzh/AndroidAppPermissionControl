#include <jni.h>
#include <dlfcn.h>
#include <link.h>
#include <android/log.h>
#include <cstring>
#include <cstdio>
#include <cinttypes>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/prctl.h>
#include <array>
#include <vector>
#include <string>
#include <mutex>
#include "loaded-symbol.h"
#include "entry-hook.h"
#include "device-raw-io.h"
#include "elf-code-view.h"
#include "process-code-view.h"

extern "C" {
__attribute__((visibility("hidden"))) long (*compat_original_syscall)(long, ...) = nullptr;
__attribute__((visibility("hidden"))) long compat_syscall_dispatch(long, ...);
}

namespace {
using Hook = int (*)(void *, void *, void **);
Hook originalHook = nullptr;
shield_entry::Detour adapter;
thread_local bool preparing = false;
shield_code::Views frameworkViews;
shield_code::Views ownViews;
struct Range { uintptr_t begin, end; };
std::vector<Range> vectorCode;
using JavaHook = jobject (*)(JNIEnv *, jobject, jobject, jobject);
JavaHook originalJavaHook = nullptr;
shield_entry::Detour javaAdapter;
std::recursive_mutex javaHookMutex;
struct JavaPage { uintptr_t begin, end; int protection; };
std::vector<JavaPage> javaPages;
int describeJavaTrampolines() {
    int fd = device_io::open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    std::string pending;
    char chunk[4096];
    int named = 0;
    for (;;) {
        ssize_t got = device_io::call(__NR_read, fd, reinterpret_cast<long>(chunk), sizeof(chunk));
        if (got <= 0) break;
        pending.append(chunk, static_cast<size_t>(got));
        size_t newline;
        while ((newline = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, newline);
            pending.erase(0, newline + 1);
            uintptr_t begin, end, offset;
            unsigned long inode;
            char permissions[8], path[1024];
            int fields = sscanf(line.c_str(), "%" SCNxPTR "-%" SCNxPTR " %7s %" SCNxPTR
                " %*s %lu %1023[^\n]", &begin, &end, permissions, &offset, &inode, path);
            bool alreadyNamed = fields == 6 && !strcmp(path, "[anon:LSPlant@java-trampolines]");
            if ((fields != 5 && !alreadyNamed) || inode || offset
                || (strcmp(permissions, "rwxp") && strcmp(permissions, "r-xp"))
                || end <= begin || end - begin > 65536) continue;
            std::vector<uint8_t> bytes(end - begin);
            iovec local{bytes.data(), bytes.size()}, remote{reinterpret_cast<void *>(begin), bytes.size()};
            if (device_io::call(__NR_process_vm_readv, getpid(), reinterpret_cast<long>(&local), 1,
                    reinterpret_cast<long>(&remote), 1, 0) != static_cast<long>(bytes.size())) continue;
            size_t slots = 0, cursor = 0;
            // LSPlant's ARM64 template is 20 bytes, with 8-byte allocation alignment:
            // LDR X0, literal; LDUR X16, [X0, entrypoint]; BR X16; ArtMethod*; padding.
            while (cursor + 24 <= bytes.size()) {
                uint32_t words[3], padding;
                uintptr_t method;
                memcpy(words, bytes.data() + cursor, sizeof(words));
                memcpy(&method, bytes.data() + cursor + 12, sizeof(method));
                memcpy(&padding, bytes.data() + cursor + 20, sizeof(padding));
                unsigned entryOffset = (words[1] >> 12) & 0x1ff;
                if (words[0] != 0x58000060u || (words[1] & ~0x001ff000u) != 0xf8400010u
                    || words[2] != 0xd61f0200u || !entryOffset || entryOffset > 128
                    || (entryOffset & 7) || !method || (method & 3) || padding) break;
                ++slots;
                cursor += 24;
            }
            if (slots < 2) {
                // Dobby's ART backups copy three original instructions and then
                // jump back to that exact function's +12 address. Require every
                // populated slot to match a still-owned ELF entry.
                size_t backups = 0;
                cursor = 0;
                while (cursor + 28 <= bytes.size()) {
                    uint32_t load, branch;
                    uintptr_t target;
                    memcpy(&load, bytes.data() + cursor + 12, sizeof(load));
                    memcpy(&branch, bytes.data() + cursor + 16, sizeof(branch));
                    memcpy(&target, bytes.data() + cursor + 20, sizeof(target));
                    if (load != 0x58000051u || branch != 0xd61f0220u
                        || !frameworkViews.originalPrefixEndsAt(target, bytes.data() + cursor, 12))
                        break;
                    ++backups;
                    cursor += 28;
                }
                bool zeroTail = backups >= 2;
                for (size_t i = cursor; zeroTail && i < bytes.size(); ++i)
                    if (bytes[i]) zeroTail = false;
                if (zeroTail && !prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, begin, end - begin,
                                      "Vector@ART-backups")) ++named;
                continue;
            }
            bool zeroTail = true;
            for (size_t i = cursor; i < bytes.size(); ++i)
                if (bytes[i]) { zeroTail = false; break; }
            if (zeroTail && (alreadyNamed || !prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME,
                    begin, end - begin, "LSPlant@java-trampolines"))) {
                javaPages.push_back({begin, end, PROT_READ | PROT_EXEC
                    | (permissions[1] == 'w' ? PROT_WRITE : 0)});
                ++named;
            }
        }
        if (pending.size() > 4096) break;
    }
    device_io::close(fd);
    return named;
}
// A target may protect named executable pages as RX during initialization.
// LSPlant still appends to its trampoline allocation; permit those writes only
// around the allocator call and restore the permissions observed on entry.
jobject compatibleJavaHook(JNIEnv *env, jobject target, jobject holder, jobject callback) {
    std::lock_guard<std::recursive_mutex> lock(javaHookMutex);
    javaPages.clear();
    describeJavaTrampolines();
    auto pages = javaPages;
    size_t opened = 0;
    auto restore = [&] {
        for (size_t i = 0; i < opened; ++i)
            if (!(pages[i].protection & PROT_WRITE))
                device_io::call(__NR_mprotect, pages[i].begin, pages[i].end - pages[i].begin,
                                pages[i].protection);
    };
    for (const auto &page : pages) {
        if (!(page.protection & PROT_WRITE)
            && device_io::call(__NR_mprotect, page.begin, page.end - page.begin,
                page.protection | PROT_WRITE)) {
            __android_log_print(ANDROID_LOG_WARN, "AppStateShield", "Java trampoline write unavailable");
            restore();
            return nullptr;
        }
        ++opened;
    }
    jobject result = originalJavaHook(env, target, holder, callback);
    restore();
    javaPages.clear();
    describeJavaTrampolines();
    return result;
}
using Overlay = void (*)(uintptr_t, void *, size_t);
ssize_t (*originalRead)(pid_t, const iovec *, unsigned long, const iovec *, unsigned long, unsigned long) = nullptr;

void overlayCode(uintptr_t at, void *buffer, size_t n) {
    // 后安装的包装器先还原，再还原前一层；保留后来第三方改写的字节。
    for (const char *name : {"libdevicestate.so", "libselinuxstate.so", "libdeveloperstate.so",
                            "libvpnstate.so", "libshield.so"}) {
        auto overlay = reinterpret_cast<Overlay>(loadedSymbol(name, "appstateshield_overlay_own_code"));
        if (overlay) overlay(at, buffer, n);
    }
    ownViews.overlay(at, buffer, n);
    frameworkViews.overlay(at, buffer, n);
}
template<class Read>
ssize_t readProcess(pid_t pid, const iovec *local, unsigned long lc,
                    const iovec *remote, unsigned long rc, unsigned long flags, Read read) {
    if (pid != getpid() || flags || lc > 1024 || rc > 1024 || !lc || !rc) return read();
    // 先用内核复制描述符；错误参数交回原函数，不能在包装器内直接解引用。
    std::vector<iovec> l(lc), r(rc);
    iovec output[] = {{l.data(), lc * sizeof(iovec)}, {r.data(), rc * sizeof(iovec)}};
    iovec input[] = {{const_cast<iovec *>(local), lc * sizeof(iovec)},
                     {const_cast<iovec *>(remote), rc * sizeof(iovec)}};
    int prior = errno;
    ssize_t descriptors = device_io::call(__NR_process_vm_readv, pid,
        reinterpret_cast<long>(output), 2, reinterpret_cast<long>(input), 2);
    errno = prior;
    if (descriptors != static_cast<ssize_t>((lc + rc) * sizeof(iovec))) return read();
    ssize_t result = read();
    int saved = errno;
    shield_code::overlayRead(l.data(), lc, r.data(), rc, result, overlayCode);
    errno = saved;
    return result;
}
ssize_t compatibleRead(pid_t pid, const iovec *local, unsigned long lc,
                       const iovec *remote, unsigned long rc, unsigned long flags) {
    return readProcess(pid, local, lc, remote, rc, flags,
        [&] { return originalRead(pid, local, lc, remote, rc, flags); });
}

void *vectorSymbol(const char *name) {
    struct Query { const char *name; void *result; } query{name, nullptr};
    dl_iterate_phdr([](dl_phdr_info *info, size_t, void *cookie) {
        auto *q = static_cast<Query *>(cookie);
        const char *path = info->dlpi_name;
        if (!path || !*path) return 0;
        const char *base = strrchr(path, '/');
        q->result = loadedSymbol(base ? base + 1 : path, q->name);
        return q->result ? 1 : 0;
    }, &query);
    return query.result;
}
void captureArt(void *vectorEntry) {
    struct Query { uintptr_t entry; } query{reinterpret_cast<uintptr_t>(vectorEntry)};
    dl_iterate_phdr([](dl_phdr_info *info, size_t, void *cookie) {
        auto entry = static_cast<Query *>(cookie)->entry;
        bool owner = false;
        for (size_t i = 0; i < info->dlpi_phnum; ++i) {
            const auto &p = info->dlpi_phdr[i];
            uintptr_t start = info->dlpi_addr + p.p_vaddr;
            if (p.p_type == PT_LOAD && entry >= start && entry - start < p.p_memsz) owner = true;
        }
        if (owner) for (size_t i = 0; i < info->dlpi_phnum; ++i) {
            const auto &p = info->dlpi_phdr[i];
            uintptr_t start = info->dlpi_addr + p.p_vaddr;
            if (p.p_type == PT_LOAD && (p.p_flags & PF_X) && p.p_memsz <= UINTPTR_MAX - start)
                vectorCode.push_back({start, start + p.p_memsz});
        }
        return 0;
    }, &query);
    dl_iterate_phdr([](dl_phdr_info *info, size_t, void *) {
        const char *name = info->dlpi_name ? strrchr(info->dlpi_name, '/') : nullptr;
        if (!name || strcmp(name + 1, "libart.so")) return 0;
        int fd = device_io::open(info->dlpi_name, O_RDONLY | O_CLOEXEC);
        if (fd < 0) return 0;
        struct stat metadata{};
        size_t count = 0;
        if (!device_io::stat(fd, &metadata) && metadata.st_size > 0 && metadata.st_size <= 128 * 1024 * 1024) {
            size_t size = static_cast<size_t>(metadata.st_size);
            void *file = device_io::map(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
            if (file != MAP_FAILED) {
                count = shield_code::captureElf(file, size, info->dlpi_addr, info->dlpi_phdr,
                    info->dlpi_phnum, [](uintptr_t target) {
                        for (const auto &range : vectorCode)
                            if (target >= range.begin && target < range.end) return true;
                        return false;
                    }, frameworkViews);
                device_io::call(__NR_munmap, reinterpret_cast<long>(file), size);
            }
        }
        device_io::close(fd);
        __android_log_print(ANDROID_LOG_INFO, "AppStateShield", "ART code views=%zu", count);
        return 0;
    }, nullptr);
}
int installOwned(void *symbol, void *replacement, void **original) {
    if (!symbol) return -1;
    uint8_t before[16];
    memcpy(before, symbol, sizeof(before));
    shield_entry::Detour detour;
    int result = shield_entry::install(symbol, replacement, original, &detour);
    if (!result)
        prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, detour.page, detour.pageSize,
              "AppStateShield@native-adapter");
    if (result && originalHook) result = originalHook(symbol, replacement, original);
    if (!result) ownViews.remember(reinterpret_cast<uintptr_t>(symbol), before, symbol, sizeof(before));
    return result;
}
int compatibleHook(void *symbol, void *replacement, void **original) {
    if (preparing) {
        return installOwned(symbol, replacement, original);
    }
    return originalHook(symbol, replacement, original);
}
}
extern "C" JNIEXPORT jint JNICALL
Java_io_github_lwtdzh_appstateshield_NativeLibraries_describeFrameworkCodeNative(JNIEnv *, jclass) {
#if defined(__aarch64__)
    void *entry = vectorSymbol("DobbyHook");
    if (!entry) return 0;
    std::lock_guard<std::recursive_mutex> lock(javaHookMutex);
    if (!originalJavaHook) {
        void *hook = vectorSymbol("_ZN7lsplant2v24HookEP7_JNIEnvP8_jobjectS4_S4_");
        if (hook && !shield_entry::install(hook, reinterpret_cast<void *>(compatibleJavaHook),
                reinterpret_cast<void **>(&originalJavaHook), &javaAdapter)) {
            prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, javaAdapter.page, javaAdapter.pageSize,
                  "AppStateShield@java-adapter");
        }
        __android_log_print(ANDROID_LOG_INFO, "AppStateShield", "Java allocation adapter ready=%d",
                            originalJavaHook != nullptr);
    }
    struct Query { uintptr_t entry; int named; } query{reinterpret_cast<uintptr_t>(entry), 0};
    dl_iterate_phdr([](dl_phdr_info *info, size_t, void *cookie) {
        auto *q = static_cast<Query *>(cookie);
        bool owner = false;
        for (size_t i = 0; i < info->dlpi_phnum; ++i) {
            const auto &p = info->dlpi_phdr[i];
            uintptr_t start = info->dlpi_addr + p.p_vaddr;
            if (p.p_type == PT_LOAD && q->entry >= start && q->entry - start < p.p_memsz)
                owner = true;
        }
        if (!owner) return 0;
        const uintptr_t page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
        if (!page || (page & (page - 1))) return 1;
        for (size_t i = 0; i < info->dlpi_phnum; ++i) {
            const auto &p = info->dlpi_phdr[i];
            if (p.p_type != PT_LOAD || !(p.p_flags & PF_X)) continue;
            uintptr_t start = info->dlpi_addr + p.p_vaddr;
            if (p.p_memsz > UINTPTR_MAX - start || start + p.p_memsz > UINTPTR_MAX - (page - 1))
                continue;
            uintptr_t begin = start & ~(page - 1);
            uintptr_t end = (start + p.p_memsz + page - 1) & ~(page - 1);
            // Name only the owning ELF's executable anonymous VMA. File-backed
            // mappings reject PR_SET_VMA_ANON_NAME and retain their real paths.
            if (!prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, begin, end - begin, "Vector@native-code"))
                ++q->named;
        }
        return 1;
    }, &query);
    javaPages.clear();
    return query.named + (originalJavaHook ? describeJavaTrampolines() : 0);
#else
    return 0;
#endif
}
extern "C" JNIEXPORT jboolean JNICALL
Java_io_github_lwtdzh_appstateshield_NativeLibraries_prepare(JNIEnv *, jclass) {
#if defined(__aarch64__)
    void *entry = vectorSymbol("DobbyHook");
    if (!entry) return false;
    if (!originalRead) captureArt(entry);
    int result = shield_entry::install(entry, reinterpret_cast<void *>(compatibleHook),
        reinterpret_cast<void **>(&originalHook), &adapter);
    preparing = result == 0;
    if (preparing) {
        prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, adapter.page, adapter.pageSize,
              "AppStateShield@native-adapter");
        if (!compat_original_syscall)
            installOwned(dlsym(RTLD_DEFAULT, "syscall"), reinterpret_cast<void *>(compat_syscall_dispatch),
                         reinterpret_cast<void **>(&compat_original_syscall));
        if (!originalRead)
            installOwned(dlsym(RTLD_DEFAULT, "process_vm_readv"), reinterpret_cast<void *>(compatibleRead),
                         reinterpret_cast<void **>(&originalRead));
    }
    __android_log_print(ANDROID_LOG_INFO, "AppStateShield", "native compatibility ready=%d", preparing);
    return preparing;
#else
    return false;
#endif
}
extern "C" JNIEXPORT void JNICALL
Java_io_github_lwtdzh_appstateshield_NativeLibraries_finish(JNIEnv *, jclass) {
    if (!preparing) return;
    preparing = false;
    __android_log_print(ANDROID_LOG_INFO, "AppStateShield", "native adapter restored=%d",
        shield_entry::restore(adapter));
}
extern "C" __attribute__((visibility("hidden"))) long compat_filtered_syscall(
    long number, long a1, long a2, long a3, long a4, long a5, long a6) {
    return readProcess(static_cast<pid_t>(a1), reinterpret_cast<const iovec *>(a2), a3,
        reinterpret_cast<const iovec *>(a4), a5, a6,
        [&] { return compat_original_syscall(number, a1, a2, a3, a4, a5, a6); });
}
extern "C" __attribute__((visibility("default"))) void
appstateshield_overlay_own_code(uintptr_t at, void *buffer, size_t n) {
    ownViews.overlay(at, buffer, n);
    frameworkViews.overlay(at, buffer, n);
}
extern "C" __attribute__((visibility("default"))) bool
appstateshield_owns_entry(const void *address) { return ownViews.owns(address); }
extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM *, void *) { return JNI_VERSION_1_6; }
