#include <cstddef>
#include <cstdint>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>
extern "C" __attribute__((visibility("default"), noinline))
int DobbyHook(void *, void *, void **) { return -1; }
extern "C" __attribute__((visibility("default"), noinline))
long vectorReplacement() { return 91; }

// Allocation fixture for the exported LSPlant ABI; no Android/OEM class is used.
namespace {
uint8_t *javaPage;
size_t javaSlots;
alignas(8) uint64_t method[8]{};
}
extern "C" __attribute__((visibility("default"), noinline))
void *fixtureJavaHook(void *, void *, void *, void *)
    asm("_ZN7lsplant2v24HookEP7_JNIEnvP8_jobjectS4_S4_");
extern "C" void *fixtureJavaHook(void *, void *, void *, void *) {
    if (!javaPage) {
        javaPage = static_cast<uint8_t *>(mmap(nullptr, sysconf(_SC_PAGESIZE),
            PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (javaPage == MAP_FAILED) return nullptr;
    }
    uint32_t words[] = {0x58000060u, 0xf8408010u, 0xd61f0200u};
    uintptr_t at = reinterpret_cast<uintptr_t>(method);
    // Appending to an RX page must be allowed by the production adapter.
    memcpy(javaPage + javaSlots * 24, words, sizeof(words));
    memcpy(javaPage + javaSlots * 24 + 12, &at, sizeof(at));
    ++javaSlots;
    return javaPage;
}
