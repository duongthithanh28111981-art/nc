#include <jni.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <pthread.h>
#include <sys/uio.h>
#include <time.h>
#include <atomic>
#include <android/log.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "FFMenu", __VA_ARGS__)
#define PI 3.14159265358979323846f

struct Vec3 {
    float x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(float _x, float _y, float _z) : x(_x), y(_y), z(_z) {}
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    float Distance(const Vec3& o) const {
        return sqrtf((x - o.x)*(x - o.x) + (y - o.y)*(y - o.y) + (z - o.z)*(z - o.z));
    }
};

namespace Offsets {
    const uintptr_t CurrentMatch = 0x90;
    const uintptr_t LocalPlayer = 0x680;
    const uintptr_t DictionaryEntities = 0x128;
    const uintptr_t Player_IsDead = 0x25F8;
    const uintptr_t Player_ShadowBase = 0x58;
    const uintptr_t MainCameraTransform = 0x460;
    const uintptr_t AimRotation = 0x1C9C;
    const uintptr_t Bone_Head = 0x08;
    const uintptr_t Bone_Neck = 0x06;
}

struct EspPlayer {
    Vec3 head;
    Vec3 neck;
    float dist;
};

static std::atomic<bool> g_aim{false};
static std::atomic<bool> g_esp{false};
static std::atomic<bool> g_nheTam{false};
static std::atomic<int> g_boneMode{0};
static std::atomic<float> g_fov{120.0f};
static std::atomic<float> g_smooth{0.45f};
static std::atomic<bool> g_running{false};

static pid_t g_pid = -1;
static uintptr_t g_base = 0;
static pthread_t g_thread;
static EspPlayer g_espList[64];
static std::atomic<int> g_espCount{0};
static Vec3 g_camPos;

static bool rmem(uintptr_t a, void* b, size_t s) {
    if (!a || g_pid <= 0) return false;
    struct iovec l = { b, s };
    struct iovec r = { (void*)a, s };
    return process_vm_readv(g_pid, &l, 1, &r, 1, 0) == (ssize_t)s;
}

static bool wmem(uintptr_t a, void* b, size_t s) {
    if (!a || g_pid <= 0) return false;
    struct iovec l = { b, s };
    struct iovec r = { (void*)a, s };
    return process_vm_writev(g_pid, &l, 1, &r, 1, 0) == (ssize_t)s;
}

template<typename T>
static T rd(uintptr_t a) {
    T v = {};
    rmem(a, &v, sizeof(T));
    return v;
}

static pid_t find_pid(const char* pkg) {
    DIR* d = opendir("/proc");
    if (!d) return -1;
    struct dirent* e;
    pid_t res = -1;
    while ((e = readdir(d))) {
        int p = atoi(e->d_name);
        if (p <= 0) continue;
        char path[64], buf[256] = {0};
        snprintf(path, sizeof(path), "/proc/%d/cmdline", p);
        int f = open(path, O_RDONLY);
        if (f < 0) continue;
        read(f, buf, sizeof(buf) - 1);
        close(f);
        if (strstr(buf, pkg)) { res = p; break; }
    }
    closedir(d);
    return res;
}

static uintptr_t find_base(pid_t pid, const char* lib) {
    char path[64], line[512];
    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE* f = fopen(path, "r");
    if (!f) return 0;
    uintptr_t b = 0;
    while (fgets(line, sizeof(line), f)) {
        if (strstr(line, lib)) { b = strtoull(line, NULL, 16); break; }
    }
    fclose(f);
    return b;
}

static float wrap_angle(float a) {
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

static Vec3 calc_angle(Vec3 cam, Vec3 target) {
    float dx = target.x - cam.x;
    float dy = target.y - cam.y;
    float dz = target.z - cam.z;
    float hyp = sqrtf(dx * dx + dz * dz);
    Vec3 a;
    a.x = atan2f(dz, dx) * (180.0f / PI);
    a.y = -atan2f(dy, hyp) * (180.0f / PI);
    a.z = 0.0f;
    return a;
}

static void* engine_loop(void*) {
    while (g_running.load()) {
        usleep(10000);

        bool doAim = g_aim.load();
        bool doEsp = g_esp.load();
        if (!doAim && !doEsp) continue;

        if (g_pid <= 0) {
            g_pid = find_pid("com.garena.ffvn");
            if (g_pid > 0) g_base = find_base(g_pid, "libil2cpp.so");
            continue;
        }
        if (kill(g_pid, 0) != 0) {
            g_pid = -1;
            g_base = 0;
            g_espCount.store(0);
            continue;
        }
        if (!g_base) {
            g_base = find_base(g_pid, "libil2cpp.so");
            if (!g_base) continue;
        }

        uintptr_t match = rd<uintptr_t>(g_base + Offsets::CurrentMatch);
        if (!match) { g_espCount.store(0); continue; }

        uintptr_t local = rd<uintptr_t>(match + Offsets::LocalPlayer);
        if (!local) { g_espCount.store(0); continue; }

        g_camPos = rd<Vec3>(local + Offsets::MainCameraTransform);
        uintptr_t aimRot = rd<uintptr_t>(local + Offsets::AimRotation);
        if (!aimRot) continue;

        uintptr_t dict = rd<uintptr_t>(match + Offsets::DictionaryEntities);
        if (!dict) continue;

        int count = rd<int>(dict + 0x28);
        uintptr_t list = rd<uintptr_t>(dict + 0x20);
        if (count <= 0 || count > 200 || !list) { g_espCount.store(0); continue; }

        Vec3 best = {0, 0, 0};
        float bestDist = g_fov.load();
        int espIdx = 0;
        bool useNeck = (g_boneMode.load() == 1);

        for (int i = 0; i < count && i < 50; i++) {
            uintptr_t player = rd<uintptr_t>(list + (i * 0x18) + 0x8);
            if (!player || player == local) continue;
            if (rd<bool>(player + Offsets::Player_IsDead)) continue;

            uintptr_t shadow = rd<uintptr_t>(player + Offsets::Player_ShadowBase);
            if (!shadow) continue;

            Vec3 headPos = rd<Vec3>(shadow + Offsets::Bone_Head);
            Vec3 neckPos = rd<Vec3>(shadow + Offsets::Bone_Neck);
            Vec3 aimPos = useNeck ? neckPos : headPos;
            float d = g_camPos.Distance(aimPos);

            if (doEsp && espIdx < 64) {
                g_espList[espIdx].head = headPos;
                g_espList[espIdx].neck = neckPos;
                g_espList[espIdx].dist = d;
                espIdx++;
            }

            if (doAim && d < bestDist) {
                bestDist = d;
                best = aimPos;
            }
        }
        g_espCount.store(espIdx);

        if (doAim && best.x != 0.0f && best.y != 0.0f && best.z != 0.0f) {
            Vec3 targetAngle = calc_angle(g_camPos, best);
            Vec3 cur = rd<Vec3>(aimRot);
            float s = g_smooth.load();
            cur.x = wrap_angle(cur.x + wrap_angle(targetAngle.x - cur.x) * s);
            cur.y += (targetAngle.y - cur.y) * s;
            if (cur.y > 89.0f) cur.y = 89.0f;
            if (cur.y < -89.0f) cur.y = -89.0f;
            if (!isnan(cur.x) && !isnan(cur.y)) {
                wmem(aimRot, &cur, sizeof(cur));
            }
        }
    }
    return nullptr;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeStart(JNIEnv*, jclass) {
    if (!g_running.load()) {
        g_running.store(true);
        pthread_create(&g_thread, nullptr, engine_loop, nullptr);
        pthread_detach(g_thread);
    }
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeStop(JNIEnv*, jclass) {
    g_running.store(false);
    g_aim.store(false);
    g_esp.store(false);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetAim(JNIEnv*, jclass, jboolean e) {
    g_aim.store(e);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetEsp(JNIEnv*, jclass, jboolean e) {
    g_esp.store(e);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetNheTam(JNIEnv*, jclass, jboolean e) {
    g_nheTam.store(e);
    g_smooth.store(e ? 0.20f : 0.45f);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetBoneMode(JNIEnv*, jclass, jint b) {
    g_boneMode.store(b);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetFov(JNIEnv*, jclass, jint f) {
    g_fov.store((float)f);
}

JNIEXPORT void JNICALL
Java_com_ducthang_rootaim_AimService_nativeSetSmooth(JNIEnv*, jclass, jfloat s) {
    g_smooth.store(s);
}

JNIEXPORT jint JNICALL
Java_com_ducthang_rootaim_AimService_nativeGetEspCount(JNIEnv*, jclass) {
    return g_espCount.load();
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_rootaim_AimService_nativeGetEspData(JNIEnv* env, jclass) {
    int n = g_espCount.load();
    if (n > 64) n = 64;
    jfloatArray arr = env->NewFloatArray(n * 7);
    float tmp[64 * 7];
    for (int i = 0; i < n; i++) {
        tmp[i * 7 + 0] = g_espList[i].head.x;
        tmp[i * 7 + 1] = g_espList[i].head.y;
        tmp[i * 7 + 2] = g_espList[i].head.z;
        tmp[i * 7 + 3] = g_espList[i].neck.x;
        tmp[i * 7 + 4] = g_espList[i].neck.y;
        tmp[i * 7 + 5] = g_espList[i].neck.z;
        tmp[i * 7 + 6] = g_espList[i].dist;
    }
    env->SetFloatArrayRegion(arr, 0, n * 7, tmp);
    return arr;
}

JNIEXPORT jfloatArray JNICALL
Java_com_ducthang_rootaim_AimService_nativeGetCamPos(JNIEnv* env, jclass) {
    jfloatArray arr = env->NewFloatArray(3);
    float tmp[3] = { g_camPos.x, g_camPos.y, g_camPos.z };
    env->SetFloatArrayRegion(arr, 0, 3, tmp);
    return arr;
}

JNIEXPORT jint JNICALL
Java_com_ducthang_rootaim_AimService_nativeGetPid(JNIEnv*, jclass) {
    return g_pid;
}

}
