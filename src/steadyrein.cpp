// SteadyRein 1.1.0 — Red Dead Redemption (PC, x64)
//
// HOLD SHIFT to climb the horse's gaits without tapping, and press the follow
// key beside a companion to hold station with them.
//
// Why this exists: RDR1's manual says "(HOLD) Trot / (TAP) Gallop". The engine
// counts discrete spurs (NumSpursToTransition / SpurInterval / DoubleSpurThresh
// live in RDR.exe) and pops the gait when the counter fills; holding maps to the
// maintain/follow path and can never climb. So this mod supplies the presses.
//
// Three ways to supply a press, tried in order until one actually moves the gait:
//   1. ACTOR_POP_NEXT_GAIT          - exact semantics, undocumented arguments
//   2. SIMULATE_PLAYER_INPUT_GAIT   - fakes the input, undocumented arguments
//   3. a real spur keypress injected on a spare binding (always vanilla-correct)
//
// Speed is never written directly, so gait animation, stamina, terrain and
// mission caps stay vanilla.

#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstdarg>
#include <cmath>
#include <cstring>
#include <cstdlib>

#define SR_VERSION "1.1.0"

typedef uint64_t u64;
typedef void  (*tScriptRegister)(HMODULE, void (*)());
typedef void  (*tScriptWait)(DWORD);
typedef void  (*tNativeInit)(u64);
typedef void  (*tNativePush64)(u64);
typedef u64 * (*tNativeCall)();
typedef void  (*tDrawRect)(float, float, float, float, int, int, int, int, float);
typedef void  (*tDrawText)(float, float, const char *, int, int, int, int, int, float, int);
typedef int   (*tWorldGetAllActors)(int *, int);

static tScriptWait        pWait;
static tNativeInit        pInit;
static tNativePush64      pPush;
static tNativeCall        pCall;
static tDrawText          pDrawText;
static tDrawRect          pDrawRect;
static tWorldGetAllActors pWorldActors;

// Engine natives can write more than the 12 bytes we expect; that overflow
// already killed one build with a stack-cookie abort. 256 bytes of slack, and
// 16-byte alignment in case a native stores with an aligned SSE move.
struct alignas(16) OutBuf {
    double pad[32];
    float f(int i) const { float v = 0.f; std::memcpy(&v, (const unsigned char *)this + i * 4, 4); return v; }
};

enum : u64 {
    N_GET_LOCAL_SLOT             = 0xAD68A22E,
    N_GET_PLAYER_ACTOR           = 0xE8CFDD53,
    N_IS_ACTOR_VALID             = 0xBA6C3E92,
    N_IS_ACTOR_ALIVE             = 0x2F232639,
    N_IS_ACTOR_DEAD              = 0x0D798FFE,
    N_IS_ACTOR_HORSE             = 0xDB0D0478,
    N_IS_ACTOR_MOUNTED           = 0xA3AB3708,
    N_IS_ACTOR_RIDING_SADDLE     = 0xF270EAC1,
    N_IS_ACTOR_RIDING            = 0xA6BBE769,
    N_IS_ACTOR_DRIVING_VEHICLE   = 0xDC99C124,
    N_IS_ACTOR_IN_WATER          = 0x7D65D9C7,
    N_GET_MOUNT                  = 0xDD31EC4E,
    N_GET_RIDER                  = 0x88A283E5,
    N_GET_ACTOR_GAIT_TYPE        = 0xAC232F6E,
    N_ACTOR_POP_NEXT_GAIT        = 0xEAE75C6F,
    N_ACTOR_SET_MAX_GAIT         = 0x1ABFBFA3,
    N_SET_ACTOR_MAX_SPEED_ABS    = 0x950B8870,
    N_SIMULATE_PLAYER_INPUT_GAIT = 0x0D77CC34,
    N_GET_ACTOR_VELOCITY         = 0xAD6AF65C,
    N_GET_POSITION               = 0x99BD9D6F,
    N_GET_ACTOR_MAX_SPEED_ABS    = 0x56DE7F21,
    N_HORSE_GET_FRESHNESS        = 0xB8665D8A,
    N_GET_ACTOR_MAX_FRESHNESS    = 0xF1D2A13E,
    N_IS_PLAYER_CONTROLLABLE     = 0x9613C2D0,
    N_IS_PLAYER_IN_COMBAT        = 0x6576AD43,
    N_IS_GAME_PAUSED             = 0x57246C02,
    N_CUTSCENE_IS_PLAYING        = 0xA61FA36B,
    N_ADD_PC_HORSE_FOLLOW        = 0x900165CE,
    N_REM_PC_HORSE_FOLLOW        = 0xBFC8EF7C,
    N_CLEAR_PC_HORSE_FOLLOW      = 0x7C522386,
    N_IS_PLAYER_IN_HORSE_FOLLOW  = 0xE44DCE87,
    N_UI_SET_PROMPT_STRING       = 0xFA0CF208,
    N_UI_SET_PROMPT_ICON         = 0xA77E0DDF,
    N_UI_HIDE_PROMPT             = 0x545EC471,
    N_PRINT_OBJECTIVE_B          = 0x32394BB6,
    N_GET_SQUAD_FROM_OBJECT      = 0xD0C471FB,
    N_GET_ACTOR_NAME             = 0x78CF43C1,
    N_GET_HEADING                = 0x42DE39F0,
    N_GET_GAME_CAMERA            = 0x6B7677BF,
    N_GET_CAMERA_DIRECTION       = 0xBBD1078A,
    N_RESET_ACTOR_GAITS          = 0xDCC91F8C,
    N_CLEAR_ACTOR_MAX_SPEED      = 0xA9691E66,
    N_ADD_SCRIPT_USE_CONTEXT     = 0xD7591B0E,
    N_IS_USE_CONTEXT_VALID       = 0x115CD0CC,
    N_IS_USE_CONTEXT_PRESSED     = 0x45C1C061,
    N_RELEASE_USE_CONTEXT        = 0x4F52CB58,
    N_ENABLE_USE_CONTEXTS        = 0xFEA58D57,
    N_ARE_USE_CONTEXTS_ENABLED   = 0x2ADA3DD4,
    N_PRINT_HELP_B               = 0xE42A8278,
    N_AI_IS_HOSTILE_OR_ENEMY     = 0x9AB964F4,
};

static inline u64 a64(int v)          { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(unsigned v)     { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(float v)        { u64 o = 0; std::memcpy(&o, &v, 4); return o; }
static inline u64 a64(void *v)        { return (u64)(uintptr_t)v; }
static inline u64 a64(const void *v)  { return (u64)(uintptr_t)v; }
static inline u64 a64(const char *v)  { return (u64)(uintptr_t)v; }
static inline u64 a64(u64 v)          { return v; }

template <class... A> static void callV(u64 h, A... a) { pInit(h); (pPush(a64(a)), ...); pCall(); }
template <class... A> static u64  callU(u64 h, A... a) { pInit(h); (pPush(a64(a)), ...); u64 *r = pCall(); return r ? *r : 0; }
template <class... A> static int  callI(u64 h, A... a) { return (int)callU(h, a...); }
template <class... A> static float callF(u64 h, A... a) {
    u64 v = callU(h, a...); float f = 0.f; std::memcpy(&f, &v, 4); return f;
}

// ---- config ----------------------------------------------------------------
static char g_modDir[MAX_PATH];
static char g_userDir[MAX_PATH];
static void LOG(const char *fmt, ...);

struct Cfg {
    int   enabled           = 1;
    int   cadenceMs         = 420;   // interval when you first press Shift (attack start)
    int   cadenceMinMs      = 260;   // tightest safe interval (below this, presses merge)
    int   cadenceStepMs     = 30;    // legacy, unused by the learner
    int   evalPresses       = 6;     // presses spent on one arm before scoring it
    int   realism           = 1;     // human irregularity
    int   jitterMs          = 45;    // how far a press may drift from the plan
    int   hesitationPct     = 3;     // chance of a longer, human let-up
    int   restPct           = 6;     // chance of a short breather each window
    int   floorMs           = 300;   // never press faster than this (presses merge)
    int   ceilMs            = 650;   // never let the rhythm get lazier than this
    int   turnAssist        = 1;     // ease off through turns, drive out of them
    int   turnYawRate       = 40;    // degrees/second that counts as cornering
    int   turnEasePct       = 80;    // +80% interval while cornering (slows you down)
    int   turnBoostPct      = 12;    // -12% interval just after a turn (speeds you up)
    int   turnBoostMs       = 1400;  // how long that push lasts
    int   workRatePct       = 15;    // how much effort the rider's mood may wander
    int   coastPct          = 5;     // chance per window of letting the horse coast
    int   stopAfterIdle     = 0;    // 0 = never stop while Shift is held
    int   spawnHelp         = 1;

    int   gateStamina       = 1;
    float lowStamina        = 0.30f;  // ease off below this (0..1)
    float resumeStamina     = 0.65f;  // start pushing again above this
    float minFreshnessRatio = 0.15f;
    int   gateWater         = 0;   // off until the native is proven
    int   gateCrowd         = 0;
    int   crowdRadius       = 12;
    int   crowdLimit        = 7;
    int   gateCombat        = 0;   // off until the native is proven

    int   mode              = 1;     // 1 = dedicated cruise key, 0 = hold Shift
    int   cruiseKey         = 20;    // 20 = CapsLock
    int   spurMethod        = 3;     // 0 auto, 1 pop native, 2 simulate native, 3 key press
    int   bindTapKey        = 1;     // allow SteadyRein to fill Spur's empty secondary binding

    int   followKey         = 'G';
    float followRange       = 15.f;
    int   followMode        = 0;
    int   followPriority    = 0;
    int   onlyCompanions    = 1;   // require both of us to be moving (riding together)
    int   followHoldMs      = 650;   // hold the key this long to toggle
    int   followSteer       = 1;     // steer the player's horse
    int   steerInvert       = 0;     // flip if the horse turns the wrong way
    int   followAvoid       = 1;     // bend around horses, wagons, people
    int   cameraDrive       = 0;     // pan camera with mouse (off until camera vector axes are verified)
    float followOffset      = 3.8f;  // metres behind the companion
    float followLateral     = 0.9f;  // metres to their side
    char  followLabel[64]   = "Ride with";
    char  stopLabel[64]     = "Stop following";

    int   promptStyle       = 2;     // 0 off, 1 drawn label, 2 native prompt row
    int   promptSlot        = 3;
    int   promptIcon        = 2;
    int   nativePrompt      = 0;     // experimental until a label resolves
    int   statusDot         = 1;     // small light beside the status text
    int   promptMarginX     = 48;    // px from the right edge to the cap
    int   promptMarginY     = 44;    // px from the bottom edge to the cap

    int   debugHud          = 0;
    int   logEnabled        = 0;
} cfg;

static int parseKey(const char *v) {
    if (!v || !*v) return 'G';
    if (((v[0] >= 'A' && v[0] <= 'Z') || (v[0] >= 'a' && v[0] <= 'z')) && v[1] == 0)
        return (v[0] >= 'a') ? v[0] - 'a' + 'A' : v[0];
    int n = atoi(v);
    return (n > 0 && n < 256) ? n : 'G';
}

static void copyStr(char *dst, size_t n, const char *src) {
    if (src) strncpy_s(dst, n, src, _TRUNCATE);
}

static void loadIni() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%sSteadyRein.ini", g_modDir);
    FILE *f = fopen(path, "r");
    if (!f) { LOG("ini not found (%s) - using defaults", path); return; }
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (*s == ';' || *s == '#' || *s == '[' || !*s) continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *ke = s + strlen(s);
        while (ke > s && (ke[-1] == ' ' || ke[-1] == '\t')) *--ke = 0;
        char *v = eq + 1;
        while (*v == ' ' || *v == '\t') v++;
        char *ve = v + strlen(v);
        while (ve > v && (ve[-1] == '\r' || ve[-1] == '\n' || ve[-1] == ' ' || ve[-1] == '\t')) *--ve = 0;

        int iv = atoi(v);
        float fv = (float)atof(v);
        if      (!_stricmp(s, "Enabled"))            cfg.enabled = iv;
        else if (!_stricmp(s, "CadenceMs"))          cfg.cadenceMs = iv < 150 ? 150 : iv;
        else if (!_stricmp(s, "CadenceMinMs"))       cfg.cadenceMinMs = iv < 100 ? 100 : iv;
        else if (!_stricmp(s, "CadenceStepMs"))      cfg.cadenceStepMs = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "EvalPresses"))        cfg.evalPresses = (iv < 2) ? 2 : iv;
        else if (!_stricmp(s, "Realism"))            cfg.realism = iv;
        else if (!_stricmp(s, "JitterMs"))           cfg.jitterMs = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "HesitationPct"))      cfg.hesitationPct = (iv < 0) ? 0 : (iv > 50 ? 50 : iv);
        else if (!_stricmp(s, "RestPct"))            cfg.restPct = (iv < 0) ? 0 : (iv > 50 ? 50 : iv);
        else if (!_stricmp(s, "FloorMs"))            cfg.floorMs = (iv < 150) ? 150 : iv;
        else if (!_stricmp(s, "CeilMs"))             cfg.ceilMs = (iv < 300) ? 300 : iv;
        else if (!_stricmp(s, "TurnAssist"))         cfg.turnAssist = iv;
        else if (!_stricmp(s, "TurnYawRate"))        cfg.turnYawRate = (iv < 5) ? 5 : iv;
        else if (!_stricmp(s, "TurnEasePct"))        cfg.turnEasePct = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "TurnBoostPct"))       cfg.turnBoostPct = (iv < 0) ? 0 : (iv > 60 ? 60 : iv);
        else if (!_stricmp(s, "TurnBoostMs"))        cfg.turnBoostMs = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "WorkRatePct"))        cfg.workRatePct = (iv < 0) ? 0 : (iv > 50 ? 50 : iv);
        else if (!_stricmp(s, "CoastPct"))           cfg.coastPct = (iv < 0) ? 0 : (iv > 50 ? 50 : iv);
        else if (!_stricmp(s, "StopAfterIdle"))      cfg.stopAfterIdle = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "SpawnHelp"))          cfg.spawnHelp = iv;
        else if (!_stricmp(s, "Mode"))               cfg.mode = (iv == 0) ? 0 : 1;
        else if (!_stricmp(s, "CruiseKey"))          cfg.cruiseKey = parseKey(v);
        else if (!_stricmp(s, "GateStamina"))        cfg.gateStamina = iv;
        else if (!_stricmp(s, "MinFreshness"))       cfg.minFreshnessRatio = (fv > 0.f && fv < 1.f) ? fv : 0.15f;
        else if (!_stricmp(s, "LowStamina"))         cfg.lowStamina = (fv > 0.f && fv < 1.f) ? fv : 0.30f;
        else if (!_stricmp(s, "ResumeStamina"))      cfg.resumeStamina = (fv > 0.f && fv < 1.f) ? fv : 0.65f;
        else if (!_stricmp(s, "GateWater"))          cfg.gateWater = iv;
        else if (!_stricmp(s, "GateCrowd"))          cfg.gateCrowd = iv;
        else if (!_stricmp(s, "CrowdRadius"))        cfg.crowdRadius = (iv > 0 && iv < 200) ? iv : 12;
        else if (!_stricmp(s, "CrowdLimit"))         cfg.crowdLimit = (iv >= 0) ? iv : 7;
        else if (!_stricmp(s, "GateCombat"))         cfg.gateCombat = iv;
        else if (!_stricmp(s, "SpurMethod"))         cfg.spurMethod = (iv >= 0 && iv <= 3) ? iv : 0;
        else if (!_stricmp(s, "BindTapKey"))         cfg.bindTapKey = iv;
        else if (!_stricmp(s, "FollowKey"))          cfg.followKey = parseKey(v);
        else if (!_stricmp(s, "FollowRange"))        cfg.followRange = (fv > 2.f && fv < 200.f) ? fv : 15.f;
        else if (!_stricmp(s, "FollowMode"))         cfg.followMode = (iv >= 0 && iv <= 4) ? iv : 0;
        else if (!_stricmp(s, "FollowPriority"))     cfg.followPriority = (iv >= 0 && iv <= 3) ? iv : 0;
        else if (!_stricmp(s, "FollowOnlyCompanions")) cfg.onlyCompanions = iv;
        else if (!_stricmp(s, "FollowHoldMs"))       cfg.followHoldMs = (iv < 80) ? 80 : iv;
        else if (!_stricmp(s, "FollowSteer"))        cfg.followSteer = iv;
        else if (!_stricmp(s, "SteerInvert"))        cfg.steerInvert = iv;
        else if (!_stricmp(s, "FollowAvoid"))        cfg.followAvoid = iv;
    else if (!_stricmp(s, "CameraDrive"))        cfg.cameraDrive = iv;
        else if (!_stricmp(s, "FollowOffset"))       cfg.followOffset = (fv > 2.f && fv < 30.f) ? fv : 7.f;
        else if (!_stricmp(s, "FollowLateral"))      cfg.followLateral = (fv > 0.f && fv < 10.f) ? fv : 2.2f;
        else if (!_stricmp(s, "FollowLabel"))        copyStr(cfg.followLabel, sizeof cfg.followLabel, v);
        else if (!_stricmp(s, "StopLabel"))          copyStr(cfg.stopLabel, sizeof cfg.stopLabel, v);
        else if (!_stricmp(s, "PromptStyle"))        cfg.promptStyle = (iv >= 0 && iv <= 2) ? iv : 2;
        else if (!_stricmp(s, "PromptSlot"))         cfg.promptSlot = (iv >= 0 && iv <= 9) ? iv : 3;
        else if (!_stricmp(s, "PromptIcon"))         cfg.promptIcon = iv;
        else if (!_stricmp(s, "NativePrompt"))       cfg.nativePrompt = iv;
        else if (!_stricmp(s, "StatusDot"))          cfg.statusDot = iv;
        else if (!_stricmp(s, "PromptMarginX"))      cfg.promptMarginX = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "PromptMarginY"))      cfg.promptMarginY = (iv < 0) ? 0 : iv;
        else if (!_stricmp(s, "DebugHud"))           cfg.debugHud = iv;
        else if (!_stricmp(s, "Log"))                cfg.logEnabled = iv;
        else LOG("unknown ini key ignored: %s", s);
    }
    fclose(f);
}

// ---- logging ---------------------------------------------------------------
static FILE *g_log;
static DWORD g_t0;
static char  g_logPath[MAX_PATH];
static volatile LONG g_stop;

static void LOG(const char *fmt, ...) {
    if (!g_log || !cfg.logEnabled) return;
    char body[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(body, sizeof body, fmt, ap);
    va_end(ap);
    fprintf(g_log, "[%7u] %s\n", (unsigned)(GetTickCount() - g_t0), body);
    fflush(g_log);
}

// ---- input -----------------------------------------------------------------
static DWORD g_pid;

static bool focused() {
    HWND h = GetForegroundWindow();
    if (!h) return false;
    if (IsIconic(h)) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid) return true;

    // Exclusive fullscreen / launcher / overlay can leave the foreground window
    // owned by another process. The title is the reliable signal here.
    char title[256] = {0};
    GetWindowTextA(h, title, sizeof title - 1);
    if (strstr(title, "Red Dead Redemption")) return true;
    return false;
}

static bool downKey(int vk) { return focused() && (GetAsyncKeyState(vk) & 0x8000) != 0; }

// Windows screenshot (Win+Shift+S / Win+PrtScn) opens a non-activating overlay, so
// the game stays foreground, the focus guard never fires, and the mod kept holding
// W while the player lined up the capture. Latch on the Windows key chord and on
// the snipping overlay window itself.
static BOOL CALLBACK snipEnumProc(HWND h, LPARAM lp) {
    if (!IsWindowVisible(h)) return TRUE;
    char cls[64] = {0};
    GetClassNameA(h, cls, sizeof cls - 1);
    if (strstr(cls, "ScreenClipping") || strstr(cls, "SnippingTool") || strstr(cls, "ScreenSketch")) {
        *(bool *)lp = true; return FALSE;
    }
    char title[96] = {0};
    GetWindowTextA(h, title, sizeof title - 1);
    if (strstr(title, "Snipping Tool") || strstr(title, "Snip & Sketch")) {
        *(bool *)lp = true; return FALSE;
    }
    return TRUE;
}
static bool snipOverlayUp() {
    bool found = false;
    EnumWindows(snipEnumProc, (LPARAM)&found);
    return found;
}
static bool osScreenshotChord() {
    static DWORD latch = 0;
    DWORD now = GetTickCount();
    if ((GetAsyncKeyState(VK_LWIN) & 0x8000) || (GetAsyncKeyState(VK_RWIN) & 0x8000))
        latch = now + 1200;
    if (latch && now < latch) return true;
    return snipOverlayUp();
}
static bool shiftHeld()     { return downKey(VK_LSHIFT) || downKey(VK_RSHIFT); }
static bool tapped(int vk, bool &prev) {
    bool raw = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool hit = raw && !prev && focused();
    prev = raw;                 // always advance, even when the edge is not consumed
    return hit;
}

// ---- real spur keypress, bound into the game's own bindings ----------------
// gabindings.xml stores DirectInput scancodes (DIK), not virtual keys: FOOT.JUMP
// is 57 = DIK_SPACE, HORSE.SPUR is 42 = DIK_LSHIFT. We fill Spur's empty
// secondary slot with a spare key and inject that, so the Shift you are holding
// is never disturbed.
static WORD  g_tapDik = 0;
static WORD  g_brakeDik = 0x1D;      // @GENERIC.BRAKE, read from gabindings.xml
static WORD  g_backDik  = 0x1F;      // @GENERIC.MOVE_BACK, for reversing out of a jam
static bool  g_tapReady = false;
static bool  g_tapDown = false;
static DWORD g_tapAt = 0;

static bool fileExists(const char *p) { FILE *f = fopen(p, "rb"); if (f) { fclose(f); return true; } return false; }

static bool setupTapBinding() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%sgabindings.xml", g_userDir);
    FILE *f = fopen(path, "rb");
    if (!f) { LOG("tap: gabindings.xml not found at %s", path); return false; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); LOG("tap: implausible bindings size"); return false; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return false; }
    size_t got = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[got] = 0;

    // locate the HORSE.SPUR action block
    char *blk = strstr(buf, "@HORSE.SPUR");
    if (!blk) { LOG("tap: @HORSE.SPUR not found in bindings"); free(buf); return false; }
    char *end = strstr(blk, "</DigitalGameAction>");
    if (!end) { LOG("tap: malformed bindings"); free(buf); return false; }

    // already bound by the player? use their key and change nothing
    char *sec = strstr(blk, "MKb_Secondary");
    if (sec && sec < end) {
        char *inp = strstr(sec, "Input=\"");
        if (inp && inp < end) {
            int val = atoi(inp + 7);
            if (val >= 0) {
                g_tapDik = (WORD)val;
                g_tapReady = true;
                LOG("tap: HORSE.SPUR already has secondary DIK %d - using it", val);
                free(buf);
                return true;
            }
        }
    }
    if (!cfg.bindTapKey) { LOG("tap: secondary spur binding is empty and BindTapKey=0"); free(buf); return false; }

    // pick an unused spare DIK: J K L ; ' \ , . /
    static const WORD candidates[] = { 0x41, 0x42, 0x43, 0x44, 0x45, 0x3C, 0x3B };   // F7 F6 F5 F4 F3 F2 F1
    WORD chosen = 0;
    for (WORD c : candidates) {
        char pat[32];
        _snprintf_s(pat, _TRUNCATE, "Input=\"%u\"", (unsigned)c);
        if (!strstr(buf, pat)) { chosen = c; break; }
    }
    if (!chosen) { LOG("tap: no free spare key found"); free(buf); return false; }

    // write the binding, after a one-time backup
    char bak[MAX_PATH];
    _snprintf_s(bak, MAX_PATH, _TRUNCATE, "%sgabindings.xml.steadystein.bak", g_userDir);
    if (!fileExists(bak)) {
        FILE *o = fopen(path, "rb"), *b = fopen(bak, "wb");
        if (o && b) {
            char tmp[4096]; size_t n;
            while ((n = fread(tmp, 1, sizeof tmp, o)) > 0) fwrite(tmp, 1, n, b);
            LOG("tap: backed up bindings to %s", bak);
        }
        if (o) fclose(o);
        if (b) fclose(b);
    }

    // replace only the Secondary line inside the SPUR block
    char *secLine = strstr(blk, "<MKb_Secondary");
    if (!secLine || secLine >= end) { LOG("tap: secondary line not where expected"); free(buf); return false; }
    char *lineEnd = strchr(secLine, '>');
    if (!lineEnd) { LOG("tap: unparsable secondary line"); free(buf); return false; }

    char newLine[96];
    _snprintf_s(newLine, _TRUNCATE, "<MKb_Secondary BindingType=\"KeyboardButton\" Input=\"%u\" />", (unsigned)chosen);

    size_t before = (size_t)(secLine - buf);
    size_t after = got - (size_t)(lineEnd + 1 - buf);
    size_t nlen = strlen(newLine);
    char *out = (char *)malloc(before + nlen + after + 1);
    if (!out) { free(buf); return false; }
    memcpy(out, buf, before);
    memcpy(out + before, newLine, nlen);
    memcpy(out + before + nlen, lineEnd + 1, after);
    out[before + nlen + after] = 0;

    FILE *w = fopen(path, "wb");
    bool ok = false;
    if (w) {
        fwrite(out, 1, before + nlen + after, w);
        fclose(w);
        ok = true;
        g_tapDik = chosen;
        g_tapReady = true;
        LOG("tap: bound HORSE.SPUR secondary to DIK %u (spare key)", (unsigned)chosen);
    } else {
        LOG("tap: could not write bindings (read-only?)");
    }
    free(out);
    free(buf);
    return ok;
}

// The mod used to "brake" by pressing S. In the game's bindings S is
// @GENERIC.MOVE_BACK, so every slow-down also asked the horse to walk backwards.
// @GENERIC.BRAKE is a separate action (Input 29 = Left Ctrl on this machine).
static void setupBrakeBinding() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%sgabindings.xml", g_userDir);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 4 * 1024 * 1024) { fclose(f); return; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return; }
    size_t got = fread(buf, 1, (size_t)sz, f); fclose(f);
    buf[got] = 0;
    char *blk = strstr(buf, "@GENERIC.BRAKE");
    if (blk) {
        char *end = strstr(blk, "</DigitalGameAction>");
        char *prim = strstr(blk, "MKb_Primary");
        if (end && prim && prim < end) {
            char *inp = strstr(prim, "Input=\"");
            if (inp && inp < end) {
                int v = atoi(inp + 7);
                if (v > 0) g_brakeDik = (WORD)v;
            }
        }
    }
    char *bm = strstr(buf, "@GENERIC.MOVE_BACK");
    if (bm) {
        char *end = strstr(bm, "</DigitalGameAction>");
        char *prim = strstr(bm, "MKb_Primary");
        if (end && prim && prim < end) {
            char *inp = strstr(prim, "Input=\"");
            if (inp && inp < end) {
                int v = atoi(inp + 7);
                if (v > 0) g_backDik = (WORD)v;
            }
        }
    }
    LOG("keys: brake=DIK %u, move-back=DIK %u (from gabindings.xml)", (unsigned)g_brakeDik, (unsigned)g_backDik);
    free(buf);
}

static void tapSpur() {
    if (!g_tapReady) return;
    if (!focused()) return;        // this is the one that typed j into other windows
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = (WORD)(g_tapDik & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (g_tapDik & 0x80) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    SendInput(1, &in, sizeof(INPUT));
    g_tapDown = true;
    g_tapAt = GetTickCount();
}

// A zero-length press (down+up in one batch) is invisible to a game polling the
// keyboard each frame, which is why the earlier tap attempt looked like nothing
// happened. Hold it for ~50 ms instead.
static void tapReleaseIfDue() {
    if (!g_tapDown) return;
    if (GetTickCount() - g_tapAt < 50) return;
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = (WORD)(g_tapDik & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
    if (g_tapDik & 0x80) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    SendInput(1, &in, sizeof(INPUT));
    g_tapDown = false;
}

// ---- state -----------------------------------------------------------------
struct Ride {
    int      slot = 0, player = 0, mount = 0;
    bool     valid = false, riding = false;
    unsigned gait = 0;
};

static bool actorValid(int a) { return a != 0 && callU(N_IS_ACTOR_VALID, a) != 0; }

static Ride g_ride;

static Ride sample() {
    Ride r;
    r.slot   = callI(N_GET_LOCAL_SLOT);
    if (r.slot < 0) r.slot = 0;          // singleplayer: slot -1 makes every query lie
    r.player = callI(N_GET_PLAYER_ACTOR, r.slot);
    r.valid  = actorValid(r.player);
    if (!r.valid) return r;

    int m = callI(N_GET_MOUNT, r.player);
    bool horseMount = m && actorValid(m) && callU(N_IS_ACTOR_HORSE, m) != 0;
    if (!horseMount) {
        // Some builds lag the mount handle during mount/dismount transitions.
        // Fall back to the riding flags only to keep "riding" honest, never to
        // invent a mount id (a zero handle must never reach a native).
        bool saddle = callU(N_IS_ACTOR_RIDING_SADDLE, r.player) != 0;
        bool mounted = callU(N_IS_ACTOR_MOUNTED, r.player) != 0;
        if (saddle && mounted) {
            int again = callI(N_GET_MOUNT, r.player);
            if (again && actorValid(again) && callU(N_IS_ACTOR_HORSE, again) != 0) m = again;
            else return r;                      // riding-ish but no usable handle
        } else {
            return r;
        }
    }
    r.mount  = m;
    r.riding = true;
    r.gait   = (unsigned)callI(N_GET_ACTOR_GAIT_TYPE, m);
    return r;
}

static int   g_followState = 0;       // 0 idle, 1 following
static int   g_followThrottle = 0;    // -1 brake, 0 hold, 1 normal, 2 push

static unsigned readGait();     // defined in the spur section

static int   g_cadence = 420;          // current rhythm, tightened by the controller

// ---- rhythm learner ---------------------------------------------------------
// Each candidate press interval is an arm. After every press we measure how much
// speed it bought and how much stamina it spent, score the arm with
//     reward = speed gained - stamina spent * cost
// and pick the next arm with UCB1 (exploit the best, sometimes explore). This
// learns the best rhythm for the horse you are actually on, including the point
// where presses get merged by DoubleSpurThresh and stop paying.
struct Arm { int ms; float score; int tries; };

static Arm   g_arms[] = {
    { 520, 0.f, 0 }, { 460, 0.f, 0 }, { 420, 0.f, 0 },
    { 380, 0.f, 0 }, { 340, 0.f, 0 }, { 300, 0.f, 0 },
};
static const int ARM_COUNT = (int)(sizeof(g_arms) / sizeof(g_arms[0]));
static int   g_arm = 2;                // start at 420 ms
static int   g_armTotal = 0;
static float g_staminaCost = 6.f;      // how much a unit of stamina is worth in m/s

static void armsLoad() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%sSteadyRein.learn", g_modDir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    int ms, tries, read = 0; float score;
    while (fscanf(f, "%d %f %d", &ms, &score, &tries) == 3) {
        for (int i = 0; i < ARM_COUNT; i++)
            if (g_arms[i].ms == ms) { g_arms[i].score = score; g_arms[i].tries = tries; read++; }
    }
    fclose(f);
    LOG("learner: loaded %d arm records", read);
}

static void armsSave() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%sSteadyRein.learn", g_modDir);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < ARM_COUNT; i++)
        fprintf(f, "%d %.4f %d\n", g_arms[i].ms, g_arms[i].score, g_arms[i].tries);
    fclose(f);
}

static int armChoose() {
    int best = 0;
    float bestVal = -1e9f;
    for (int i = 0; i < ARM_COUNT; i++) {
        if (g_arms[i].tries == 0) return i;                 // try each arm once first
        float bonus = 0.6f * sqrtf(logf((float)g_armTotal + 1.f) / (float)g_arms[i].tries);
        float val = g_arms[i].score + bonus;
        if (val > bestVal) { bestVal = val; best = i; }
    }
    return best;
}

static void armScore(float reward) {
    Arm &a = g_arms[g_arm];
    a.tries++;
    a.score = a.score + (reward - a.score) / (float)a.tries;   // running mean
    g_armTotal++;
    g_arm = armChoose();
    g_cadence = g_arms[g_arm].ms;
    if ((g_armTotal & 7) == 0) armsSave();
}

// ---- F11 argument sweep ------------------------------------------------------
// ACTOR_POP_NEXT_GAIT takes two undocumented arguments. Rather than guess, we
// fire each plausible combination once, 700 ms apart, and record whether the
// gait actually moved. Also probes SET_MAX_GAIT and the absolute speed setter.
static int   g_sweepStep = -1;
static DWORD g_sweepAt = 0;
static int   g_sweepBase = 0;

static const int SWEEP_COUNT = 10;

static void sweepFire(int step) {
    g_sweepBase = (int)readGait();
    switch (step) {
        case 0: LOG("sweep %d: POP(0,0) from gait %d", step, g_sweepBase);
                callV(N_ACTOR_POP_NEXT_GAIT, g_ride.mount, 0, 0); break;
        case 1: LOG("sweep %d: POP(1,0) from gait %d", step, g_sweepBase);
                callV(N_ACTOR_POP_NEXT_GAIT, g_ride.mount, 1, 0); break;
        case 2: LOG("sweep %d: POP(0,1) from gait %d", step, g_sweepBase);
                callV(N_ACTOR_POP_NEXT_GAIT, g_ride.mount, 0, 1); break;
        case 3: LOG("sweep %d: POP(1,1) from gait %d", step, g_sweepBase);
                callV(N_ACTOR_POP_NEXT_GAIT, g_ride.mount, 1, 1); break;
        case 4: LOG("sweep %d: POP(2,0) from gait %d", step, g_sweepBase);
                callV(N_ACTOR_POP_NEXT_GAIT, g_ride.mount, 2, 0); break;
        case 5: LOG("sweep %d: SIM(0,0,0) from gait %d", step, g_sweepBase);
                callV(N_SIMULATE_PLAYER_INPUT_GAIT, g_ride.mount, 0, 0, 0); break;
        case 6: LOG("sweep %d: SIM(1000,0,0) from gait %d", step, g_sweepBase);
                callV(N_SIMULATE_PLAYER_INPUT_GAIT, g_ride.mount, 1000, 0, 0); break;
        case 7: LOG("sweep %d: SIM(1000,1,0) from gait %d", step, g_sweepBase);
                callV(N_SIMULATE_PLAYER_INPUT_GAIT, g_ride.mount, 1000, 1, 0); break;
        case 8: { int r = callI(N_ACTOR_SET_MAX_GAIT, g_ride.mount, 4);
                  LOG("sweep %d: SET_MAX_GAIT(4) -> %d, gait now %u", step, r, readGait()); break; }
        case 9: callV(N_SET_ACTOR_MAX_SPEED_ABS, g_ride.mount, 30.f);
                LOG("sweep %d: SET_MAX_SPEED_ABS(30) from gait %d", step, g_sweepBase); break;
        default: break;
    }
    g_sweepAt = GetTickCount() + 700;
}

static void sweepTick() {
    if (g_sweepStep < 0) return;
    if (g_sweepAt == 0) { sweepFire(g_sweepStep); return; }
    if (GetTickCount() < g_sweepAt) return;

    int now = (int)readGait();
    LOG("sweep %d: result gait %d -> %d  %s", g_sweepStep, g_sweepBase, now,
        now != g_sweepBase ? "CLIMBED" : "no change");
    g_sweepAt = 0;
    if (++g_sweepStep >= SWEEP_COUNT) {
        g_sweepStep = -1;
        callV(N_RESET_ACTOR_GAITS, g_ride.mount, "");
        callV(N_CLEAR_ACTOR_MAX_SPEED, g_ride.mount);
        LOG("sweep: done (gaits and max speed restored)");
    }
}

// Name lookup feeds candidate ranking, which runs before the nav block defines it.
static void fetchName(int actor, char *out, size_t n, bool *ambient = nullptr);
static char g_candName[64] = "";
static int  g_candNameFor = 0;

// ---- world scan -------------------------------------------------------------
enum { MAXA = 8192 };
static int   g_actors[MAXA];
static int   g_actorCount = 0;
static int   g_candidate = 0;
static float g_uiAlpha = 0.f;
static DWORD g_uiAt = 0;
static int   g_crowd = 0;
static int   g_scanHorses = 0;
static int   g_scanRiders = 0;
static float g_scanNearestD = -1.f;
static int   g_rejSelf = 0, g_rejInvalid = 0, g_rejDead = 0, g_rejRange = 0;
static int   g_riderNear = 0;      // closest valid rider, whatever the filters say
static float g_riderNearD = 1e9f;
static DWORD g_scanAt = 0;

static bool actorXY(int a, float &x, float &y);
static void actorVel(int a, float &vx, float &vy);

static void scanWorld(bool force) {
    if (!pWorldActors) return;
    DWORD now = GetTickCount();
    if (!force && now - g_scanAt < 800) return;
    g_scanAt = now;

    int incumbent = g_candidate;          // snapshot BEFORE anything resets it

    int n = pWorldActors(g_actors, MAXA);
    if (n > MAXA) n = MAXA;               // clamp, never discard
    g_actorCount = (n > 0) ? n : 0;
    g_candidate = 0;
    g_crowd = 0;
    g_scanHorses = 0;
    g_scanRiders = 0;
    g_scanNearestD = -1.f;
    g_rejSelf = g_rejInvalid = g_rejDead = g_rejRange = 0;
    g_riderNear = 0;
    g_riderNearD = 1e9f;
    if (!g_actorCount || !g_ride.valid) return;

    OutBuf here{};
    callV(N_GET_POSITION, g_ride.player, &here);
    const float px = here.f(0), py = here.f(2), pz = here.f(1);
    const float range2 = cfg.followRange * cfg.followRange;
    const float keep2  = (cfg.followRange * 1.15f) * (cfg.followRange * 1.15f);
    const float crowd2 = (float)cfg.crowdRadius * (float)cfg.crowdRadius;

    // If we already have a target that is still in range, it must be beaten by
    // ~20% to be replaced - otherwise the name and prompt flip between riders.
    float dStrict = range2, dAny = range2;
    if (incumbent && actorValid(incumbent)) {
        float ix, iy;
        if (actorXY(incumbent, ix, iy)) {
            float incD2 = (ix - px) * (ix - px) + (iy - py) * (iy - py);
            if (incD2 <= keep2) {
                dStrict = incD2 * 0.64f;
                dAny    = incD2 * 0.64f;
            }
        }
    }

    int bestStrict = 0, bestAny = 0;
    char bestStrictName[64] = "", bestAnyName[64] = "";

    for (int i = 0; i < g_actorCount; i++) {
        int a = g_actors[i];
        if (!a || a == g_ride.player || a == g_ride.mount) continue;
        if (!actorValid(a)) { g_rejInvalid++; continue; }

        OutBuf at{};
        callV(N_GET_POSITION, a, &at);
        float dx = at.f(0) - px, dy = at.f(2) - py, dz = at.f(1) - pz;
        float d2 = dx * dx + dy * dy + dz * dz;

        if (d2 <= crowd2) g_crowd++;
        if (d2 > range2) { g_rejRange++; continue; }

        bool horse = callU(N_IS_ACTOR_HORSE, a) != 0;
        if (horse) g_scanHorses++;

        // A rider is whatever has a rider - the "is this a horse" test is only
        // logging, because a false negative there silently emptied the list.
        int rider = callI(N_GET_RIDER, a);
        if (!rider) continue;
        if (rider == g_ride.player) { g_rejSelf++; continue; }
        if (!actorValid(rider)) { g_rejInvalid++; continue; }
        g_scanRiders++;

        float hd = sqrtf(dx * dx + dy * dy);
        if (g_scanNearestD < 0.f || hd < g_scanNearestD) g_scanNearestD = hd;
        if (d2 < g_riderNearD) { g_riderNearD = d2; g_riderNear = rider; }

        // preferences, not vetoes: a stationary or grumpy rider is still offered
        // if nobody better is around
        float rvx, rvy; actorVel(a, rvx, rvy);
        bool movingOk = !cfg.onlyCompanions || (sqrtf(rvx * rvx + rvy * rvy) > 1.5f);
        bool hostileOk = !cfg.onlyCompanions || (callI(N_AI_IS_HOSTILE_OR_ENEMY, rider, g_ride.player) == 0);

        // A rider the player actually knows ("bonnie_macfarlane") outranks a
        // nameless traveller standing closer, so G does not grab passing traffic.
        char nm[64]; bool amb = false;
        fetchName(rider, nm, sizeof nm, &amb);
        float score = amb ? d2 * 3.0f : d2;

        if (score < dAny) { dAny = score; bestAny = rider; copyStr(bestAnyName, sizeof bestAnyName, nm); }
        if (movingOk && hostileOk && score < dStrict) {
            dStrict = score; bestStrict = rider;
            copyStr(bestStrictName, sizeof bestStrictName, nm);
        }
    }

    // With OnlyCompanions on, only a moving, non-hostile rider in range is offered.
    // When nobody qualifies the candidate is cleared, so the UI hides completely
    // instead of showing a stale name (the old incumbent fallback kept it alive
    // forever, even after the rider left the range).
    int chosen = bestStrict ? bestStrict : (cfg.onlyCompanions ? 0 : bestAny);
    const char *chosenName = bestStrict ? bestStrictName : (cfg.onlyCompanions ? "" : bestAnyName);
    g_candidate = chosen;
    g_candNameFor = chosen;
    copyStr(g_candName, sizeof g_candName, (chosen && chosenName[0]) ? chosenName : "companion");

    static DWORD lastScanLog = 0;
    if (GetTickCount() - lastScanLog > 3000) {
        lastScanLog = GetTickCount();
        LOG("scan: actors=%d horses=%d riders=%d candidate=%d nearest=%.1fm range=%.0f",
            g_actorCount, g_scanHorses, g_scanRiders, g_candidate, g_scanNearestD, cfg.followRange);
    }
}


// ---- spur + rhythm learner --------------------------------------------------
static DWORD g_lastStateLog = 0;
static int   g_spurCount = 0;
static int   g_helpShown = 0;
static bool  g_optionHandlesHold = false;
static bool  g_forceSpur = false;      // F9: press with no key held, for testing
static bool  g_cruise = false;         // mod has the reins
static bool  g_resting = false;        // stamina governor easing off
static float g_fresh = 0.f, g_maxFresh = 0.f;
static bool  g_cruisePrev = false;
static bool  g_followPrev = false;
static bool  g_drawTest = false;
static bool  g_probed = false;
static bool  g_nativePrev = false;
static int   g_notRidingTicks = 0;
static bool  g_tapWarned = false;

static DWORD g_nextPress = 0;          // absolute time of the next press
static float g_drift = 0.f;            // smoothed timing drift, so it wanders instead of jittering
static bool  g_seeded = false;
static float g_heading = 0.f, g_yawRate = 0.f;
static DWORD g_headingAt = 0;
static DWORD g_boostUntil = 0;
static bool  g_wasTurning = false;
static bool  g_windowHadTurn = false;
static bool  g_windowCoasted = false;

// ---- rider state ------------------------------------------------------------
// A rider is not a controller. Over tens of seconds their attention and effort
// wander, they push a tiring horse less, they get on a horse that is dropping
// back, and occasionally they just let it run. All of that lives here, and it is
// driven by a seeded random walk so no two rides repeat.
static float g_workRate = 1.0f;          // 0.85 .. 1.15, slow moving
static DWORD g_workAt = 0;
static float g_avgSpeed = 0.f;
static float g_speedNow = 0.f;   // last measured speed, for the interval model
static DWORD g_coastUntil = 0;

static void updateRider(DWORD nowTick, float speed, float fresh) {
    // mood drifts every few seconds and is pulled gently back to normal
    if (nowTick - g_workAt > 2500) {
        g_workAt = nowTick;
        float r = ((float)(rand() % 2001) - 1000.f) / 1000.f;
        g_workRate += r * ((float)cfg.workRatePct / 100.f) * 0.25f;
        g_workRate += (1.0f - g_workRate) * 0.18f;
        if (g_workRate < 1.f - cfg.workRatePct / 100.f) g_workRate = 1.f - cfg.workRatePct / 100.f;
        if (g_workRate > 1.f + cfg.workRatePct / 100.f) g_workRate = 1.f + cfg.workRatePct / 100.f;
    }
    // rolling average of speed, so "slower than usual" is relative not absolute
    if (g_avgSpeed <= 0.01f) g_avgSpeed = speed;
    else g_avgSpeed = g_avgSpeed * 0.97f + speed * 0.03f;
}

// Chance to simply let the horse run for a moment instead of driving it.
static void maybeCoast(DWORD nowTick, float speed) {
    if (g_followState) return;          // follow has its own speed plan; no random pauses
    if (cfg.coastPct <= 0) return;
    if (nowTick < g_coastUntil) return;
    if (speed < 4.f) return;                       // only when actually moving well
    if ((rand() % 100) >= cfg.coastPct) return;
    DWORD duration = 700 + (DWORD)(rand() % 1200);
    g_coastUntil = nowTick + duration;
    g_windowCoasted = true;
    LOG("rider: letting the horse run for %lums", duration);
}
static int   g_pressesInArm = 0;       // presses spent on the current arm
static float g_armStartSpeed = 0.f;
static float g_armStartFresh = 0.f;

static unsigned readGait() { return (unsigned)callI(N_GET_ACTOR_GAIT_TYPE, g_ride.mount); }
static float readSpeed() {
    OutBuf v{};
    callV(N_GET_ACTOR_VELOCITY, g_ride.mount, &v);
    return std::sqrt(v.f(0) * v.f(0) + v.f(1) * v.f(1) + v.f(2) * v.f(2));
}

// How hard are we actually turning? Derived from the direction the horse is
// travelling, not from input, so it works for keyboard, pad and scripted riding.

static float wrapPi(float a) {
    while (a >  3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- heading ----------------------------------------------------------------
// Velocity is not reliable for DIRECTION on this build. A horse that was visibly
// circling the rider reported a constant heading - which is why corner assist logged
// yaw=0, the follower steered against a fixed bearing, and it rode away. Speed from
// velocity is fine (a magnitude does not care about its frame); heading has to come
// from where the actor actually moved, and position is world space.
struct Head {
    int   actor = 0;
    float x = 0.f, y = 0.f, h = 0.f;
    DWORD at = 0;
    bool  have = false;
};

static float trackHeading(Head &t, int actor, float x, float y, DWORD now) {
    if (!t.have || t.actor != actor) {
        t.actor = actor; t.x = x; t.y = y; t.at = now; t.have = true;
        float h = callF(N_GET_HEADING, actor);       // seed, then refined by movement
        if (h == h) {
            // Native heading is degrees CCW from the +f2 axis: probe showed motion
            // angle atan2(df2, df0) = native heading + 90 deg (+/- noise while
            // turning). Our heading convention is math atan2, so add the quarter.
            t.h = wrapPi(h * 0.0174532925f + 1.5707963f);
        }
        return t.h;
    }
    float dx = x - t.x, dy = y - t.y;
    if (dx * dx + dy * dy > 0.25f) {                 // a 0.5 m baseline: stable, responsive
        float h  = atan2f(dy, dx);
        t.h = wrapPi(t.h + wrapPi(h - t.h) * 0.6f);
        t.x = x; t.y = y; t.at = now;
    }
    return t.h;
}

static Head g_hMe, g_hLeader, g_hTurn;

static void updateTurn(DWORD nowTick) {
    if (!cfg.turnAssist) { g_yawRate = 0.f; return; }
    if (!g_ride.mount || !actorValid(g_ride.mount)) { g_yawRate *= 0.85f; return; }

    OutBuf v{};
    callV(N_GET_ACTOR_VELOCITY, g_ride.mount, &v);
    float sp = sqrtf(v.f(0) * v.f(0) + v.f(1) * v.f(1) + v.f(2) * v.f(2));
    if (sp < 1.0f) { g_yawRate *= 0.85f; return; }         // too slow for heading to mean anything

    OutBuf p{};
    callV(N_GET_POSITION, g_ride.mount, &p);
    DWORD prevAt = g_hTurn.at;
    float h = trackHeading(g_hTurn, g_ride.mount, p.f(0), p.f(2), nowTick);

    if (g_headingAt && g_hTurn.at != prevAt) {             // only when the heading moved
        float dt = (float)(g_hTurn.at - prevAt) / 1000.f;
        float yaw = fabsf(wrapPi(h - g_heading)) * 57.2958f / (dt + 0.001f);
        g_yawRate = g_yawRate * 0.65f + yaw * 0.35f;       // smooth it
    }
    g_heading = h;
    g_headingAt = nowTick;

    bool turning = g_yawRate > (float)cfg.turnYawRate;
    if (turning) {
        g_wasTurning = true;
        g_windowHadTurn = true;
    } else if (g_wasTurning) {
        g_wasTurning = false;
        g_boostUntil = nowTick + (DWORD)cfg.turnBoostMs;     // drive out of the corner
    }
}

// One evaluation window = the presses spent on one arm. Scoring on a window,
// rather than 500 ms after a single press, is what makes the learner work: at
// real press rates a per-press verify is always overwritten before it fires.
static void armBeginWindow() {
    g_armStartSpeed = readSpeed();
    g_armStartFresh = g_fresh;
    g_pressesInArm = 0;
}

// How long until the next press. A real rider is not a metronome: the gap drifts
// slowly (smoothed, not per-press noise), occasionally hesitates, and now and
// then takes a short breather before pushing on. Clamped so it never falls into
// the engine's double-press merge window.
static float g_timingDebt = 0.f;      // ms added by hesitations, repaid later

static DWORD nextInterval() {
    int base = g_cadence;
    if (!cfg.realism) {
        if (base < cfg.floorMs) base = cfg.floorMs;
        if (base > cfg.ceilMs)  base = cfg.ceilMs;
        return (DWORD)base;
    }

    // slow random walk: each press nudges the drift, it does not reset it
    float r = ((float)(rand() % 2001) - 1000.f) / 1000.f;      // -1..1
    g_drift = g_drift * 0.72f + r * (float)cfg.jitterMs;

    float iv = (float)base;
    if (g_followState) {
        // Gait steps are one press each and re-read every tick; this only spaces
        // them so one press has landed before the next is considered.
        iv = (g_followThrottle == 2) ? 240.f : 320.f;
    }

    // rider mood: a longer gap means less driving
    iv *= g_workRate;

    // a rider presses a fresh horse harder and a blown one less
    float f = g_fresh; if (f < 0.f) f = 0.f; if (f > 1.f) f = 1.f;
    iv *= (1.15f - 0.30f * f);

    // react to the horse dropping back or surging ahead of its own average
    if (g_avgSpeed > 2.f) {
        if (g_speedNow < g_avgSpeed * 0.90f) iv *= 0.92f;   // it is fading - push
        else if (g_speedNow > g_avgSpeed * 1.05f) iv *= 1.06f; // surging - ease
    }

    iv += g_drift;

    // Sit the horse down through a turn, then push it back up on the straight.
    if (cfg.turnAssist) {
        if (g_yawRate > (float)cfg.turnYawRate) {
            iv *= 1.f + (float)cfg.turnEasePct / 100.f;
        } else if (GetTickCount() < g_boostUntil) {
            iv *= 1.f - (float)cfg.turnBoostPct / 100.f;
        }
    }

    float borrowed = 0.f;
    if ((rand() % 100) < cfg.hesitationPct) borrowed += 90.f + (float)(rand() % 120);   // let up
    if ((rand() % 100) < cfg.restPct)       borrowed += 180.f + (float)(rand() % 200);  // breather
    iv += borrowed;
    g_timingDebt += borrowed;

    // Pay the time back over the next few presses. Without this the mean cadence
    // is always slower than the arm chosen, and the horse never gets to full gait.
    if (g_timingDebt > 0.f) {
        float repay = (g_timingDebt > 55.f) ? 55.f : g_timingDebt;
        iv -= repay;
        g_timingDebt -= repay;
    }

    if (iv < (float)cfg.floorMs) iv = (float)cfg.floorMs;
    if (iv > (float)cfg.ceilMs)  iv = (float)cfg.ceilMs;
    return (DWORD)iv;
}

static void spurPress() {
    if (!g_tapReady) {
        if (!g_tapWarned) {
            g_tapWarned = true;
            LOG("spur: no spare key is bound to Spur - cannot press. "
                "Set BindTapKey=1 and relaunch, or bind a secondary Spur key yourself.");
        }
        return;
    }
    tapSpur();
    g_spurCount++;
    g_pressesInArm++;

    float sp = readSpeed();
    LOG("press #%d gait=%u speed=%.2f stam=%.2f arm=%dms",
        g_spurCount, readGait(), sp, g_fresh, g_arms[g_arm].ms);

    if (g_pressesInArm >= cfg.evalPresses) {
        float dsp  = sp - g_armStartSpeed;
        float dsta = g_armStartFresh - g_fresh;
        if (dsta < 0.f) dsta = 0.f;

        // A corner, a slope or a collision is not the rhythm's fault. Discard the
        // window instead of teaching the learner something false about it.
        bool disturbed = (sp < 0.4f) || (dsp < -3.5f) || (dsp > 14.f) || g_windowHadTurn || g_windowCoasted;
        if (disturbed) {
            LOG("window discarded (terrain/collision/stop): speed %+.2f on arm %dms", dsp, g_arms[g_arm].ms);
            armBeginWindow();
            g_windowHadTurn = false;
            g_windowCoasted = false;
            g_nextPress = 0;
            return;
        }

        // Speed is the objective; stamina is a constraint. Penalising every press
        // taught the learner to hold a mid gait forever, which is the "never quite
        // full speed" feel. Only pay the stamina price once the horse is tired.
        bool blown = cfg.gateStamina && (g_fresh < cfg.lowStamina);
        float reward = dsp - (blown ? g_staminaCost * dsta : 0.f);
        int used = g_arms[g_arm].ms;
        armScore(reward);
        LOG("arm %dms scored %+.2f (speed %+.2f, stamina -%.2f) -> next %dms",
            used, reward, dsp, dsta, g_arms[g_arm].ms);
        armBeginWindow();
        g_windowHadTurn = false;
        g_windowCoasted = false;
        g_nextPress = 0;
    }
}
// ---- navigation -------------------------------------------------------------
//
// Following a rider across open country is a path problem, not a steering
// problem. RDR1 exposes no navmesh, so the follower uses the only path data the
// game really has: the ground the leader actually rode. Every follow records a
// breadcrumb trail of the leader's positions, and the horse tracks that trail
// with pure pursuit (aim at a point a speed-scaled distance further along the
// path) while planning its speed from the curvature ahead. Terrain is never
// guessed - if the leader could ride it, the follower can.

static const int TRAIL_MAX = 256;            // 256 x 0.8 m of remembered path
struct TrailPt { float x, y, z; };
static TrailPt g_tr[TRAIL_MAX];
static int     g_trN = 0;                    // points held
static int     g_trHead = 0;                 // ring index of the newest point

static TrailPt &trAt(int k) {                // k = 0 oldest .. g_trN-1 newest
    int i = g_trHead - (g_trN - 1) + k;
    i %= TRAIL_MAX;
    if (i < 0) i += TRAIL_MAX;
    return g_tr[i];
}
static void trReset() { g_trN = 0; g_trHead = 0; }

static void trPush(float x, float y, float z) {
    if (g_trN) {
        TrailPt &n = trAt(g_trN - 1);
        float dx = x - n.x, dy = y - n.y;
        if (dx * dx + dy * dy < 0.64f) return;    // one breadcrumb per 0.8 m
    }
    g_trHead = (g_trHead + 1) % TRAIL_MAX;
    g_tr[g_trHead].x = x;
    g_tr[g_trHead].y = y;
    g_tr[g_trHead].z = z;
    if (g_trN < TRAIL_MAX) g_trN++;
}

// Forget the path we have already ridden past, so a leader who doubles back
// cannot be matched against the older lap.
static void trDropTo(int k) {
    int drop = (k > 2) ? k - 2 : 0;              // keep two points of history
    if (drop <= 0 || drop >= g_trN) return;
    g_trN -= drop;
}

static int   g_followLeader  = 0;
static int   g_leaderMount   = 0;
static float g_leaderHeading = 0.f;
static float g_ourHeading    = 0.f;
static DWORD g_leaderMovedT  = 0;
static float g_sideSign      = 1.f;          // +1 = one shoulder, -1 = the other
static float g_offDist       = 3.8f, g_offLat = 0.9f;
static WORD  g_steerHeld     = 0;
static int   g_steerDir      = 0;            // key we want to hold, before sign
static bool  g_followCoast   = false;
static bool  g_followWantSpeed = false;
static bool  g_brakeDown     = false;
static DWORD g_brakeUntil    = 0;
static DWORD g_lastBrakeLog  = 0;
static DWORD g_followStart   = 0;
static int   g_nameFor       = 0;
static char  g_name[64]      = "companion";
static DWORD g_holdAt        = 0;
static DWORD g_logicAt       = 0;             // 30 Hz gate for learning and scanning
static DWORD g_rejectAt      = 0;             // debounce after a rejected press
static bool  g_holdLatch     = false;
static int   g_holdTarget    = 0;

// stuck watchdog
static DWORD g_stuckSince   = 0;
static DWORD g_recoverUntil = 0;
static bool  g_recoverBack  = false;
static int   g_recoveries   = 0;

// measured turn rate, taken from the mount's own velocity
static float g_measuredYaw  = 0.f;
static float g_yawSigned    = 0.f;      // rad/s, + = heading increasing
static DWORD g_yawAt        = 0;

static void injectDik(WORD dik, bool down) {
    if (down && !focused()) return;          // never type into another window
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = (WORD)(dik & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE;
    if (dik & 0x80) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    if (!down)      in.ki.dwFlags |= KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(INPUT));
}

static void steerSet(int dir) {          // +1 = more heading, -1 = less
    WORD want = (dir > 0) ? 0x1E : (dir < 0 ? 0x20 : 0);   // DIK_A / DIK_D
    if (want == g_steerHeld) return;
    if (g_steerHeld) injectDik(g_steerHeld, false);
    if (want)        injectDik(want, true);
    g_steerHeld = want;
}


static bool actorXY(int a, float &x, float &y) {
    if (!actorValid(a)) return false;
    OutBuf p{};
    callV(N_GET_POSITION, a, &p);
    // Probe 2026-12-14 (910 lines): f(1) is 0.00 for every actor while f(0) and
    // f(2) carry the motion, and motion-atan2(f2,f0) tracks native heading + 90.
    // The horizontal plane is (f0, f2); f1 is not the north-south axis.
    x = p.f(0); y = p.f(2);
    return !(x == 0.f && y == 0.f);           // (0,0) means the read failed
}
static bool actorXYZ(int a, float &x, float &y, float &z) {
    if (!actorValid(a)) return false;
    OutBuf p{};
    callV(N_GET_POSITION, a, &p);
    x = p.f(0); y = p.f(2); z = p.f(1);
    return !(x == 0.f && y == 0.f);
}
static void actorVel(int a, float &vx, float &vy) {
    vx = vy = 0.f;
    if (!actorValid(a)) return;
    OutBuf v{};
    callV(N_GET_ACTOR_VELOCITY, a, &v);
    vx = v.f(0); vy = v.f(2);
}

// ---- steering sign ----------------------------------------------------------
// Measured from the playtest log, twice and consistently:
//   steer=-1 (D) took err from -3.14 to -0.15   (heading fell, err rose)
//   steer=+1 (A) took err from +3.14 to +0.03   (heading rose, err fell)
// So A increases our heading and D decreases it: err > 0 -> A. The old runtime
// calibration was unreliable (one run dH=0, another impossible -1.87 rad/0.38 s)
// and its auto-invert flipped the CORRECT sign mid-ride, sending the horse away.
// If a different build disagrees, set SteerInvert=1 in the ini.
static int g_steerSign = 1;

// ---- router -----------------------------------------------------------------
// The recorded route is a polyline, so "where do I get on it" is a real question:
// the nearest point is not always the cheapest one. Entering costs the ride to get
// there plus the route left to ride, and we take the minimum - the same snap-to-
// road a sat-nav does. This is what stops the follower joining the wrong end of a
// track the leader has already doubled back along.

static float g_back[TRAIL_MAX];       // metres left to ride from index i to the end
static int   g_entryIdx = 0;
static int   g_nearIdx  = 0;          // nearest route point to us (valid after routePrepare)
static int   g_baseIdx  = 0;          // first valid g_back[] index
static float g_routeDist = -1.f;      // metres to travel from here to the leader
static float g_offRoute  = 1e9f;      // metres from us to the route we want
static bool  g_followDriving = false; // the driver is actually holding the reins
static int   g_followGait = 2;        // gait the speed plan is asking for (1..4)
static float g_lastZ = 0.f, g_vz = 0.f;
static DWORD g_lastZAt = 0;

// Obstacles this session has already proved are there. No collision query exists,
// so the only terrain knowledge available is what the horse has bumped into.
struct Hazard { float x, y, r; };
static Hazard g_haz[16];
static int    g_hazN = 0;

static void hazAdd(float x, float y) {
    for (int i = 0; i < g_hazN; i++) {
        float dx = g_haz[i].x - x, dy = g_haz[i].y - y;
        if (dx * dx + dy * dy < 25.f) return;             // already known
    }
    if (g_hazN >= 16) {
        memmove(&g_haz[0], &g_haz[1], sizeof(Hazard) * 15);
        g_hazN = 15;
    }
    g_haz[g_hazN].x = x; g_haz[g_hazN].y = y; g_haz[g_hazN].r = 3.5f;
    g_hazN++;
    LOG("nav: obstacle remembered at %.0f,%.0f (%d known)", x, y, g_hazN);
}

static void routePrepare(float px, float py) {
    g_routeDist = -1.f;
    g_offRoute  = 1e9f;
    g_entryIdx  = 0;
    g_nearIdx   = -1;
    g_baseIdx   = 0;
    if (g_trN < 4) return;

    // drop the path we have already ridden past, so a doubled-back leader cannot
    // be matched against the older lap
    int n0 = 0;
    float best = 1e18f;
    for (int i = 0; i < g_trN; i++) {
        float dx = trAt(i).x - px, dy = trAt(i).y - py;
        float d2 = dx * dx + dy * dy;
        if (d2 < best) { best = d2; n0 = i; }
    }
    // Keep ~32 m of history behind us; dropping to 2 points collapsed the route
    // to nothing whenever we were close to the leader (log: trail=3, off=1e9).
    const int KEEP = 40;
    if (n0 > KEEP) { trDropTo(n0 - KEEP + 2); n0 = KEEP; }
    int base = (n0 > 2) ? n0 - 2 : 0;
    g_nearIdx = n0;
    g_baseIdx = base;
    g_back[g_trN - 1] = 0.f;
    for (int i = g_trN - 2; i >= base; i--) {
        float dx = trAt(i + 1).x - trAt(i).x, dy = trAt(i + 1).y - trAt(i).y;
        g_back[i] = g_back[i + 1] + sqrtf(dx * dx + dy * dy);
    }

    float bestCost = 1e18f;
    for (int i = base; i < g_trN; i++) {
        float dx = trAt(i).x - px, dy = trAt(i).y - py;
        float d    = sqrtf(dx * dx + dy * dy);
        float cost = d + g_back[i];
        if (cost < bestCost) { bestCost = cost; g_entryIdx = i; g_offRoute = d; }
    }
    g_routeDist = bestCost;
}

// The slot behind the leader, measured ALONG the leader's route: arc distance
// offDist back from the leader. A point defined only by the leader's heading
// swings around them on every turn; this one always sits on the track they rode.
static bool stationOnRoute(float &sx, float &sy) {
    if (g_trN < 2) return false;
    for (int i = g_trN - 2; i >= g_baseIdx; i--) {
        if (g_back[i] >= g_offDist && g_back[i + 1] <= g_offDist) {
            float span = g_back[i] - g_back[i + 1];
            float t = (span > 1e-4f) ? (g_back[i] - g_offDist) / span : 0.f;
            TrailPt &a = trAt(i), &b = trAt(i + 1);
            sx = a.x + (b.x - a.x) * t;
            sy = a.y + (b.y - a.y) * t;
            return true;
        }
    }
    return false;
}

// Aim point `lookahead` metres further along the route from the entry, plus the
// curvature of the next 10 m so the speed plan can slow into a bend and drive out.
static bool trailAim(float px, float py, float lookahead, float &ax, float &ay, float &kappa, float &slope) {
    if (g_trN < 5) return false;

    kappa = 0.f;
    slope = 0.f;
    float acc = 0.f, turn = 0.f, span = 0.f, lastH = 0.f, rise = 0.f, run = 0.f;
    bool haveH = false;
    ax = trAt(g_trN - 1).x;
    ay = trAt(g_trN - 1).y;

    for (int i = g_entryIdx; i < g_trN - 1; i++) {
        TrailPt &a = trAt(i);
        TrailPt &b = trAt(i + 1);
        float dx = b.x - a.x, dy = b.y - a.y;
        float len = sqrtf(dx * dx + dy * dy);
        if (len < 0.001f) continue;

        float h = atan2f(dy, dx);
        if (haveH && span < 10.f) { turn += fabsf(wrapPi(h - lastH)); span += len; }
        if (run < 10.f) { rise += (b.z - a.z); run += len; }
        lastH = h; haveH = true;

        ax = b.x; ay = b.y;
        if (acc + len >= lookahead) {
            float t = (lookahead - acc) / len;
            if (t < 0.f) t = 0.f; else if (t > 1.f) t = 1.f;
            ax = a.x + dx * t;
            ay = a.y + dy * t;
            break;
        }
        acc += len;
    }
    // rad of heading change per metre: the tighter the bend, the lower the speed
    if (span > 1.f) kappa = turn / span;
    if (run > 1.f) slope = rise / run;            // + uphill, - downhill
    (void)px; (void)py;
    return true;
}

// True only when the PLAYER is steering. GetAsyncKeyState also reports the mods own
// injected keys, so a key we are holding is not evidence of a human hand - reading
// it as one is what made the driver stop steering after its first correction.
static bool playerSteering() {
    if (!g_steerHeld && ((GetAsyncKeyState('A') & 0x8000) || (GetAsyncKeyState('D') & 0x8000)))
        return true;
    if (!g_brakeDown && (GetAsyncKeyState('S') & 0x8000))
        return true;
    return false;
}
// ---- keys -------------------------------------------------------------------
static bool g_wHeld = false;

// Riding needs forward input. The spur only raises a gait; without W the horse
// stands still - which is exactly what the first playtest logged (thr=2, sp=0.1).
static void holdForward(bool want) {
    if (want && !focused()) want = false;
    if (want && (GetAsyncKeyState('W') & 0x8000)) return;   // player already riding
    if (want == g_wHeld) return;
    injectDik(0x11, want);                                  // DIK_W
    g_wHeld = want;
}

// Release everything we are holding. Called from followEnd and every early return,
// so an injected key can never outlive the state that justified it.
static void releaseInjected() {
    steerSet(0);
    g_steerDir = 0;
    holdForward(false);
    if (g_brakeDown) { injectDik(g_brakeDik, false); g_brakeDown = false; }
    if (g_recoverBack) { injectDik(g_backDik, false); g_recoverBack = false; }
    if (g_tapDown && g_tapReady) {
        INPUT up = {};
        up.type = INPUT_KEYBOARD;
        up.ki.wScan = (WORD)(g_tapDik & 0xFF);
        up.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        if (g_tapDik & 0x80) up.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        SendInput(1, &up, sizeof(INPUT));
        g_tapDown = false;
    }
}

static void brakeReleaseIfDue(DWORD now) {
    if (g_brakeDown && now >= g_brakeUntil) {
        injectDik(g_brakeDik, false);
        g_brakeDown = false;
    }
}

// Bend away from things ahead. `leaderMount` is excluded - it is directly in front
// of us by design, and including it made the follower weave. Returns a heading
// bias; the sign is "away from the obstacle in angle space".
static float avoidBend(float px, float py, float heading, int leaderMount) {
    if (!cfg.followAvoid || !pWorldActors) return 0.f;
    float kx = cosf(heading), ky = sinf(heading);
    float push = 0.f;
    for (int i = 0; i < g_actorCount; i++) {
        int a = g_actors[i];
        if (!a || a == g_ride.player || a == g_ride.mount || a == leaderMount) continue;
        if (!actorValid(a)) continue;
        float ax, ay;
        if (!actorXY(a, ax, ay)) continue;
        float dx = ax - px, dy = ay - py;
        float d = sqrtf(dx * dx + dy * dy);
        if (d < 1.0f || d > 12.f) continue;

        float ahead = (dx * kx + dy * ky) / d;
        if (ahead < 0.60f) continue;              // behind or beside: not a problem
        float lateral = dx * ky - dy * kx;        // + = obstacle counter-clockwise
        if (fabsf(lateral) < 0.9f) continue;      // dead ahead: steering cannot help

        float urgency = (12.f - d) / 12.f;
        push += (lateral > 0.f ? -1.f : 1.f) * 0.30f * urgency;   // steer the other way
    }
    // Things this session has already proved are there, weighted harder than a
    // passing rider: a rock does not get out of the way.
    for (int i = 0; i < g_hazN; i++) {
        float dx = g_haz[i].x - px, dy = g_haz[i].y - py;
        float d = sqrtf(dx * dx + dy * dy);
        if (d < 0.5f || d > 14.f) continue;
        float ahead = (dx * kx + dy * ky) / d;
        if (ahead < 0.20f) continue;
        float lateral = dx * ky - dy * kx;
        float urgency = (14.f - d) / 14.f;
        push += (lateral > 0.f ? -1.f : 1.f) * 0.55f * urgency;
    }
    return clampf(push, -0.45f, 0.45f);
}

static void followEnd(const char *why) {
    if (g_followState) LOG("follow: stop (%s)", why);
    g_followState = 0;
    g_followDriving = false;
    g_followLeader = 0;
    g_followWantSpeed = false;
    g_followCoast = false;
    releaseInjected();
    g_followThrottle = 0;
    g_holdAt = 0;
    g_holdTarget = 0;
    g_stuckSince = 0;
    g_recoverUntil = 0;
    g_recoveries = 0;
    trReset();
    g_nameFor = 0;                       // do not recycle a dead rider's name
    copyStr(g_name, sizeof g_name, "companion");
}

// GET_ACTOR_NAME returns things like "ranchhand_01_02" or "bonnie macfarlane".
// Make them presentable: underscores to spaces, drop trailing numeric variants,
// title-case.
static void prettyName(const char *in, char *out, size_t n) {
    char buf[96];
    strncpy_s(buf, sizeof buf, in, _TRUNCATE);

    for (char *c = buf; *c; ++c) if (*c == '_') *c = ' ';

    // strip trailing digits, attached or not: "trafrider0029" -> "trafrider"
    size_t dl = strlen(buf);
    while (dl > 0 && (buf[dl - 1] == ' ' || (buf[dl - 1] >= '0' && buf[dl - 1] <= '9'))) buf[--dl] = 0;

    // ambient peds are named by archetype; present them as people, not files
    struct { const char *key; const char *label; } aliases[] = {
        { "trafrider", "Traveller" }, { "traveller", "Traveller" },
        { "ranchhand", "Ranch hand" }, { "lawman",    "Lawman"  },
        { "cop",       "Lawman"     }, { "soldier",   "Soldier" },
        { "prisoner",  "Prisoner"   }, { "bandito",   "Bandit"  },
        { "zombie",    "Undead"     }, { "stranger",  "Stranger" },
    };
    for (int i = 0; i < (int)(sizeof aliases / sizeof aliases[0]); i++) {
        if (strstr(buf, aliases[i].key)) { copyStr(out, n, aliases[i].label); return; }
    }

    // strip a trailing set of numeric tokens, e.g. " 01 02"
    size_t len = strlen(buf);
    while (len > 0) {
        size_t j = len;
        while (j > 0 && buf[j - 1] == ' ') j--;
        size_t k = j;
        while (k > 0 && ((buf[k - 1] >= '0' && buf[k - 1] <= '9') || buf[k - 1] == ' ')) k--;
        if (k == j) break;                 // no trailing digits
        if (k > 0 && buf[k - 1] != ' ') break;
        buf[k] = 0;
        len = k;
    }
    while (len > 0 && buf[len - 1] == ' ') buf[--len] = 0;

    bool start = true;
    for (char *c = buf; *c; ++c) {
        if (*c == ' ') { start = true; continue; }
        if (start && *c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        else if (!start && *c >= 'A' && *c <= 'Z') *c = (char)(*c - 'A' + 'a');
        start = false;
    }
    if (!buf[0]) { copyStr(out, n, "companion"); return; }
    copyStr(out, n, buf);
}

// An ambient archetype is not a name: "trafrider0063" is roadside traffic, not
// somebody's companion. Used to rank candidates, never to veto them.
static bool ambientName(const char *raw) {
    return strstr(raw, "traf") || strstr(raw, "stranger") || strstr(raw, "ambient");
}

// `ambient` non-null asks the question quietly (no log line per candidate).
static void fetchName(int actor, char *out, size_t n, bool *ambient) {
    if (ambient) *ambient = true;
    copyStr(out, n, "companion");
    if (!actor || !actorValid(actor)) return;
    __try {
        pInit(N_GET_ACTOR_NAME);
        pPush(a64(actor));
        u64 *r = pCall();
        if (r) {
            const char *nm = (const char *)(uintptr_t)(*r);
            if (nm) {
                size_t len = strnlen_s(nm, 64);
                if (ambient) *ambient = ambientName(nm);
                else LOG("name: actor=%d raw=\"%.40s\"", actor, nm);
                if (len > 0 && len < 64) {
                    char pretty[96];
                    prettyName(nm, pretty, sizeof pretty);
                    copyStr(out, n, pretty);
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        copyStr(out, n, "companion");
    }
}


// ---- camera drive -----------------------------------------------------------
// RDR1's default horse control is CAMERA-RELATIVE: W moves the horse where the
// camera looks, and A/D steer relative to the camera, not the horse. The mod
// never touched the camera, so W just drove in whatever direction the camera
// happened to face and the camera never turned to follow the route. We read the
// game camera and pan it with relative mouse motion so its yaw tracks the aim
// direction; the gain (mouse counts per radian) is measured from the actual yaw
// change, so no sensitivity setting has to be guessed.
static int   g_camRel      = 0;      // 0 = camera-relative (default), 1 = horse-relative
static float g_camYaw      = 0.f;
static float g_camErr      = 0.f;
static float g_camGain     = 260.f;  // signed mouse counts per radian
static int   g_camCal      = 0;
static int   g_camOwns     = 0;
static int   g_camLastDx   = 0;
static float g_camYawAtDx  = 0.f;
static DWORD g_camSentAt   = 0;

static int readHorseRelativity() {
    char path[MAX_PATH];
    _snprintf_s(path, MAX_PATH, _TRUNCATE, "%soptions.xml", g_userDir);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(f); return -1; }
    char *buf = (char *)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return -1; }
    size_t n = fread(buf, 1, (size_t)sz, f); fclose(f); buf[n] = 0;
    int val = -1;
    char *blk = strstr(buf, "<kbMouseOptions");
    if (blk) {
        char *end = strstr(blk, "</kbMouseOptions>");
        char *hit = strstr(blk, "iHorseCameraRelativity");
        if (hit && (!end || hit < end)) {
            char *v = strstr(hit, "value=\"");
            if (v && (!end || v < end)) val = atoi(v + 7);
        }
    }
    free(buf);
    return val;
}

static bool readCamYaw(float &yaw) {
    __try {
        u64 cam = callU(N_GET_GAME_CAMERA);
        if (!cam) return false;
        OutBuf d{};
        callV(N_GET_CAMERA_DIRECTION, cam, &d);
        float x = d.f(0), y = d.f(2);
        if (fabsf(x) + fabsf(y) < 1e-3f) return false;
        yaw = atan2f(y, x);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

static void injectMouseDx(int dx) {
    if (!dx || !focused()) return;
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = 0;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &in, sizeof(INPUT));
}

// Pan the camera toward `bearing`. Returns true when the camera drive owns
// steering this tick (the caller then does not press A/D).
static bool camPanTick(float bearing, DWORD now) {
    float yaw;
    if (!readCamYaw(yaw)) { g_camOwns = 0; return false; }

    // Learn counts-per-radian from what the last injection actually did.
    if (g_camLastDx && g_camSentAt && now > g_camSentAt) {
        float dy = wrapPi(yaw - g_camYawAtDx);
        if (fabsf(dy) > 0.003f && fabsf(dy) < 1.6f) {
            float inst = (float)g_camLastDx / dy;
            if (fabsf(inst) > 30.f && fabsf(inst) < 4000.f) {
                if (!g_camCal) { g_camGain = inst; g_camCal = 1; }
                else g_camGain = g_camGain * 0.85f + inst * 0.15f;
            }
            g_camLastDx = 0;
        } else if (now - g_camSentAt > 500) {
            g_camLastDx = 0;
        }
    }

    float e = wrapPi(bearing - yaw);
    g_camYaw = yaw;
    g_camErr = e;
    if (fabsf(e) > 0.03f) {
        float dx = e * g_camGain;
        if (dx > 40.f) dx = 40.f; else if (dx < -40.f) dx = -40.f;
        int idx = (int)dx;
        if (idx) {
            injectMouseDx(idx);
            g_camLastDx = idx;
            g_camYawAtDx = yaw;
            g_camSentAt = now;
        }
    } else {
        g_camLastDx = 0;
    }
    g_camOwns = 1;
    return true;
}

static void followBegin(int leader) {
    g_followLeader = leader;
    g_followState = 1;
    g_leaderHeading = 0.f;
    g_ourHeading    = 0.f;
    g_leaderMovedT  = 0;
    g_offDist = cfg.followOffset;
    g_offLat  = cfg.followLateral;
    g_sideSign = (rand() & 1) ? 1.f : -1.f;
    g_followStart = GetTickCount();
    g_stuckSince = 0;
    g_recoverUntil = 0;
    g_recoveries = 0;
    g_steerDir = 0;
    g_steerSign = cfg.steerInvert ? -1 : 1;   // +1: A raises heading (log-verified)
    g_followGait = (int)g_ride.gait;
    if (g_followGait < 1) g_followGait = 1;
    if (g_followGait > 4) g_followGait = 4;
    trReset();

    g_hMe.have = false;          // reseed from the native, then from movement
    g_hLeader.have = false;
    g_nameFor = leader;
    if (g_candNameFor == leader && g_candName[0]) copyStr(g_name, sizeof g_name, g_candName);
    else fetchName(leader, g_name, sizeof g_name);
    LOG("follow: engaged on %s (actor %d, side %+.0f)", g_name, leader, g_sideSign);
    LOG("PROBE-ENGAGE leader=%d leaderMount=%d myMount=%d offDist=%.2f lat=%.2f sign=%+d brakeDik=%u backDik=%u",
        leader, (int)callU(N_GET_MOUNT, leader), g_ride.mount, g_offDist, g_offLat, g_steerSign,
        (unsigned)g_brakeDik, (unsigned)g_backDik);

    // Raw vector dump: settles the component layout once and for all. f(0..4) as
    // stored, for our mount and the leader's, plus the raw camera direction.
    __try {
        int lmount = (int)callU(N_GET_MOUNT, leader);
        if (!lmount) lmount = leader;
        OutBuf pm{}, pv{}, lm{}, lv{};
        callV(N_GET_POSITION, g_ride.mount, &pm);
        callV(N_GET_ACTOR_VELOCITY, g_ride.mount, &pv);
        callV(N_GET_POSITION, lmount, &lm);
        callV(N_GET_ACTOR_VELOCITY, lmount, &lv);
        u64 cam = callU(N_GET_GAME_CAMERA);
        OutBuf cd{};
        if (cam) callV(N_GET_CAMERA_DIRECTION, cam, &cd);
        LOG("PROBE-RAW mePos=%.2f,%.2f,%.2f,%.2f,%.2f meVel=%.2f,%.2f,%.2f,%.2f"
            " leadPos=%.2f,%.2f,%.2f,%.2f,%.2f leadVel=%.2f,%.2f,%.2f,%.2f"
            " cam=%llu camDir=%.3f,%.3f,%.3f,%.3f",
            pm.f(0), pm.f(1), pm.f(2), pm.f(3), pm.f(4),
            pv.f(0), pv.f(1), pv.f(2), pv.f(3),
            lm.f(0), lm.f(1), lm.f(2), lm.f(3), lm.f(4),
            lv.f(0), lv.f(1), lv.f(2), lv.f(3),
            (unsigned long long)cam, cd.f(0), cd.f(1), cd.f(2), cd.f(3));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LOG("PROBE-RAW: exception during vector dump");
    }
}

// Drive one tick. Returns true while following.
static bool followTick(DWORD now, bool canAct) {
    if (!g_followState) return false;
    if (!actorValid(g_followLeader)) { followEnd("leader despawned"); return false; }
    if (!g_ride.riding || !g_ride.mount) { followEnd("dismounted"); return false; }
    if (!canAct) { releaseInjected(); g_followDriving = false; return true; }

    // The leader's HORSE carries the motion: a mounted ped reports ~no velocity.
    int lm = (int)callU(N_GET_MOUNT, g_followLeader);
    if (!lm || !actorValid(lm)) lm = g_followLeader;
    g_leaderMount = lm;

    float lx, ly, lz;
    if (!actorXYZ(lm, lx, ly, lz)) { followEnd("leader unreadable"); return false; }
    float lvx, lvy; actorVel(lm, lvx, lvy);
    float lsp = sqrtf(lvx * lvx + lvy * lvy);

    // Direction of travel from where they moved, not from the velocity vector.
    g_leaderHeading = trackHeading(g_hLeader, lm, lx, ly, now);

    float px, py, pz;
    if (!actorXYZ(g_ride.mount, px, py, pz)) { followEnd("mount unreadable"); return false; }
    float vx, vy; actorVel(g_ride.mount, vx, vy);
    float sp = sqrtf(vx * vx + vy * vy);

    DWORD hMeAt = g_hMe.at;
    float hMe = trackHeading(g_hMe, g_ride.mount, px, py, now);
    if (g_hMe.at != hMeAt) {                       // only when the heading actually moved
        float dt = (float)(g_hMe.at - hMeAt) / 1000.f;
        float dh = wrapPi(hMe - g_ourHeading);
        float y  = fabsf(dh) * 57.2958f / (dt + 0.001f);
        g_measuredYaw = g_measuredYaw * 0.7f + y * 0.3f;
        g_yawSigned   = clampf(g_yawSigned * 0.55f + (dh / (dt + 0.001f)) * 0.45f, -6.f, 6.f);
    } else {
        g_yawSigned *= 0.90f;                      // not moving: turn rate bleeds off
    }
    g_ourHeading = hMe;
    g_yawRate = g_measuredYaw;                     // also feeds the rider model

    // Vertical speed: a sustained drop is going over an edge, not riding down a
    // slope. This is the only terrain sensor the game gives us, and it is enough
    // to catch a fall.
    if (!g_lastZAt) { g_lastZ = pz; g_lastZAt = now; }
    else if (now - g_lastZAt >= 150) {
        float vz = (pz - g_lastZ) / ((now - g_lastZAt) / 1000.f);
        g_vz = g_vz * 0.6f + vz * 0.4f;
        g_lastZ = pz; g_lastZAt = now;
    }

    // One look at how the two methods disagree, so the diagnosis is not a guess.
    static bool loggedHead = false;
    if (!loggedHead && sp > 3.f) {
        loggedHead = true;
        LOG("head: velocity-bearing=%.2f  position-bearing=%.2f  native=%.2f  speed=%.1f",
            atan2f(vy, vx), g_ourHeading, callF(N_GET_HEADING, g_ride.mount), sp);
    }

    // ---- route ------------------------------------------------------------
    // A leader that jumps is a teleport or a cutscene, not a ride. Starting a new
    // route there beats stringing a phantom path across the map.
    static float lastLX = 0.f, lastLY = 0.f;
    static bool  haveLastL = false;
    if (haveLastL) {
        float jx = lx - lastLX, jy = ly - lastLY;
        if (jx * jx + jy * jy > 64.f) { trReset(); LOG("nav: leader jumped - route reset"); }
    }
    lastLX = lx; lastLY = ly; haveLastL = true;

    trPush(lx, ly, lz);
    routePrepare(px, py);

    // ---- where we want to be ----------------------------------------------
    // The station is a point off the companion's shoulder. It is the fallback aim
    // when there is no usable path, and the only aim once we are close.
    if ((rand() % 900) == 0)
        g_offLat = clampf(g_offLat + ((rand() % 100) / 100.f - 0.5f) * 0.35f, 0.6f, 1.6f);
    if ((rand() % 2400) == 0) {
        g_sideSign = -g_sideSign;
        LOG("nav: changing shoulder");
    }

    float fx = cosf(g_leaderHeading), fy = sinf(g_leaderHeading);
    float rx = fy, ry = -fx;
    float sx = lx - fx * g_offDist + rx * g_offLat * g_sideSign;
    float sy = ly - fy * g_offDist + ry * g_offLat * g_sideSign;

    float gap = sqrtf((lx - px) * (lx - px) + (ly - py) * (ly - py));

    // Lookahead grows with speed: at a walk it is a few metres, at a gallop it is
    // far enough ahead that the horse is not chasing its own nose.
    float La = clampf(2.6f + 0.55f * sp, 3.0f, 12.0f);

    // Route metres from our nearest route point to the leader (g_back) minus the
    // slot distance = how far we still have to ride to reach the slot behind them.
    float distBehind = -1.f;
    if (g_trN >= 4 && g_nearIdx >= 0 && g_nearIdx < g_trN) distBehind = g_back[g_nearIdx] - g_offDist;

    // Slot point on the route (fallback: behind the leader's heading).
    float snx = sx, sny = sy;
    bool slotOnRoute = stationOnRoute(snx, sny);

    bool joining  = (g_offRoute > 2.5f);
    bool tooClose = (gap < g_offDist - 0.3f) || (distBehind >= 0.f && distBehind < 0.6f);

    const char *aimSrc;
    float ax, ay, kappa = 0.f, slope = 0.f;

    if (tooClose) {
        // Inside the slot: hold the leader's line and ease off. Never turn around
        // for a slot that is behind us.
        ax = lx + fx * 4.0f;
        ay = ly + fy * 4.0f;
        if (lsp < 0.5f) { ax = lx; ay = ly; }
        aimSrc = "close";
    } else {
        // Follow the route only as far as the slot - never past it at the rider.
        float look = La;
        if (joining) look = 0.f;                              // join the route first
        else if (distBehind > 0.f && distBehind < look) look = distBehind;
        bool onPath = trailAim(px, py, look, ax, ay, kappa, slope);
        if (onPath) {
            aimSrc = joining ? "join" : "route";
        } else {
            ax = slotOnRoute ? snx : sx;
            ay = slotOnRoute ? sny : sy;
            kappa = 0.f; slope = 0.f;
            aimSrc = slotOnRoute ? "slot" : "fallback";
        }
    }

    float rawErr = wrapPi(atan2f(ay - py, ax - px) - g_ourHeading);
    float avoid  = avoidBend(px, py, g_ourHeading, lm);
    float err = wrapPi(rawErr + avoid);
    bool hardTurn = fabsf(err) > 1.6f;     // target is behind us: turn, don't gallop

    // ---- steering ----------------------------------------------------------
    // Bang-bang steering with no lead kept swinging past the target: the log shows
    // err +2.43 -> -0.69 in one second with A held, then +1.26, then +3.14. The
    // horse turns fast and carries momentum, so stop pressing once the heading is
    // going to reach the target on its own. Predict ~0.35 s ahead at the measured
    // turn rate and steer on that.
    float steerErr = wrapPi(err - g_yawSigned * 0.35f);
    if (g_steerDir == 0) {
        if      (steerErr >  0.10f) g_steerDir =  1;
        else if (steerErr < -0.10f) g_steerDir = -1;
    } else if (fabsf(steerErr) < 0.04f || ((steerErr > 0.f) != (g_steerDir > 0))) {
        g_steerDir = 0;
    }
    // Never drop the steering when the target is behind: that guard is what made
    // the horse ride straight away after one overshoot (log: err=3.06, steer=+0,
    // gap 0.7 -> 10.9). The speed plan handles the turn instead.
    // The driver keeps the reins even when the player mis-presses something. A
    // human hand brushing A or S mid-route must not hand control back and stall
    // the ride; it only means the game will see both keys for that moment.
    // Camera drive. In the game's default camera-relative horse control, W runs
    // the horse where the CAMERA faces and A/D steer relative to the camera. So
    // pan the camera onto the aim direction and let W do the steering; only fall
    // back to A/D when the camera drive is off or the game is horse-relative.
    bool camWanted = (cfg.cameraDrive && cfg.followSteer && g_camRel != 1);
    bool camOwns = false;
    if (camWanted) {
        float bearing = atan2f(ay - py, ax - px);
        camOwns = camPanTick(bearing, now);
    } else {
        g_camOwns = 0;
    }
    int want = (cfg.followSteer && !camOwns) ? g_steerDir : 0;
    steerSet(want * g_steerSign);

    // ---- speed plan -------------------------------------------------------
    // Distance left to the slot, not to the rider. The goal is to reach the slot
    // behind them and stay there - not to match whatever gait they happen to be in.
    float pathDist = (distBehind >= 0.f) ? distBehind : (gap - g_offDist);
    if (pathDist < 0.f) pathDist = 0.f;

    // Catch-up: close the gap at up to 8 m/s while there is room, limited only by
    // what can be braked off (a = 3 m/s^2; the brake key is now the real Ctrl).
    // The old 4.5 m/s cap and sqrt arrival law made the approach crawl.
    float add = pathDist * 1.0f;
    float capS = sqrtf(2.f * 3.0f * pathDist);
    if (capS > 8.0f) capS = 8.0f;
    if (add > capS) add = capS;
    if (add < -3.0f) add = -3.0f;
    float closeCap = add;
    float target = lsp + add;

    // Inside the slot: ease below their speed so they pull ahead again.
    if (tooClose) target = (lsp > 0.5f) ? (lsp - 2.0f) : 0.f;
    if (target < 0.f) target = 0.f;

    // Pointed away from the target: slow to a trot so the turn is tight.
    if (hardTurn && target > 4.0f) target = 4.0f;

    if (kappa > 0.004f) {
        float vk = sqrtf(3.6f / kappa);
        if (vk < target) target = vk;
    }
    // Terrain profile of the route ahead. Steep ground is not a place to gallop.
    if (slope < -0.45f && target > 8.0f) target = 8.0f;
    if (slope < -0.85f && target > 4.5f) target = 4.5f;
    if (slope >  0.55f && target > 9.0f) target = 9.0f;

    // Gait control. The horse has five discrete gaits, not a throttle: one spur
    // press climbs exactly one rung. Measured: g1 walk ~1-2, g2 trot ~3-5.5,
    // g3 canter ~6-10, g4 gallop ~11-18 m/s. Band edges carry 1 m/s hysteresis so
    // a target sitting on a boundary does not flip the gait every tick.
    int wantGait = g_followGait;
    if (wantGait < 1) wantGait = 1; else if (wantGait > 4) wantGait = 4;
    if (wantGait < 4 && target > (wantGait == 3 ? 11.0f : wantGait == 2 ? 6.0f : 2.2f)) wantGait++;
    else if (wantGait > 1 && target < (wantGait == 4 ? 9.8f : wantGait == 3 ? 5.0f : wantGait == 2 ? 1.6f : -1.f)) wantGait--;
    g_followGait = wantGait;

    int curGait = (int)g_ride.gait;
    int t;
    const char *why = "hold";
    if (tooClose && sp > 0.5f) {
        t = -1; why = "tooClose";                  // fall back and let them pull ahead
    } else if (curGait < wantGait) {
        t = (wantGait - curGait >= 2) ? 2 : 1; why = "gaitUp";   // spur one rung at a time
    } else if (curGait > wantGait) {
        t = -1; why = "gaitDown";                  // too high a gait: coast, let it drop
    } else if (sp > target + 1.0f) {
        t = -1; why = "overSpd";                   // right gait, too fast: shed speed
    } else {
        t = 0;                                     // hold this gait
    }

    // Standing at station: let the horse come down, do not walk it through them.
    bool inStation = (lsp < 1.0f) && (gap < g_offDist + 1.2f);
    if (inStation && sp < 1.5f) { t = -1; why = "inStation"; }

    g_followThrottle  = t;
    g_followCoast     = (t < 0);
    g_followWantSpeed = (t >= 0);

    // Falling: we are already off the edge. Let go of forward and rein in.
    if (g_vz < -5.0f && t >= 0) {
        t = -1;
        static DWORD fellLog = 0;
        if (now - fellLog > 1000) {
            fellLog = now;
            LOG("nav: falling (vz=%.1f, z=%.1f) - reining in", g_vz, pz);
        }
    }

    // ---- stuck watchdog ---------------------------------------------------
    if (sp > 3.f) g_recoveries = 0;

    if (now < g_recoverUntil) {                // backing out of a jam
        holdForward(false);
        steerSet(0);
        why = "recover";
        if (g_stuckSince) g_stuckSince = 0;
    } else {
        if (g_recoverBack) {                   // finish the reverse
            g_recoverBack = false;
            injectDik(g_backDik, false);
            g_brakeDown = false;
        }
        bool wantFwd = (t >= 0);
        if (wantFwd && sp < 0.7f && gap > g_offDist + 2.0f) {
            if (!g_stuckSince) g_stuckSince = now;
            else if (now - g_stuckSince > 1100) {
                g_stuckSince = 0;
                if (++g_recoveries > 4) { followEnd("blocked, cannot find a way through"); return false; }
                // Remember what blocked us: a few metres ahead, not here.
                hazAdd(px + cosf(g_ourHeading) * 3.f, py + sinf(g_ourHeading) * 3.f);
                g_recoverUntil = now + 700;
                g_brakeUntil   = g_recoverUntil;      // keep the brake releaser out of it
                g_recoverBack  = true;
                injectDik(g_backDik, true);          // MOVE_BACK: reverse out
                g_brakeDown = true;
                LOG("nav: blocked %.1f m out (sp=%.2f, err=%+.2f) - backing out, attempt %d",
                    gap, sp, err, g_recoveries);
            }
        } else {
            g_stuckSince = 0;
        }

        // ---- keys ---------------------------------------------------------
        if (t < 0) {
            holdForward(false);
            // Hold the brake while there is real speed to shed above what the plan
            // wants. The old 200 ms tap every 800 ms shed almost nothing - that is
            // why the horse arrived at 13 m/s onto a 7.8 m/s rider.
            if (sp > 2.0f && sp > target + 0.8f) {
                if (!g_brakeDown) { injectDik(g_brakeDik, true); g_brakeDown = true; }
                g_brakeUntil = now + 200;          // renewed while needed
                g_lastBrakeLog = now;
            } else if (g_brakeDown) {
                injectDik(g_brakeDik, false); g_brakeDown = false; g_brakeUntil = 0;
            }
        } else {
            if (g_brakeDown) { injectDik(g_brakeDik, false); g_brakeDown = false; g_brakeUntil = 0; }
            holdForward(true);
        }
    }

    static DWORD fLogAt = 0;
    if (now - fLogAt > 1000) {
        fLogAt = now;
        LOG("nav: gap=%.1f path=%.1f err=%+.2f sp=%.1f lsp=%.1f tgt=%.1f gait=%u/%d thr=%d steer=%+d trail=%d off=%.1f",
            gap, pathDist, err, sp, lsp, target, g_ride.gait, wantGait, t,
            want * g_steerSign, g_trN, g_offRoute);
    }

    // ---- probe -------------------------------------------------------------
    // One line, 7 times a second, with every number the controller used and every
    // decision it made: world positions and headings of both horses, chosen aim
    // point and where it came from, all error terms, the steering key, gait plan,
    // throttle + reason, keys the mod holds, and the player's async key state.
    static DWORD probeAt = 0;
    if (cfg.logEnabled && now - probeAt >= 150) {
        probeAt = now;
        int aW = (GetAsyncKeyState('W') & 0x8000) != 0;
        int aA = (GetAsyncKeyState('A') & 0x8000) != 0;
        int aS = (GetAsyncKeyState('S') & 0x8000) != 0;
        int aD = (GetAsyncKeyState('D') & 0x8000) != 0;
        int aC = (GetAsyncKeyState(VK_LCONTROL) & 0x8000) != 0;
        LOG("PROBE me=%.2f,%.2f,%.2f hdg=%+.3f hnat=%.1f sp=%.2f gait=%d/%d"
            " | lead=%.2f,%.2f,%.2f lhdg=%+.3f lhnat=%.1f lsp=%.2f gap=%.2f"
            " | aim=%.2f,%.2f src=%s La=%.1f err=%+.3f avoid=%+.3f steerErr=%+.3f yaw=%+.2f dir=%+d key=%+d"
            " | tgt=%.2f path=%.2f cap=%.2f k=%.3f sl=%+.2f thr=%d why=%s hardTurn=%d tooClose=%d"
            " | trail=%d near=%d entry=%d off=%.2f db=%.2f slot=%d join=%d"
            " | heldW=%d heldA=%d heldD=%d heldBrk=%d heldSpur=%d"
            " | asW=%d asA=%d asS=%d asD=%d asCtrl=%d | stuckMs=%lu rec=%d vz=%.2f | cam=%.2f cerr=%+.2f cg=%.0f own=%d rel=%d",
            px, py, pz, g_ourHeading, callF(N_GET_HEADING, g_ride.mount), sp, (int)g_ride.gait, wantGait,
            lx, ly, lz, g_leaderHeading, callF(N_GET_HEADING, lm), lsp, gap,
            ax, ay, aimSrc, La, rawErr, avoid, steerErr, g_yawSigned, g_steerDir, want * g_steerSign,
            target, pathDist, closeCap, kappa, slope, t, why, (int)hardTurn, (int)tooClose,
            g_trN, g_nearIdx, g_entryIdx, g_offRoute, distBehind, (int)slotOnRoute, (int)joining,
            (int)g_wHeld, (int)(g_steerHeld == 0x1E), (int)(g_steerHeld == 0x20),
            (int)g_brakeDown, (int)g_tapDown,
            aW, aA, aS, aD, aC,
            g_stuckSince ? (now - g_stuckSince) : 0UL, g_recoveries, g_vz,
            g_camYaw, g_camErr, g_camGain, g_camOwns, g_camRel);
    }
    g_followDriving = true;
    return true;
}



// ---- native prompt experiment ----------------------------------------------
// RDR1's own contextual prompt is ADD_SCRIPT_USE_CONTEXT. Its arguments are
// undocumented and RDR1 has no native hold-to-confirm, so this is opt-in: it
// logs the handle and whether the label resolved, and the drawn widget stays in
// charge until it is proven.
static int   g_ctx = 0;
static DWORD g_ctxRetry = 0;

static void nativePromptUpdate(bool want, bool pressed) {
    if (!cfg.nativePrompt) return;

    if (want && !g_ctx && GetTickCount() > g_ctxRetry) {
        int h = (int)callU(N_ADD_SCRIPT_USE_CONTEXT, "RIDE_WITH", 0, 4, 0, 0, 0, 0, 0, 0);
        int valid = h ? (int)callU(N_IS_USE_CONTEXT_VALID, h) : 0;
        LOG("native prompt: handle=%d valid=%d", h, valid);
        if (h && valid) {
            g_ctx = h;                       // the game is drawing it
        } else {
            if (h) callU(N_RELEASE_USE_CONTEXT, h);
            g_ctx = 0;
            g_ctxRetry = GetTickCount() + 5000;   // stop hammering an invalid label
        }
    } else if (!want && g_ctx) {
        callU(N_RELEASE_USE_CONTEXT, g_ctx);
        g_ctx = 0;
    }
    if (g_ctx && pressed) LOG("native prompt: pressed");
}

// ---- follow UI ---------------------------------------------------------------
// RDR2-style contextual prompt: label, then a square key cap. Holding fills the
// cap from the bottom, the way the newer Rockstar prompts read. Drawn with the
// game's own text and rect calls, so the font and palette are native.
static void drawDisc(float cxPx, float cyPx, float rPx,
                     int r, int g, int b, int a, int sw, int sh) {
    int n = (int)clampf(rPx, 6.f, 16.f);    // one slice per pixel-ish, never sub-pixel
    float sliceH = (2.f * rPx) / (float)n;
    for (int i = 0; i < n; i++) {
        float t = -1.f + 2.f * ((float)i + 0.5f) / (float)n;
        float half = rPx * sqrtf(1.f - t * t);
        float yTop = cyPx + t * rPx - sliceH * 0.5f;
        pDrawRect((cxPx - half) / (float)sw, yTop / (float)sh,
                  (2.f * half) / (float)sw, sliceH / (float)sh, r, g, b, a, 0.f);
    }
}

static void drawFollowUI(float progress, bool active) {
    if (!pDrawText || g_uiAlpha <= 0.004f) return;

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (sw <= 0 || sh <= 0) return;

    const float lineH = 0.024f;
    float y = 0.105f;

    // The light sits at a fixed spot near the right edge; the text grows leftwards
    // from it, so the marker never moves and the gap never varies with name length.
    float lightX = (float)sw - 22.f;
    float lightY = y * (float)sh + lineH * (float)sh * 0.55f;
    float textRightPx = cfg.statusDot ? (lightX - 20.f) : ((float)sw - 28.f);

    char text[128];
    int who = active ? (g_followLeader ? g_followLeader : g_candidate) : g_candidate;
    if (active) {
        _snprintf_s(text, _TRUNCATE, "Riding with %s", g_name);
    } else if (who) {
        if (g_nameFor != who) { g_nameFor = who; fetchName(who, g_name, sizeof g_name); }
        _snprintf_s(text, _TRUNCATE, "Ride with %s", g_name);
    } else {
        return;
    }

    for (char *c = text; *c; ++c) {
        if (*c == '<' || *c == '>') *c = ' ';
        else if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
    }

    char outlined[160];
    _snprintf_s(outlined, _TRUNCATE, "<outline>%s</outline>", text);
    int ta = (int)(g_uiAlpha * (active ? 240.f : 165.f));
    pDrawText(textRightPx / (float)sw, y, outlined, 245, 240, 226, ta, 0, lineH, 2);

    if (cfg.statusDot && pDrawRect) {
        // The lamp is lit only while the driver is really holding the reins. When
        // control goes back to the player it goes dark, so the state is never
        // something you have to guess at.
        bool glow = active && g_followDriving;
        float r = glow ? 7.5f : 5.2f;
        if (glow) {                                     // lamp behind the paper
            drawDisc(lightX, lightY, r + 9.0f, 255, 168, 56, (int)(g_uiAlpha * 95.f), sw, sh);
            drawDisc(lightX, lightY, r + 4.5f, 255, 202, 104, (int)(g_uiAlpha * 165.f), sw, sh);
        }
        drawDisc(lightX, lightY, r + 1.4f, 38, 26, 12, (int)(g_uiAlpha * (glow ? 235.f : 150.f)), sw, sh);
        drawDisc(lightX, lightY, r, glow ? 255 : 214, glow ? 212 : 202, glow ? 132 : 176,
                 (int)(g_uiAlpha * (glow ? 250.f : 175.f)), sw, sh);
        drawDisc(lightX - r * 0.28f, lightY - r * 0.30f, r * 0.45f,
                 255, 246, 216, (int)(g_uiAlpha * (glow ? 235.f : 105.f)), sw, sh);
    }
}





// ---- HUD --------------------------------------------------------------------
// SpawnHelp: 0 never, 1 once ever (marker file), 2 every launch.
static bool helpAllowed() {
    if (cfg.spawnHelp == 0) return false;
    if (cfg.spawnHelp >= 2) return true;
    char seen[MAX_PATH];
    _snprintf_s(seen, MAX_PATH, _TRUNCATE, "%sSteadyRein.seen", g_modDir);
    FILE *f = fopen(seen, "rb");
    if (f) { fclose(f); return false; }
    f = fopen(seen, "wb");
    if (f) { fputs("shown", f); fclose(f); }
    return true;
}

static void drawDebug(const Ride &r, bool canAct, bool want) {
    if (!pDrawText) return;
    static char buf[2][200];
    _snprintf_s(buf[0], _TRUNCATE, "<outline>SteadyRein %s gait=%u arm=%dms spur=%d rest=%d</outline>",
                SR_VERSION, r.gait, g_arms[g_arm].ms, g_spurCount, (int)g_resting);
    _snprintf_s(buf[1], _TRUNCATE, "<outline>riding=%d act=%d want=%d follow=%d cand=%d crowd=%d %s</outline>",
                (int)r.riding, (int)canAct, (int)want, g_followLeader, g_candidate, g_crowd,
                focused() ? "" : "BLURRED");
    pDrawText(0.020f, 0.035f, buf[0], 255, 255, 255, 255, 0, 0.030f, 0);
    pDrawText(0.020f, 0.072f, buf[1], 255, 255, 255, 255, 0, 0.030f, 0);
}

// ---- main loop --------------------------------------------------------------
static bool canActPre();

static void mainLoop() {
    if (InterlockedCompareExchange(&g_stop, 0, 0)) return;
    if (!g_seeded) { srand((unsigned)GetTickCount()); g_seeded = true; }
    g_t0 = GetTickCount();
    LOG("SteadyRein %s loop started (thread %lu)", SR_VERSION, GetCurrentThreadId());

    bool hudPrev = false, forcePrev = false, sweepPrev = false;

    while (!InterlockedCompareExchange(&g_stop, 0, 0)) {
        g_ride = sample();

        if (!g_probed && g_ride.riding) {
            g_probed = true;
            int mt = g_ride.mount, pl = g_ride.player, sl = g_ride.slot;
            LOG("probe: slot=%d player=%d mount=%d horse=%d mounted=%d saddle=%d riding=%d",
                sl, pl, mt, callI(N_IS_ACTOR_HORSE, mt), callI(N_IS_ACTOR_MOUNTED, pl),
                callI(N_IS_ACTOR_RIDING_SADDLE, pl), callI(N_IS_ACTOR_RIDING, pl));
            LOG("probe: ctrl=%d paused=%d cut=%d deadP=%d deadM=%d follow=%d",
                callI(N_IS_PLAYER_CONTROLLABLE, sl), callI(N_IS_GAME_PAUSED),
                callI(N_CUTSCENE_IS_PLAYING), callI(N_IS_ACTOR_DEAD, pl),
                callI(N_IS_ACTOR_DEAD, mt), callI(N_IS_PLAYER_IN_HORSE_FOLLOW, sl, 0));
        }
        bool cruisePressed = tapped(cfg.cruiseKey, g_cruisePrev);
        if (cfg.mode == 1 && cruisePressed && g_ride.riding && canActPre()) {
            g_cruise = !g_cruise;
            g_nextPress = 0;
            g_pressesInArm = 0;
            g_resting = false;
            armBeginWindow();
            LOG("cruise %s", g_cruise ? "engaged" : "released");
        }
        if (tapped(VK_F12, g_nativePrev)) {
            callV(N_ENABLE_USE_CONTEXTS, true);
            int enabled = callI(N_ARE_USE_CONTEXTS_ENABLED);
            LOG("test: use-context system enabled=%d", enabled);
            callV(N_PRINT_HELP_B, "STEADYREIN HELP TEST", 5.f, true, 1, 0, 0, 0, 0);
            int h = (int)callU(N_ADD_SCRIPT_USE_CONTEXT, "TEST", 0, 4, 0, 0, 0, 0, 0, 0);
            int valid = h ? callI(N_IS_USE_CONTEXT_VALID, h) : 0;
            LOG("test: context handle=%d valid=%d", h, valid);
            if (h) callU(N_RELEASE_USE_CONTEXT, h);
        }
        if (tapped(VK_F10, sweepPrev)) {
            g_drawTest = !g_drawTest;
            LOG("draw test %s (text=%p rect=%p)", g_drawTest ? "on" : "off", (void*)pDrawText, (void*)pDrawRect);
        }
        if (g_drawTest) {
            if (pDrawRect) pDrawRect(0.30f, 0.30f, 0.40f, 0.14f, 20, 16, 12, 220, 0.01f);
            if (pDrawText) pDrawText(0.33f, 0.35f, "<outline>STEADYREIN DRAW TEST</outline>",
                                     255, 240, 210, 255, 0, 0.05f, 0);

            // which justification actually centres a glyph? one box per value
            for (int i = 0; i < 3; i++) {
                float x = 0.40f + i * 0.09f;
                float y = 0.55f;
                if (pDrawRect) pDrawRect(x - 0.018f, y - 0.018f, 0.036f, 0.036f, 30, 26, 20, 230, 0.005f);
                if (pDrawText) {
                    char jl[4]; _snprintf_s(jl, _TRUNCATE, "J%d", i);
                    pDrawText(x, y - 0.010f, "G", 255, 240, 205, 255, 0, 0.026f, i);
                    pDrawText(x - 0.010f, y + 0.026f, jl, 200, 200, 200, 255, 0, 0.018f, 1);
                }
            }

            // font sweep: which embedded font is the HUD/prompt face?
            if (pDrawText) {
                for (int f = 0; f < 6; f++) {
                    char row[48];
                    _snprintf_s(row, _TRUNCATE, "F%d  RIDE WITH BONNIE", f);
                    pDrawText(0.34f, 0.63f + f * 0.035f, row, 245, 238, 220, 255, f, 0.024f, 0);
                }
            }
        }
        if (tapped(VK_F11, sweepPrev)) {
            if (g_ride.riding && g_ride.mount) {
                g_sweepStep = 0;
                g_sweepAt = 0;
                LOG("sweep: start, gait now %u (stay mounted and moving)", readGait());
            } else {
                LOG("sweep: ignored - mount a horse first");
            }
        }
        if (g_sweepStep >= 0) {
            releaseInjected();
            if (!g_ride.riding || !g_ride.mount) { g_sweepStep = -1; LOG("sweep: aborted - dismounted"); }
            else { sweepTick(); if (cfg.debugHud) drawDebug(g_ride, true, false); pWait(50); continue; }
        }
        if (tapped(VK_F9, forcePrev)) {
            cfg.logEnabled = !cfg.logEnabled;
            LOG("logging %s", cfg.logEnabled ? "on" : "off");
        }
        if (false) {
            g_forceSpur = !g_forceSpur;
            g_nextPress = 0;
            LOG("TEST MODE %s: spurring without any key held", g_forceSpur ? "on" : "off");
        }
        if (tapped(VK_F8, hudPrev)) {
            cfg.debugHud = !cfg.debugHud;
            LOG("debug hud %s", cfg.debugHud ? "on" : "off");
        }

        if (!cfg.enabled || !g_ride.riding) {
            if (!cfg.enabled) g_cruise = false;
            if (g_ride.riding == false && ++g_notRidingTicks > 6) g_cruise = false;
            if (g_followState) followEnd("dismounted");
            releaseInjected();
            g_uiAlpha = 0.f; g_uiAt = 0;
            g_holdAt = 0; g_holdTarget = 0;
            if (!downKey(cfg.followKey)) g_holdLatch = false;
            if (cfg.debugHud) drawDebug(g_ride, false, false);
            pWait(50);
            continue;
        }

        g_notRidingTicks = 0;
        DWORD nowTick = GetTickCount();

        // Not in front, or the player is taking a Windows screenshot: let go of
        // every key. An injected key that outlives focus is a key that types into
        // somebody else's window, or runs the horse off while they frame a shot.
        if (!focused() || osScreenshotChord()) {
            releaseInjected();
            pWait(50);
            continue;
        }

        // Steering, learning and scanning run at ~30 Hz even when the prompt
        // draws every frame; otherwise the loop multiplies random events and
        // collapses the turn-rate time delta.
        if (nowTick - g_logicAt >= 30) {
            g_logicAt = nowTick;
            updateTurn(nowTick);
            brakeReleaseIfDue(nowTick);
            g_speedNow = readSpeed();
            updateRider(nowTick, g_speedNow, g_fresh);
            maybeCoast(nowTick, g_speedNow);
            scanWorld(false);
        }
        if (!g_helpShown && helpAllowed()) {
            g_helpShown = 1;
            char keych = (cfg.followKey >= 32 && cfg.followKey < 127) ? (char)cfg.followKey : '?';
            char msg[128];
            _snprintf_s(msg, _TRUNCATE,
                "Hold Shift to keep your horse at speed. Press %c to ride with a companion.", keych);
            callV(N_PRINT_OBJECTIVE_B, msg, 6.0f, true, 2, 1, 0, 0, 0);
        }

        int paused   = callI(N_IS_GAME_PAUSED);
        int cutscene = callI(N_CUTSCENE_IS_PLAYING);
        int ctrl     = callI(N_IS_PLAYER_CONTROLLABLE, g_ride.slot);
        int dead     = callI(N_IS_ACTOR_DEAD, g_ride.mount);
        int deadMe   = callI(N_IS_ACTOR_DEAD, g_ride.player);

        // Anything we inject goes to whatever the game is showing. In the pause
        // menu that means S walks the option list, which is exactly the "it keeps
        // cycling the options" symptom.
        //
        // Escape opens that menu a frame before the pause flag flips, so let go
        // immediately and stay quiet for a moment regardless of what the flag says.
        static bool  escPrev = false;
        static DWORD escMute = 0;
        if (tapped(VK_ESCAPE, escPrev)) {
            releaseInjected();
            escMute = nowTick + 400;
            LOG("input: escape - released every key, injection muted");
        }
        bool muted = escMute && nowTick < escMute;
        // Keep the mute alive for as long as the game says the player cannot act.
        // Once playable again the 400 ms tail runs down and the mod resumes.
        if (muted && ctrl == 0) escMute = nowTick + 400;

        // Three independent vetoes, because any one native can lie on this build.
        bool canAct = (ctrl != 0) && (cutscene == 0) && (paused == 0) && !muted;

        static int lastPaused = -1;
        if (paused != lastPaused) {
            lastPaused = paused;
            LOG("input: paused=%d ctrl=%d cut=%d -> %s", paused, ctrl, cutscene,
                canAct ? "driving allowed" : "injections blocked");
        }

        // ---- follow ----
        bool gameFollowing = callI(N_IS_PLAYER_IN_HORSE_FOLLOW, g_ride.slot, 0) != 0;
        bool followKeyDown = downKey(cfg.followKey);

        if (!canAct) {
            g_holdAt = 0;
            if (!followKeyDown) g_holdLatch = false;
        } else if (tapped(cfg.followKey, g_followPrev)) {
            if (nowTick <= g_rejectAt) { LOG("G pressed during cooldown - ignored"); }
            else {
            LOG("G pressed: state=%d candidate=%d canAct=%d", g_followState, g_candidate, (int)canAct);
            if (g_followState) {
                followEnd("released by player");
            } else {
                scanWorld(true);
                int target = g_candidate;
                float d = 999.f;
                if (target) {
                    float tx, ty, mx, my;
                    if (actorXY(target, tx, ty) && actorXY(g_ride.mount, mx, my))
                        d = sqrtf((tx - mx) * (tx - mx) + (ty - my) * (ty - my));
                }
                if (target && actorValid(target) && d <= cfg.followRange * 1.15f) {
                    if (gameFollowing) {
                        callU(N_REM_PC_HORSE_FOLLOW, g_ride.slot, target);
                        callU(N_CLEAR_PC_HORSE_FOLLOW, g_ride.slot, target);
                        LOG("follow: released the game's own match-speed first");
                    }
                    followBegin(target);
                } else {
                    LOG("follow: no valid rider in range");
                    g_rejectAt = nowTick + 500;
                }
                }
            }
        }

        if (g_followState) followTick(nowTick, canAct);
        // ---- auto spur ----
        bool shift = shiftHeld();
        int  combatRaw = callI(N_IS_PLAYER_IN_COMBAT, g_ride.slot);
        int  waterRaw  = (int)callU(N_IS_ACTOR_IN_WATER, g_ride.mount);
        float fresh = callF(N_HORSE_GET_FRESHNESS, g_ride.mount);
        float maxF  = callF(N_GET_ACTOR_MAX_FRESHNESS, g_ride.mount);
        // fresh reports 0..1 while max reports 100, so only divide when the two
        // are on the same scale (they are not on this build).
        float ratio = (maxF > 1.f && fresh > 1.f) ? (fresh / maxF) : fresh;
        bool tired  = cfg.gateStamina && ratio < cfg.minFreshnessRatio;
        int  combat = cfg.gateCombat ? combatRaw : 0;
        int  water  = cfg.gateWater  ? waterRaw  : 0;
        bool crowded = cfg.gateCrowd && g_crowd > cfg.crowdLimit;

        g_fresh = callF(N_HORSE_GET_FRESHNESS, g_ride.mount);
        g_maxFresh = callF(N_GET_ACTOR_MAX_FRESHNESS, g_ride.mount);
        float ratioNow = (g_maxFresh > 1.f && g_fresh > 1.f) ? (g_fresh / g_maxFresh) : g_fresh;
        if (cfg.gateStamina) {
            if (!g_resting && ratioNow < cfg.lowStamina) {
                g_resting = true;
                LOG("stamina %.2f - easing off so the horse can recover", ratioNow);
            } else if (g_resting && ratioNow > cfg.resumeStamina) {
                g_resting = false;
                LOG("stamina %.2f - pushing again", ratioNow);
            }
        } else {
            g_resting = false;
        }
        bool requesting = (cfg.mode == 1) ? g_cruise : shift;
        if (g_followState) requesting = true;                 // the driver owns the reins
        bool wantSpur = (requesting || g_forceSpur) && focused() && !g_resting && canAct
                     && !combat && !water && !crowded && !tired;

        // The game's own match-speed flag is unverified; never let it alone kill
        // the spur engine. It only counts when the horse is also barely moving.
        static DWORD g_gfSince = 0;
        if (gameFollowing) { if (!g_gfSince) g_gfSince = nowTick; }
        else g_gfSince = 0;
        bool gameFollowSuppress = gameFollowing && g_gfSince && (nowTick - g_gfSince > 1200)
                               && readSpeed() < 1.2f;

        if (g_followState) {
            if (g_followCoast) wantSpur = false;
            // One spur press climbs one gait. Pressing past the rung we want is the
            // 4.5 -> 15.3 m/s jump. Climb only until the gait is reached.
            if ((int)g_ride.gait >= g_followGait) wantSpur = false;
        }
        if (gameFollowSuppress) wantSpur = false;

        if (GetTickCount() - g_lastStateLog >= 1000) {
            g_lastStateLog = GetTickCount();
            LOG("state: gait=%u speed=%.2f shift=%d act=%d want=%d force=%d | combat=%d water=%d crowd=%d/%d tired=%d | paused=%d cut=%d ctrl=%d dead=%d | stam=%.2f rest=%d | follow=%d gameFollow=%d arm=%dms armScore=%+.2f",
                g_ride.gait, readSpeed(), (int)shift, (int)canAct, (int)wantSpur, (int)g_forceSpur,
                combatRaw, waterRaw, g_crowd, cfg.gateCrowd ? cfg.crowdLimit : -1, (int)tired,
                paused, cutscene, ctrl, dead, g_fresh, (int)g_resting,
                g_followLeader, (int)gameFollowing, g_arms[g_arm].ms, g_arms[g_arm].score);

        }

        if (!requesting && !g_forceSpur) {
            g_cadence = g_arms[g_arm].ms;
            g_nextPress = 0;
            g_pressesInArm = 0;
        } else if (wantSpur) {
            DWORD nowTick = GetTickCount();
            bool coasting = (nowTick < g_coastUntil);
            if (!coasting && (g_nextPress == 0 || nowTick >= g_nextPress)) {
                if (g_pressesInArm == 0) armBeginWindow();
                spurPress();
                g_nextPress = nowTick + nextInterval();
            }
        }

        tapReleaseIfDue();
        bool offerGate = canAct
                      && !(cfg.gateCombat && combatRaw)
                      && !(cfg.gateWater && waterRaw);
        float prog = 0.f;
        if (g_followState) prog = 1.f;          // filled cap = following is on
        else if (g_holdAt && !g_holdLatch)
            prog = clampf((float)(nowTick - g_holdAt) / (float)cfg.followHoldMs, 0.f, 1.f);

        static DWORD uiLogAt = 0;
        if (GetTickCount() - uiLogAt >= 1000) {
            uiLogAt = GetTickCount();
            LOG("ui: cand=%d ctx=%d focus=%d gDown=%d gPrev=%d alpha=%.2f",
                g_candidate, g_ctx, (int)focused(), (int)downKey(cfg.followKey), (int)g_followPrev, g_uiAlpha);
        }
        bool visible = canAct && ((g_holdAt && !g_holdLatch)
                     || g_followState
                     || (offerGate && g_candidate && !g_followState));

        // fade in over 120 ms and out over 160 ms: native prompts ease, they do not pop
        DWORD dt = g_uiAt ? (nowTick - g_uiAt) : 16;
        g_uiAt = nowTick;
        float target = visible ? 1.f : 0.f;
        float stepA = (visible ? (1.f / 120.f) : (1.f / 160.f)) * (float)dt;
        if (g_uiAlpha < target) g_uiAlpha = (g_uiAlpha + stepA > target) ? target : g_uiAlpha + stepA;
        else                    g_uiAlpha = (g_uiAlpha - stepA < target) ? target : g_uiAlpha - stepA;

        bool wantNative = cfg.nativePrompt && (g_followState || (offerGate && g_candidate));
        nativePromptUpdate(wantNative, false);
        if (!cfg.nativePrompt || !g_ctx)
            if (g_uiAlpha > 0.004f) drawFollowUI(prog, g_followState != 0);

        if (cfg.debugHud) drawDebug(g_ride, canAct, wantSpur);

        // the drawn-label prompt must be redrawn every rendered frame or it blinks
        bool redraw = (g_uiAlpha > 0.004f);
        pWait(redraw ? 0 : 50);
    }
    LOG("SteadyRein stopped");
    steerSet(0);
    holdForward(false);
    if (g_brakeDown) { injectDik(g_brakeDik, false); g_brakeDown = false; }
    if (g_tapDown && g_tapReady) {
        INPUT up = {}; up.type = INPUT_KEYBOARD; up.ki.wScan = (WORD)(g_tapDik & 0xFF);
        up.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        if (g_tapDik & 0x80) up.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        SendInput(1, &up, sizeof(INPUT));
        g_tapDown = false;
    }
}

static bool canActPre() {
    int slot = callI(N_GET_LOCAL_SLOT);
    return callI(N_IS_PLAYER_CONTROLLABLE, slot) != 0
        && callI(N_CUTSCENE_IS_PLAYING) == 0;
}

// ---- init -------------------------------------------------------------------
static void doInit(HMODULE hMod) {
    g_pid = GetCurrentProcessId();
    g_t0 = GetTickCount();

    char dir[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(hMod, dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) lstrcpynA(dir, ".\\", MAX_PATH);
    if (char *slash = strrchr(dir, '\\')) *(slash + 1) = 0;
    lstrcpynA(g_modDir, dir, MAX_PATH);
    _snprintf_s(g_logPath, MAX_PATH, _TRUNCATE, "%sSteadyRein.log", g_modDir);

    const char *appdata = getenv("APPDATA");
    if (appdata) _snprintf_s(g_userDir, MAX_PATH, _TRUNCATE,
                             "%s\\.1911\\Red Dead Redemption\\title\\", appdata);

    g_log = fopen(g_logPath, "a");
    LOG("----- launch -----");
    LOG("SteadyRein %s starting (pid %lu)", SR_VERSION, g_pid);

    loadIni();
    armsLoad();

    // Never load the hook ourselves (LoadLibrary inside DllMain can deadlock).
    // Wait for it: other ASIs load around us.
    HMODULE sh = nullptr;
    for (int i = 0; i < 150; i++) {
        sh = GetModuleHandleA("ScriptHookRDR.dll");
        if (sh) break;
        if (i == 20 || i == 60) LOG("waiting for ScriptHookRDR.dll (%d/150)...", i);
        Sleep(200);
    }
    if (!sh) {
        LOG("FATAL: ScriptHookRDR.dll never loaded");
        MessageBoxA(nullptr,
            "SteadyRein needs ScriptHookRDR.\n\n"
            "Both ScriptHookRDR.dll and dinput8.dll must be in the game folder.",
            "SteadyRein " SR_VERSION, MB_ICONERROR | MB_OK);
        return;
    }

    pWait       = (tScriptWait)        GetProcAddress(sh, "?scriptWait@@YAXK@Z");
    pInit       = (tNativeInit)        GetProcAddress(sh, "?nativeInit@@YAX_K@Z");
    pPush       = (tNativePush64)      GetProcAddress(sh, "?nativePush64@@YAX_K@Z");
    pCall       = (tNativeCall)        GetProcAddress(sh, "?nativeCall@@YAPEA_KXZ");
    pDrawText   = (tDrawText)          GetProcAddress(sh, "?drawText@@YAXMMPEBDHHHHHMH@Z");
    pDrawRect   = (tDrawRect)          GetProcAddress(sh, "?drawRect@@YAXMMMMHHHHM@Z");
    pWorldActors= (tWorldGetAllActors) GetProcAddress(sh, "?worldGetAllActors@@YAHPEAHH@Z");
    auto reg    = (tScriptRegister)    GetProcAddress(sh, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z");

    if (!pWait || !pInit || !pPush || !pCall || !reg) {
        LOG("FATAL: ScriptHookRDR exports missing - wrong version?");
        MessageBoxA(nullptr,
            "SteadyRein could not talk to ScriptHookRDR.\nUpdate ScriptHookRDR.dll.",
            "SteadyRein " SR_VERSION, MB_ICONERROR | MB_OK);
        return;
    }
    if (!pDrawText)    LOG("degraded: drawText missing - HUD/label unavailable");
    if (!pWorldActors) LOG("degraded: worldGetAllActors missing - follow disabled");

    if (cfg.mode == 1 && cfg.followKey == cfg.cruiseKey) {
        LOG("config: FollowKey equals CruiseKey - forcing FollowKey to G");
        cfg.followKey = 'G';
    }
    if (cfg.followKey >= VK_F8 && cfg.followKey <= VK_F12) {
        LOG("config: FollowKey %d collides with a debug hotkey - forcing G", cfg.followKey);
        cfg.followKey = 'G';
    }

    g_optionHandlesHold = 0;
    {   // informational only: holding is the maintain path, it cannot climb
        char p[MAX_PATH];
        if (g_userDir[0] && appdata) {
            _snprintf_s(p, MAX_PATH, _TRUNCATE, "%soptions.xml", g_userDir);
            FILE *f = fopen(p, "r");
            if (f) {
                char l[512];
                while (fgets(l, sizeof l, f))
                    if (strstr(l, "bHoldSprintVehicle") && strstr(l, "true")) { g_optionHandlesHold = true; break; }
                fclose(f);
            }
        }
        if (g_optionHandlesHold)
            LOG("note: hold-sprint option is ON; holding is still the maintain path, so the assist stays");
    }

    // The injected key is the only method that ever worked; POP_NEXT_GAIT is a
    // downshift and SIMULATE_PLAYER_INPUT_GAIT is inert on this build.
    setupTapBinding();
    setupBrakeBinding();
    g_camRel = readHorseRelativity();
    LOG("camera: iHorseCameraRelativity=%d (%s), CameraDrive=%d", g_camRel,
        g_camRel == 1 ? "horse-relative" : "camera-relative", cfg.cameraDrive);

    LOG("config: enabled=%d cadence=%d stopAfter=%d gates(stam=%d water=%d crowd=%d combat=%d) "
        "followKey=%d range=%.0f prompt=%d hud=%d tap=%d(dik %u)",
        cfg.enabled, cfg.cadenceMs, cfg.stopAfterIdle, cfg.gateStamina, cfg.gateWater,
        cfg.gateCrowd, cfg.gateCombat, cfg.followKey, cfg.followRange, cfg.promptStyle,
        cfg.debugHud, (int)g_tapReady, (unsigned)g_tapDik);

    reg(hMod, mainLoop);
    LOG("script registered");
}

static DWORD WINAPI initThread(LPVOID p) {
    doInit((HMODULE)p);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hMod, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hMod);
        HANDLE t = CreateThread(nullptr, 0, initThread, hMod, 0, nullptr);
        if (t) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        InterlockedExchange(&g_stop, 1);
        if (g_log) { fflush(g_log); g_log = nullptr; }
    }
    return TRUE;
}























































































































