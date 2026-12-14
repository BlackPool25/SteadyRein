// HorseProbe — throwaway diagnostic ASI for RDR1 PC (x64, ScriptHookRDR).
// Purpose: discover undocumented values/arguments we cannot guess:
//   * the gait enum (what GET_ACTOR_GAIT_TYPE returns per gait)
//   * what ACTOR_POP_NEXT_GAIT actually advances
//   * what ACTOR_SET_MAX_GAIT caps
//   * whether ADD_PLAYER_CONTROL_HORSE_FOLLOW latches to an NPC rider
//   * UI prompt slots/icons, so the follow hint can look native
//
// Log: HorseProbe.log next to RDR.exe. Every line is flushed, so if a native
// kills the process the last line names the experiment that did it.
//
// Hotkeys (on horseback unless noted):
//   F8  mark a snapshot line (baseline)
//   F9  POP_NEXT_GAIT(mount, 0, 0)          <- the spur
//   F10 ACTOR_SET_MAX_GAIT(mount, N)        <- N cycles 0..5 on each press
//   F11 dump nearby actors that are mounted or horses
//   F12 UI prompt test (native-looking follow hint)
//   F7  clear max gait + reset gaits (undo the tests)

#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <cmath>
#include <cstring>

typedef uint64_t u64;

// Natives that take an output pointer may write more than the 12 bytes we expect.
// 256 bytes of slack turns a mis-sized write into harmless padding instead of a
// stack-cookie failure. (This is what killed the first probe on F11.)
struct OutBuf {
    double pad[32];                                  // 256 B, 8-byte aligned
    float f(int i) const {
        float v = 0.f;
        std::memcpy(&v, (const unsigned char *)this + i * 4, 4);
        return v;
    }
};

typedef void  (*tScriptRegister)(HMODULE, void (*)());
typedef void  (*tScriptWait)(DWORD);
typedef void  (*tNativeInit)(u64);
typedef void  (*tNativePush64)(u64);
typedef u64 * (*tNativeCall)();
typedef int   (*tWorldGetAllActors)(int *, int);

static tScriptWait          pWait;
static tNativeInit          pInit;
static tNativePush64        pPush;
static tNativeCall          pCall;
static tWorldGetAllActors   pWorldActors;

// ---- natives under test -----------------------------------------------------
enum : u64 {
    N_GET_LOCAL_SLOT            = 0xAD68A22E,
    N_GET_PLAYER_ACTOR          = 0xE8CFDD53,
    N_IS_ACTOR_VALID            = 0xBA6C3E92,
    N_IS_ACTOR_MOUNTED          = 0xA3AB3708,
    N_GET_MOUNT                 = 0xDD31EC4E,
    N_GET_ACTOR_GAIT_TYPE       = 0xAC232F6E,
    N_GET_ACTOR_VELOCITY        = 0xAD6AF65C,
    N_GET_ACTOR_MAX_SPEED_ABS   = 0x56DE7F21,
    N_SET_ACTOR_MAX_SPEED_ABS   = 0x950B8870,
    N_CLEAR_ACTOR_MAX_SPEED     = 0xA9691E66,
    N_ACTOR_POP_NEXT_GAIT       = 0xEAE75C6F,
    N_ACTOR_SET_MAX_GAIT        = 0x1ABFBFA3,
    N_RESET_ACTOR_GAITS         = 0xDCC91F8C,
    N_HORSE_GET_FRESHNESS       = 0xB8665D8A,
    N_ADD_PC_HORSE_FOLLOW       = 0x900165CE,
    N_REM_PC_HORSE_FOLLOW       = 0xBFC8EF7C,
    N_IS_PLAYER_IN_HORSE_FOLLOW = 0xE44DCE87,
    N_UI_SET_PROMPT_STRING      = 0xFA0CF208,
    N_UI_SET_PROMPT_ICON        = 0xA77E0DDF,
    N_UI_HIDE_PROMPT            = 0x545EC471,
    N_IS_ACTOR_HORSE            = 0xDB0D0478,
    N_GET_POSITION              = 0x99BD9D6F,
};

// ---- argument marshalling ---------------------------------------------------
static inline u64 a64(unsigned int v)      { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(int v)               { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(float v)             { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(bool v)              { u64 o = 0; int i = v ? 1 : 0; std::memcpy(&o, &i, 4); return o; }
static inline u64 a64(void *v)             { return (u64)(uintptr_t)v; }
static inline u64 a64(const void *v)       { return (u64)(uintptr_t)v; }
static inline u64 a64(const char *v)       { return (u64)(uintptr_t)v; }
static inline u64 a64(u64 v)               { return v; }

template <class... A>
static void callV(u64 hash, A... args) {
    pInit(hash);
    (pPush(a64(args)), ...);
    pCall();
}

template <class... A>
static u64 callU(u64 hash, A... args) {
    pInit(hash);
    (pPush(a64(args)), ...);
    u64 *r = pCall();
    return r ? *r : 0;
}

// ---- logging ----------------------------------------------------------------
static FILE      *g_log;
static char       g_logPath[MAX_PATH] = "HorseProbe.log";
static DWORD      g_t0;
static unsigned   g_lastGait = 0xFFFFFFFFu;
static int        g_lastMounted = -1;
static bool       g_lastShift;
static int        g_maxGaitArg = 0;

static unsigned nowMs() { return (unsigned)(GetTickCount() - g_t0); }

static void LOG(const char *fmt, ...) {
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(g_log, "[%7u] ", nowMs());
    vfprintf(g_log, fmt, ap);
    fputc('\n', g_log);
    va_end(ap);
    fflush(g_log);   // a crash must not eat the line that explains it
}

static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static int g_followArg = 0;

struct Ride {
    int  player = 0, mount = 0;
    bool mounted = false, valid = false;
    unsigned gait = 0;
    float speed = 0.f, fresh = 0.f, maxAbs = 0.f;
};

// float-returning natives need the raw bits, not the integer value
static float callF(u64 hash, int arg) {
    pInit(hash);
    pPush(a64(arg));
    u64 *r = pCall();
    u64 v = r ? *r : 0;
    float f = 0.f;
    std::memcpy(&f, &v, 4);
    return f;
}

static Ride sample() {
    Ride r;
    int slot = (int)callU(N_GET_LOCAL_SLOT);
    r.player = (int)callU(N_GET_PLAYER_ACTOR, slot);
    r.valid  = r.player && callU(N_IS_ACTOR_VALID, r.player);
    if (!r.valid) return r;
    r.mounted = callU(N_IS_ACTOR_MOUNTED, r.player) != 0;
    if (!r.mounted) return r;

    r.mount = (int)callU(N_GET_MOUNT, r.player);
    if (!r.mount || !callU(N_IS_ACTOR_VALID, r.mount)) {
        r.mount = 0;
        r.mounted = false;
        return r;
    }
    r.gait   = (unsigned)callU(N_GET_ACTOR_GAIT_TYPE, r.mount);
    r.fresh  = callF(N_HORSE_GET_FRESHNESS, r.mount);
    // SDK says this returns int, not float
    r.maxAbs = (float)(long long)callU(N_GET_ACTOR_MAX_SPEED_ABS, r.mount);
    OutBuf v{};
    callV(N_GET_ACTOR_VELOCITY, r.mount, &v);
    float vx = v.f(0), vy = v.f(1), vz = v.f(2);
    r.speed = std::sqrt(vx * vx + vy * vy + vz * vz);
    return r;
}

static void dumpRide(const char *tag, const Ride &r) {
    LOG("%-22s mounted=%d mount=%d gait=%u(0x%X) speed=%.2f fresh=%.3f maxAbs=%.2f shift=%d",
        tag, (int)r.mounted, r.mount, r.gait, r.gait, r.speed, r.fresh, r.maxAbs, (int)g_lastShift);
}

static void dumpNearby(const Ride &r) {
    if (!r.valid) { LOG("nearby: no player"); return; }
    // oversized on purpose: an engine that writes more per entry than we expect
    // must not run off the end into other globals
    enum { MAXA = 8192 };
    static int actors[MAXA];
    int n = pWorldActors ? pWorldActors(actors, MAXA) : 0;
    LOG("nearby: worldGetAllActors returned %d (buffer %d)", n, MAXA);
    if (n < 0 || n > MAXA) { LOG("nearby: implausible count, aborting"); return; }

    OutBuf pp{};
    callV(N_GET_POSITION, r.player, &pp);
    LOG("nearby: player pos raw %.2f %.2f %.2f", pp.f(0), pp.f(1), pp.f(2));

    int shown = 0;
    for (int i = 0; i < n && shown < 24; i++) {
        int a = actors[i];
        if (!a || a == r.player) continue;
        bool horse = callU(N_IS_ACTOR_HORSE, a) != 0;
        bool mounted = callU(N_IS_ACTOR_MOUNTED, a) != 0;
        if (!horse && !mounted) continue;
        OutBuf ap{};
        callV(N_GET_POSITION, a, &ap);
        float dx = ap.f(0) - pp.f(0), dy = ap.f(1) - pp.f(1), dz = ap.f(2) - pp.f(2);
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d > 60.f) continue;
        unsigned g = horse ? (unsigned)callU(N_GET_ACTOR_GAIT_TYPE, a) : 0u;
        LOG("nearby actor=%d horse=%d mounted=%d dist=%.1f gait=%u", a, (int)horse, (int)mounted, d, g);
        shown++;
    }
    LOG("nearby: %d actors total, %d horse/mounted within 60m", n, shown);
}

// nearest other actor that is on a horse — the candidate follow leader
static int nearestMounted(const Ride &r) {
    if (!r.valid) return 0;
    enum { MAXA = 8192 };
    static int actors[MAXA];
    int n = pWorldActors ? pWorldActors(actors, MAXA) : 0;
    if (n <= 0 || n > MAXA) return 0;
    OutBuf pp{};
    callV(N_GET_POSITION, r.player, &pp);
    int best = 0;
    float bestD = 60.f;
    for (int i = 0; i < n; i++) {
        int a = actors[i];
        if (!a || a == r.player || a == r.mount) continue;
        if (!callU(N_IS_ACTOR_MOUNTED, a)) continue;
        OutBuf ap{};
        callV(N_GET_POSITION, a, &ap);
        float dx = ap.f(0) - pp.f(0), dy = ap.f(1) - pp.f(1), dz = ap.f(2) - pp.f(2);
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < bestD) { bestD = d; best = a; }
    }
    return best;
}

static void probeMain() {
    if (!g_log) g_log = fopen(g_logPath, "a");
    g_t0 = GetTickCount();
    LOG("probe script thread started pid=%lu", GetCurrentProcessId());
    LOG("hotkeys: F8 snapshot  F9 popNextGait  F10 setMaxGait  F11 nearby  F12 prompt  F7 reset");
    LOG("tap SHIFT and ride walk->trot->canter->gallop to map the gait enum");

    bool prevF4 = false, prevF5 = false, prevF6 = false;
    bool prevF7 = false, prevF8 = false, prevF9 = false, prevF10 = false, prevF11 = false, prevF12 = false;

    while (true) {
        Ride r = sample();
        bool shift = down(VK_LSHIFT);

        // log every gait/mount/shift transition — this is the actual mapping data
        if (r.mounted != g_lastMounted) {
            LOG("MOUNT %s", r.mounted ? "entered" : "left");
            g_lastMounted = r.mounted;
        }
        if (r.mounted && r.gait != g_lastGait) {
            LOG("GAITCHANGE %u -> %u  speed=%.2f fresh=%.3f shift=%d",
                g_lastGait == 0xFFFFFFFFu ? 999u : g_lastGait, r.gait, r.speed, r.fresh, (int)shift);
            g_lastGait = r.gait;
        }
        if (shift != g_lastShift) {
            LOG("SHIFT %s  gait=%u speed=%.2f", shift ? "down" : "up", r.gait, r.speed);
            g_lastShift = shift;
        }

        bool k7 = down(VK_F7), k8 = down(VK_F8), k9 = down(VK_F9), k10 = down(VK_F10),
             k11 = down(VK_F11), k12 = down(VK_F12), k5 = down(VK_F5), k6 = down(VK_F6),
             k4 = down(VK_F4);

        if (k8 && !prevF8) dumpRide("SNAPSHOT", r);

        if (k9 && !prevF9) {
            if (!r.mounted) { LOG("F9 ignored: not mounted"); }
            else {
                LOG("F9 before: gait=%u speed=%.2f fresh=%.3f", r.gait, r.speed, r.fresh);
                LOG("F9 calling ACTOR_POP_NEXT_GAIT(%d,0,0)", r.mount);
                callV(N_ACTOR_POP_NEXT_GAIT, r.mount, 0, 0);
                Ride a = sample();
                LOG("F9 after : gait=%u speed=%.2f", a.gait, a.speed);
            }
        }

        if (k10 && !prevF10) {
            if (!r.mounted) { LOG("F10 ignored: not mounted"); }
            else {
                int g = g_maxGaitArg % 6;
                LOG("F10 calling ACTOR_SET_MAX_GAIT(%d,%d)  gaitBefore=%u", r.mount, g, r.gait);
                u64 ret = callU(N_ACTOR_SET_MAX_GAIT, r.mount, g);
                Ride a = sample();
                LOG("F10 after : ret=%lld gait=%u maxAbs=%.2f", (long long)ret, a.gait, a.maxAbs);
                g_maxGaitArg = (g + 1) % 6;
            }
        }

        if (k11 && !prevF11) dumpNearby(r);

        if (k12 && !prevF12) {
            LOG("F12 UI prompt test: slot 3, 'Follow', icon 2");
            callV(N_UI_SET_PROMPT_STRING, 3, "Follow");
            callV(N_UI_SET_PROMPT_ICON, 3, 2);
            LOG("F12 done (watch bottom-right corner)");
        }

        if (k7 && !prevF7) {
            if (r.mounted) {
                LOG("F7 reset: clear max speed + reset gaits");
                callV(N_CLEAR_ACTOR_MAX_SPEED, r.mount);
                callV(N_RESET_ACTOR_GAITS, r.mount, "");
                callV(N_UI_HIDE_PROMPT, 3);
                dumpRide("F7 after", sample());
            } else LOG("F7 ignored: not mounted");
        }

        if (k5 && !prevF5) {
            u64 inFollow = callU(N_IS_PLAYER_IN_HORSE_FOLLOW, r.player, 0);
            LOG("F5 IS_PLAYER_IN_HORSE_FOLLOW(player=%d,0) -> %lld", r.player, (long long)inFollow);
        }

        if (k6 && !prevF6) {
            int target = nearestMounted(r);
            if (!target) LOG("F6 ignored: no mounted actor within 60m (press F11 to list)");
            else {
                int n = g_followArg % 3;
                LOG("F6 variant=%d ADD_PLAYER_CONTROL_HORSE_FOLLOW leader=%d follower=%d", n, target, r.player);
                if (n == 0) {
                    LOG("F6 args: (player, target, 4.0f, 2.0f, 0, 0, false)");
                    callV(N_ADD_PC_HORSE_FOLLOW, r.player, target, 4.0f, 2.0f, 0, 0, false);
                } else if (n == 1) {
                    LOG("F6 args: (player, target, 0, 0, 0, 0, false)");
                    callV(N_ADD_PC_HORSE_FOLLOW, r.player, target, 0, 0, 0, 0, false);
                } else {
                    LOG("F6 args: (target, player, 4.0f, 2.0f, 0, 0, false)  [reversed]");
                    callV(N_ADD_PC_HORSE_FOLLOW, target, r.player, 4.0f, 2.0f, 0, 0, false);
                }
                u64 inFollow = callU(N_IS_PLAYER_IN_HORSE_FOLLOW, r.player, 0);
                LOG("F6 after: inHorseFollow=%lld (did the horse start following?)", (long long)inFollow);
                g_followArg = (n + 1) % 3;
            }
        }

        if (k4 && !prevF4) {
            LOG("F4 clearing horse follow (player=%d)", r.player);
            callV(N_REM_PC_HORSE_FOLLOW, r.player, 0);
            u64 inFollow = callU(N_IS_PLAYER_IN_HORSE_FOLLOW, r.player, 0);
            LOG("F4 after: inHorseFollow=%lld", (long long)inFollow);
        }

        prevF4 = k4; prevF5 = k5; prevF6 = k6;
        prevF7 = k7; prevF8 = k8; prevF9 = k9; prevF10 = k10; prevF11 = k11; prevF12 = k12;

        pWait(0);
    }
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(hMod);

    // the game changes its working directory, so anchor the log next to the .asi
    char dir[MAX_PATH] = {0};
    GetModuleFileNameA(hMod, dir, MAX_PATH);
    if (char *slash = strrchr(dir, '\\')) {
        *(slash + 1) = 0;
        lstrcpyA(g_logPath, dir);
        lstrcatA(g_logPath, "HorseProbe.log");
    }
    g_log = fopen(g_logPath, "w");
    LOG("dll attached (log=%s)", g_logPath);

    HMODULE sh = GetModuleHandleA("ScriptHookRDR.dll");
    LOG("ScriptHookRDR already loaded: %p", (void*)sh);
    if (!sh) {
        sh = LoadLibraryA("ScriptHookRDR.dll");
        LOG("LoadLibraryA(ScriptHookRDR.dll) -> %p (err=%lu)", (void*)sh, GetLastError());
    }
    if (!sh) { LOG("FATAL: ScriptHookRDR.dll not found - probe cannot run"); return TRUE; }

    pWait       = (tScriptWait)       GetProcAddress(sh, "?scriptWait@@YAXK@Z");
    pInit       = (tNativeInit)       GetProcAddress(sh, "?nativeInit@@YAX_K@Z");
    pPush       = (tNativePush64)     GetProcAddress(sh, "?nativePush64@@YAX_K@Z");
    pCall       = (tNativeCall)       GetProcAddress(sh, "?nativeCall@@YAPEA_KXZ");
    pWorldActors= (tWorldGetAllActors)GetProcAddress(sh, "?worldGetAllActors@@YAHPEAHH@Z");
    auto reg    = (tScriptRegister)   GetProcAddress(sh, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z");
    LOG("exports: wait=%p init=%p push=%p call=%p world=%p reg=%p",
        (void*)pWait, (void*)pInit, (void*)pPush, (void*)pCall, (void*)pWorldActors, (void*)reg);

    if (!pWait || !pInit || !pPush || !pCall || !reg) { LOG("FATAL: exports missing"); return TRUE; }

    LOG("calling scriptRegister(%p, %p)", (void*)hMod, (void*)probeMain);
    reg(hMod, probeMain);
    LOG("scriptRegister returned");
    return TRUE;
}
