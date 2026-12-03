// CombatTweaksNG.asi - GTA V Enhanced rebuild of cpast's GTA_Combat_Tweaks (all modules) - v1.0
// * Every patch site is located with a relocation-tolerant signature, so small game updates don't break it.
// * Each feature is validated, applied all-or-nothing and can be switched on/off live (in-game menu).
// * Nothing here terminates the game: anything that doesn't match is skipped and logged.
#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>
#include <cmath>
#include <vector>
#include <string>
#include <map>

#define NG_VERSION "1.0"
static FILE* g_log; static char g_dir[MAX_PATH]; static CRITICAL_SECTION g_logCs; static HMODULE g_self;
static void L(const char* fmt, ...) {
    if (!g_log) return;
    EnterCriticalSection(&g_logCs);
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, fmt); vfprintf(g_log, fmt, a); va_end(a); fputc('\n', g_log); fflush(g_log);
    LeaveCriticalSection(&g_logCs);
}
static std::vector<uint8_t> H(const char* s) { std::vector<uint8_t> v; unsigned x; while (*s) { if (*s==' ') { ++s; continue; } sscanf(s, "%2x", &x); v.push_back((uint8_t)x); s += 2; } return v; }
static std::string Hex(const uint8_t* p, size_t n) { std::string r; char b[4]; for (size_t i=0;i<n;++i){ snprintf(b,4,"%02X ",p[i]); r+=b;} return r; }

// ---------------------------------------------------------------- asm side (hooks.S)
extern "C" {
    extern uint64_t s_f02_ok, s_f02_fail, s_f11_cont, s_f11_take, s_f13_join, s_f13_model, s_f18g_cont, s_f18g_take,
        s_f18p_cont, s_f19_cont, s_f04_orig, s_f14_orig, s_f17b_orig, s_f17c_orig, s_f20_orig, s_f22_orig, s_f06_cont, s_lkp_fn,
        s_f03_vt, s_f03_pool, s_f03_alloc, s_f03_ctor, s_f03_orig;
    extern uint32_t s_f09_rate, s_rng, s_f06_movss; extern uint8_t s_f09_grey;
    extern volatile uint64_t ng_hits[32];
    void st_f02(); void st_f03(); void st_f04(); void st_f09(); void st_f11(); void st_f13m1(); void st_f14(); void st_ret_f08(); void st_ret_f15();
    void st_f16(); void st_f17b(); void st_f17c(); void st_f18g(); void st_f18p(); void st_f19(); void st_f20_swat(); void st_f20_heli();
    void st_f20_boat(); void st_f22(); void st_f06();
}

static uint8_t* g_base; static uint32_t g_stamp;
static char g_iniPath[MAX_PATH];
static int Ini(const char* sec, const char* key, int def) { return (int)GetPrivateProfileIntA(sec, key, def, g_iniPath); }
static float IniF(const char* sec, const char* key, float def) {
    char b[64]; GetPrivateProfileStringA(sec, key, "", b, sizeof b, g_iniPath);
    if (!b[0]) return def;
    char* e; float v = strtof(b, &e); return e == b ? def : v;
}

// ---------------------------------------------------------------- signature scanning
static uint8_t* g_text; static size_t g_textSize;
struct Pat { std::vector<int> b; };
static Pat ParsePat(const char* s) { Pat p; while (*s) { if (*s == ' ') { ++s; continue; } if (s[0] == '?') { p.b.push_back(-1); s += (s[1] == '?') ? 2 : 1; } else { unsigned x; sscanf(s, "%2x", &x); p.b.push_back((int)x); s += 2; } } return p; }
// returns match address if exactly one match in .text, else 0 (count in *n)
static uint8_t* FindUnique(const char* pat, int* n) {
    Pat p = ParsePat(pat); *n = 0; uint8_t* hit = nullptr;
    if (p.b.empty() || p.b[0] < 0) return nullptr;
    const uint8_t first = (uint8_t)p.b[0]; const size_t len = p.b.size();
    uint8_t* cur = g_text; uint8_t* end = g_text + g_textSize - len;
    while (cur < end) {
        cur = (uint8_t*)memchr(cur, first, end - cur); if (!cur) break;
        size_t i = 1; for (; i < len; ++i) if (p.b[i] >= 0 && cur[i] != (uint8_t)p.b[i]) break;
        if (i == len) { if (++*n > 1) return nullptr; hit = cur; }
        ++cur;
    }
    return *n == 1 ? hit : nullptr;
}
struct SigDef { const char* name; const char* pat; uint32_t rva; };   // rva = location in 1.0.1158.16 (informational)
static const SigDef kSigs[] = {
 {"F08_RESET", "C6 05 ?? ?? ?? ?? 00 C6 05 ?? ?? ?? ?? 01 0F 28 74 24 20 0F 28 7C 24 30", 0x1374727},
 {"F08_CALL",  "0F 57 C0 41 0F 2E C4 72 05 E8 ?? ?? ?? ?? 48 8D 4C 24 58", 0x5843A6},
 {"F09_RATE",  "B8 FA 00 00 00 B9 F4 01 00 00 0F 45 C8", 0x12CADD3},
 {"F09_COLOR", "45 31 C0 3C 01 41 83 D0 4F 8B 56 08", 0x12CAE6A},
 {"F05",       "83 B9 E8 08 00 00 01 7F 02 31 C0", 0x17FECCA},
 {"F06",       "88 C8 48 8D 0D ?? ?? ?? ?? F3 0F 10 14 81 EB 08 F3 0F 10 15 ?? ?? ?? ?? 0F 28 D8 F3 0F 5C DA F3 0F C2 D0 01 0F 54 DA F3 0F 10 25 ?? ?? ?? ?? 0F 55 D4 0F 56 D3 F3 0F 58 F2 0F 2E F0 76 16", 0x12E1060},
 {"F21",       "66 83 F8 06 75 28 83 F9 1D 77 0A BA 40 00 00 28 0F A3 CA 72 28 48 8B 97 B8 10 00 00 48 85 D2 74 0D 80 BA 4C 01 00 00 00 0F 85 ?? ?? ?? ?? 83 F9 1D 77 30 BA 40 00 00 28 0F A3 CA 73 26", 0x1639D71},
 {"F15",       "48 89 F1 E8 ?? ?? ?? ?? 48 83 BE B8 10 00 00 00 74 25 48 8B 86 A0 10 00 00", 0xD4F400},
 {"F20_SWAT",  "8B 15 ?? ?? ?? ?? 48 89 F9 E8 ?? ?? ?? ?? 40 84 ED 75 0E 48 8B 87 A0 10 00 00 83 A0 E4 0B 00 00 F7 48 0F BE 86 A1 0C 00 00 38 86 A0 0C 00 00 76 0A 48 8B 9C C6 A8 0C 00 00", 0xE8E366},
 {"F20_DRIVER","8B 15 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 48 89 F1 E8 ?? ?? ?? ?? 48 85 C0 74 25", 0x12F1746},
 {"F20_HELI",  "8B 11 48 89 D9 E8 ?? ?? ?? ?? 80 7B 28 04 75 4B", 0x12E6778},
 {"F20_BOAT",  "8B 15 ?? ?? ?? ?? 48 89 D9 E8 ?? ?? ?? ?? 80 7B 28 04 75 4B", 0x12EAE51},
 {"F11",       "48 8B 41 20 83 B8 7C 05 00 00 00 78 0D 31 C0", 0xE8A03A},
 {"F12",       "48 8B 41 20 0F B7 40 6C 39 05 ?? ?? ?? ?? 74 18 39 05 ?? ?? ?? ?? 74 10 39 05 ?? ?? ?? ?? 74 08 39 05 ?? ?? ?? ?? 75 73 48 89 F9", 0xF14174},
 {"F13",       "BB 03 00 00 00 BA 02 00 00 00 39 05 ?? ?? ?? ?? 74 35 39 05 ?? ?? ?? ?? 74 2D BB 07 00 00 00 BA 06 00 00 00 39 05 ?? ?? ?? ?? 74 1B 39 05 ?? ?? ?? ?? 74 13 31 ED", 0xF141DB},
 {"F14",       "40 B5 01 48 89 F9 41 B0 01 41 89 F1 E8 ?? ?? ?? ?? 44 89 74 24 38", 0xF1425B},
 {"F14_OWNER", "83 F8 03 0F 8C ?? ?? ?? ?? 48 89 CE 8B 81 90 00 00 00", 0x12E795E},
 {"F16",       "31 DB 4C 8D 74 24 50 4C 8D 7C 24 28 4C 8D 64 24 48 BD 00 00 FF 1F 4C 8D 6C 24 40 0F 1F 80 00 00 00 00 48 8B 87 00 03 00 00", 0xD7083E},
 {"F17A",      "C7 84 24 D5 00 00 00 00 00 00 00 B8 FF FF FF FF 48 89 84 24 B0 00 00 00", 0x12F26B8},
 {"F17B",      "4C 8D 44 24 28 E8 ?? ?? ?? ?? 84 C0 0F 84 ?? ?? ?? ?? 8B 54 24 28 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ??", 0x12E97E2},
 {"F17C",      "8B 54 24 28 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ??", 0x12E97F4},
 {"F22",       "48 89 EA E8 ?? ?? ?? ?? 8D 48 FF 83 F9 01", 0x12E997B},
 {"F01",       "F6 87 15 09 00 00 80 75 0B B0 01 83 B9 28 0C 00 00 0D 74 5B", 0x1873342},
 {"F02",       "83 B8 28 0C 00 00 05 0F 85 ?? ?? ?? ?? 48 8B 8E B8 10 00 00", 0x16C91B8},
 {"F04",       "B9 3F 00 F8 00 E8 ?? ?? ?? ?? 44 0F 28 C0 48 8D 54 24 48 48 89 F1", 0xE24B31},
 {"F18G",      "48 8B 47 20 F6 80 85 05 00 00 10 75 18 48 8B 8B B8 10 00 00", 0x16CEB23},
 {"F18P",      "48 8B 47 20 0F B6 80 85 05 00 00 24 10 C0 E8 04 40 08 C5", 0x16D130A},
 {"F19",       "8B 8F 28 0C 00 00 83 F9 02 73 74 B9 08 00 00 00", 0xD68577},
 {"F10",       "49 89 F8 4D 89 F9 E8 ?? ?? ?? ?? 66 41 83 3F FF 74 19", 0xD3F4B1},
 {"F07",       "8B 44 24 60 85 C0 0F 84 ?? ?? ?? ?? 41 85 45 00", 0x10F64FB},
 {"F03",       "48 8B 0D ?? ?? ?? ?? BA D0 00 00 00 41 B8 10 00 00 00 E8 ?? ?? ?? ?? 48 89 C6 48 85 C0 75 01 CC C6 44 24 20 00 48 89 F1 4C 89 FA 49 89 D8 45 31 C9 E8 ?? ?? ?? ?? 4C 89 E1", 0x1AE7D73},
 {"F03_CTOR",  "56 57 55 53 48 83 EC 38 0F 29 74 24 20 0F 28 F3 44 89 C5 48 89 D7 48 89 CE E8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 06 48 8D 9E 90 00 00 00", 0x1ACB8A0},
 {"RADIUS",    "66 83 3D ?? ?? ?? ?? 06 75 25 48 8D 15 ?? ?? ?? ?? EB 14 0F 57 F6 66 83 3D ?? ?? ?? ?? 06 75 0F 48 8D 15 ?? ?? ?? ?? 48 8B 12 F3 0F 10 34 82", 0x12CAC82},
};
static std::map<std::string, uint8_t*> g_sig;
static uint8_t* Sig(const char* n) { auto it = g_sig.find(n); return it == g_sig.end() ? nullptr : it->second; }
static uint8_t* Rip(uint8_t* insEnd, uint8_t* dispAt) { int32_t d; memcpy(&d, dispAt, 4); return insEnd + d; }
static uint8_t* Rel8(uint8_t* at) { return at + 1 + (int8_t)*at; }

// ---------------------------------------------------------------- near memory (thunks + data), within +-2 GB of the game
static uint8_t* g_near; static size_t g_thunkUsed; static const size_t kNearData = 0x800;
static float* g_snapTable; static float* g_snapConst;
static bool AllocNear() {
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    uintptr_t size = nt->OptionalHeader.SizeOfImage;
    uintptr_t lo = (uintptr_t)g_base + size > 0x7FF00000ull ? (uintptr_t)g_base + size - 0x7FF00000ull : 0x10000, hi = (uintptr_t)g_base + 0x7FF00000ull;
    SYSTEM_INFO si; GetSystemInfo(&si); uintptr_t gran = si.dwAllocationGranularity;
    for (uintptr_t p = ((uintptr_t)g_base - gran) & ~(gran - 1); p > lo && p > gran; p -= gran)
        if ((g_near = (uint8_t*)VirtualAlloc((void*)p, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))) break;
    if (!g_near) for (uintptr_t p = ((uintptr_t)g_base + size + gran) & ~(gran - 1); p < hi; p += gran)
        if ((g_near = (uint8_t*)VirtualAlloc((void*)p, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))) break;
    if (!g_near) return false;
    g_snapTable = (float*)(g_near + kNearData); g_snapConst = g_snapTable + 4;
    g_snapTable[0] = g_snapTable[1] = 120.f; *g_snapConst = 120.f;
    return true;
}
static uintptr_t Thunk(void* target) {
    if (!g_near || g_thunkUsed + 16 > kNearData) return 0;
    uint8_t* t = g_near + g_thunkUsed; g_thunkUsed += 16;
    t[0] = 0xFF; t[1] = 0x25; *(uint32_t*)(t + 2) = 0; *(uint64_t*)(t + 6) = (uint64_t)target; t[14] = 0xCC; t[15] = 0xCC;
    FlushInstructionCache(GetCurrentProcess(), t, 16);
    return (uintptr_t)t;
}
static bool Rel32(uintptr_t from, uintptr_t to, int32_t& out) {
    int64_t d = (int64_t)to - (int64_t)from; if (d < INT32_MIN || d > INT32_MAX) return false; out = (int32_t)d; return true;
}

// ---------------------------------------------------------------- features
struct Span { uint8_t* at; std::vector<uint8_t> orig, patch; bool overlapF06L = false; };
struct Feature {
    const char* id; const char* name; const char* sec; const char* key; int def;
    std::vector<Span> spans; bool applied = false; std::string err;
};
static std::vector<Feature> g_fs;
static Feature* FindF(const char* id) { for (auto& f : g_fs) if (!strcmp(f.id, id)) return &f; return nullptr; }

static bool WriteBytes(uint8_t* p, const uint8_t* src, size_t n) {
    DWORD old; if (!VirtualProtect(p, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    // write the tail first and the first byte last, so the site only becomes "live" once complete
    if (n > 1) memcpy(p + 1, src + 1, n - 1);
    *(volatile uint8_t*)p = src[0];
    DWORD tmp; VirtualProtect(p, n, old, &tmp); FlushInstructionCache(GetCurrentProcess(), p, n);
    return memcmp(p, src, n) == 0;
}
static void Need(Feature& f, uint8_t* p, const char* sig) { if (!p && f.err.empty()) f.err = std::string("signature ") + sig + " not found"; }
static void AddBytes(Feature& f, uint8_t* at, const char* orig, const char* patch) {
    if (!f.err.empty()) return;
    auto o = H(orig);
    if (memcmp(at, o.data(), o.size())) { f.err = "unexpected bytes " + Hex(at, o.size()); return; }
    f.spans.push_back({at, o, H(patch)});
}
static void AddRaw(Feature& f, uint8_t* at, std::vector<uint8_t> patch) { if (!f.err.empty()) return; f.spans.push_back({at, std::vector<uint8_t>(at, at + patch.size()), patch}); }
static void AddJmp(Feature& f, uint8_t* at, size_t len, void* stub) {
    if (!f.err.empty()) return;
    uintptr_t th = Thunk(stub); int32_t r;
    if (!th || !Rel32((uintptr_t)at + 5, th, r)) { f.err = "no near thunk"; return; }
    std::vector<uint8_t> p(len, 0x90); p[0] = 0xE9; memcpy(&p[1], &r, 4); AddRaw(f, at, p);
}
static void AddCall(Feature& f, uint8_t* at, size_t len, void* stub, const char* tail) {
    if (!f.err.empty()) return;
    uintptr_t th = Thunk(stub); int32_t r;
    if (!th || !Rel32((uintptr_t)at + 5, th, r)) { f.err = "no near thunk"; return; }
    std::vector<uint8_t> p(len, 0x90); p[0] = 0xE8; memcpy(&p[1], &r, 4); auto t = H(tail); memcpy(&p[5], t.data(), t.size()); AddRaw(f, at, p);
}
static void AddCallRetarget(Feature& f, uint8_t* at, void* stub, uint64_t* origSlot) {
    if (!f.err.empty()) return;
    if (at[0] != 0xE8) { f.err = "no call at site"; return; }
    uint64_t target = (uint64_t)Rip(at + 5, at + 1);
    if (origSlot) { if (*origSlot && *origSlot != target) { f.err = "call targets differ between sites"; return; } *origSlot = target; }
    uintptr_t th = Thunk(stub); int32_t r;
    if (!th || !Rel32((uintptr_t)at + 5, th, r)) { f.err = "no near thunk"; return; }
    std::vector<uint8_t> p(at, at + 5); memcpy(&p[1], &r, 4); AddRaw(f, at, p);
}
static void AddDisp(Feature& f, uint8_t* insEnd, uint8_t* dispAt, void* newTarget) {   // retarget a RIP-relative operand
    if (!f.err.empty()) return;
    int32_t r; if (!Rel32((uintptr_t)insEnd, (uintptr_t)newTarget, r)) { f.err = "near data out of range"; return; }
    std::vector<uint8_t> p(4); memcpy(p.data(), &r, 4); AddRaw(f, dispAt, p);
}

static bool F06LActive() { Feature* l = FindF("F06L"); return l && l->applied; }
static bool SkipSpan(const Span& s) { return s.overlapF06L && F06LActive(); }
static void AfterToggle(Feature& f);
static bool Apply(Feature& f) {
    if (f.applied) return true;
    if (!f.err.empty()) return false;
    if (!strcmp(f.id, "F06L")) { Span& s = f.spans[0]; s.orig.assign(s.at, s.at + s.orig.size()); }   // snapshot (F06 may own a byte inside)
    for (auto& s : f.spans) if (!SkipSpan(s) && memcmp(s.at, s.orig.data(), s.orig.size())) {
        L("  %s not applied: bytes at %p are %s(expected %s)", f.id, s.at, Hex(s.at, s.orig.size()).c_str(), Hex(s.orig.data(), s.orig.size()).c_str());
        return false;
    }
    size_t done = 0;
    for (; done < f.spans.size(); ++done) { auto& s = f.spans[done]; if (!SkipSpan(s) && !WriteBytes(s.at, s.patch.data(), s.patch.size())) break; }
    if (done != f.spans.size()) {
        L("  %s FAILED writing (error %lu) - rolled back", f.id, GetLastError());
        for (size_t i = 0; i < done; ++i) if (!SkipSpan(f.spans[i])) WriteBytes(f.spans[i].at, f.spans[i].orig.data(), f.spans[i].orig.size());
        return false;
    }
    f.applied = true; AfterToggle(f); return true;
}
static bool Revert(Feature& f) {
    if (!f.applied) return true;
    for (auto& s : f.spans) if (!SkipSpan(s) && memcmp(s.at, s.patch.data(), s.patch.size())) {
        L("  %s not reverted: site %p was changed by something else", f.id, s.at); return false;
    }
    std::vector<uint8_t> fix;
    for (auto& s : f.spans) {
        if (SkipSpan(s)) continue;
        std::vector<uint8_t> o = s.orig;
        if (!strcmp(f.id, "F06L")) { Feature* six = FindF("F06"); if (six) o[5] = six->applied ? 0x10 : 0x58; }   // addss/movss byte owned by F06
        WriteBytes(s.at, o.data(), o.size());
    }
    f.applied = false; AfterToggle(f); return true;
}
static void AfterToggle(Feature& f) { if (!strcmp(f.id, "F06")) s_f06_movss = f.applied ? 1 : 0; }

// ---------------------------------------------------------------- C++ hook bodies
typedef uint64_t (*EventCheckFn)(void*, uint8_t*, void*, uint8_t*);
static EventCheckFn g_f10Orig; static float g_smokeRange = 10.0625f;
static uint64_t F10_Hook(void* a, uint8_t* ped, void* ev, uint8_t* out) {
    InterlockedIncrement64((volatile LONG64*)&ng_hits[19]);
    if (ped && ev && out) {
        void** vt = *(void***)ev;
        if (vt && vt[9]) {
            int id = ((int (*)(void*))vt[9])(ev);
            float range; memcpy(&range, (uint8_t*)ev + 0x60, 4);
            if (id == 88 && (ped[0x18A] & 1) && range == g_smokeRange) { InterlockedIncrement64((volatile LONG64*)&ng_hits[20]); *(uint16_t*)out = 0xFFFF; out[2] = 0; return 0; }
        }
    }
    return g_f10Orig(a, ped, ev, out);
}

static int g_lkpPeriodic, g_lkpDistance; static int g_lkpIntervalS = 30; static float g_lkpRadius = 100.f, g_lkpMaxDist = 100.f;
static uint64_t g_lkpLast; static uint8_t* g_lkpWanted; static uint32_t g_lkpRng = 0x1234567;
static float Rand01() { g_lkpRng ^= g_lkpRng << 13; g_lkpRng ^= g_lkpRng >> 17; g_lkpRng ^= g_lkpRng << 5; return (g_lkpRng >> 8) / 16777216.f; }
extern "C" void LkpTick(uint8_t* wanted, float* pos) {
    if (!wanted || !pos) return;
    uint64_t now = GetTickCount64(), iv = (uint64_t)g_lkpIntervalS * 1000;
    if (wanted != g_lkpWanted || now - g_lkpLast > 10 * iv + 60000) { g_lkpWanted = wanted; g_lkpLast = now; return; }
    float* lkp = (float*)(wanted + 0x70);
    float dx = lkp[0] - pos[0], dy = lkp[1] - pos[1], dz = lkp[2] - pos[2];
    bool due = (g_lkpPeriodic && now - g_lkpLast >= iv) || (g_lkpDistance && dx*dx + dy*dy + dz*dz > g_lkpMaxDist * g_lkpMaxDist);
    if (!due) return;
    float ox, oy; int n = 0;
    do { ox = (Rand01() * 2.f - 1.f) * g_lkpRadius; oy = (Rand01() * 2.f - 1.f) * g_lkpRadius; } while (ox*ox + oy*oy > g_lkpRadius*g_lkpRadius && ++n < 16);
    lkp[0] = pos[0] + ox; lkp[1] = pos[1] + oy; lkp[2] = pos[2];
    g_lkpLast = now; ng_hits[21]++;
}

// ---------------------------------------------------------------- search radius per wanted level (dispatch.meta arrays)
static uint8_t* g_radArr[2];                 // atArray<float> headers (ptr, u16 count)
static float g_radOrig[2][6]; static float* g_radSeenPtr[2]; static float g_radOverride[6];   // index = stars
static float g_radDisplay[6];
static void RadiusTick() {
    for (int a = 0; a < 2; ++a) {
        if (!g_radArr[a]) continue;
        float* p = *(float**)g_radArr[a]; uint16_t cnt = *(uint16_t*)(g_radArr[a] + 8);
        if (!p || cnt != 6) continue;
        if (p != g_radSeenPtr[a]) { memcpy(g_radOrig[a], p, sizeof(float) * 6); g_radSeenPtr[a] = p; L("Search radius table %d from dispatch.meta: %.0f %.0f %.0f %.0f %.0f", a, p[1], p[2], p[3], p[4], p[5]); }
        for (int s = 1; s <= 5; ++s) { float w = g_radOverride[s] > 0 ? g_radOverride[s] : g_radOrig[a][s]; if (p[s] != w) p[s] = w; if (a == 0) g_radDisplay[s] = g_radOrig[a][s]; }
    }
}

// ---------------------------------------------------------------- statistics
static const char* kHitNames[] = { "F02 sub weapon switch", "F04 sub searchlight", "F09 radius colour", "F11 non-law police vehicle check",
    "F13 SWAT mode-1 seating", "F14 SWAT seat call", "F08 radius side-effect suppressed", "F16 occupant pick",
    "F17 roadblock descriptor", "F17 roadblock node lookup", "F18 window check (gun)", "F18 window check (projectile)",
    "F19 ATV dismount check", "F20 SWAT car loadout", "F20 helicopter loadout", "F20 boat loadout", "F22 roadblock props",
    "F06 LKP hook", "F15 ambient loadout suppressed", "F10 event check", "F10 smoke event blocked", "F06 LKP refreshed",
    "F03 sub goto task", "F03 combat task given", "Store alarms centred on store" };
static uint64_t g_lastHitSum = ~0ull;
static void Stats(const char* when, bool force) {
    uint64_t sum = 0; for (int i = 0; i < 25; ++i) sum += ng_hits[i];
    if (!force && sum == g_lastHitSum) return;
    g_lastHitSum = sum;
    std::string s;
    for (int i = 0; i < 25; ++i) if (ng_hits[i]) { char b[96]; snprintf(b, sizeof b, "%s=%llu; ", kHitNames[i], (unsigned long long)ng_hits[i]); s += b; }
    L("Hook activity (%s): %s", when, s.empty() ? "none yet" : s.c_str());
}
static void Verify(const char* when) {
    int bad = 0;
    for (auto& f : g_fs) if (f.applied) for (auto& s : f.spans)
        if (!SkipSpan(s) && memcmp(s.at, s.patch.data(), s.patch.size())) { ++bad; L("  %s: patch at %p was REVERTED by the game (%s)", f.id, s.at, when); f.applied = false; }
    if (bad) L("Integrity check (%s): %d patch(es) reverted", when, bad);
}

// ---------------------------------------------------------------- settings
static int g_compatSre; static bool g_compatAuto = true;
static int g_smartCops = 0, g_hiddenEscapeMs = 180000, g_hiddenPerStarMs = 60000; static int g_normalEscapeS[6] = {0, 30, 45, 60, 75, 90}; static float g_spawnMul = 0.9f;   // [WantedRadius] / [PoliceSearch]   // [Compatibility] StoreRobberyEnhanced = auto/1/0
static int g_vanillaStores = 1; static float g_storeRadius = 30.f;   // [StoreRobberies]
static int g_wrRate = 1000, g_swatSeat = 1, g_swatMode = 2, g_menuKey = VK_F7;
static void SetFlashRate(int r) {
    if (r < 100) r = 100; if (r > 5000) r = 5000; if (r == 500) r = (r > g_wrRate) ? 600 : 400;
    g_wrRate = r; s_f09_rate = (uint32_t)r;
    if (Feature* f = FindF("F09")) for (auto& s : f->spans) if (s.patch.size() == 4) {
        memcpy(s.patch.data(), &r, 4); if (f->applied) WriteBytes(s.at, s.patch.data(), 4);
    }
}
static int ParseKey(const char* s) {
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') { int n = atoi(s + 1); if (n >= 1 && n <= 24) return VK_F1 + n - 1; }
    if (!_stricmp(s, "INSERT")) return VK_INSERT; if (!_stricmp(s, "HOME")) return VK_HOME; if (!_stricmp(s, "END")) return VK_END;
    if (!_stricmp(s, "PAGEUP")) return VK_PRIOR; if (!_stricmp(s, "PAGEDOWN")) return VK_NEXT;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) return (int)strtol(s, nullptr, 16);
    if (strlen(s) == 1 && isalnum((unsigned char)s[0])) return toupper((unsigned char)s[0]);
    return VK_F7;
}
static bool SaveIni() {
    char tmp[MAX_PATH]; snprintf(tmp, MAX_PATH, "%s.tmp", g_iniPath);
    if (!CopyFileA(g_iniPath, tmp, FALSE)) { HANDLE h = CreateFileA(tmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false; CloseHandle(h); }
    SetFileAttributesA(tmp, FILE_ATTRIBUTE_NORMAL);
    char b[32];
    for (auto& f : g_fs) if (f.key) WritePrivateProfileStringA(f.sec, f.key, f.applied ? "1" : "0", tmp);
    snprintf(b, sizeof b, "%d", g_swatSeat); WritePrivateProfileStringA("Dispatch", "SwatSeatingOverride", b, tmp);
    snprintf(b, sizeof b, "%d", g_swatMode); WritePrivateProfileStringA("Dispatch", "SwatStraphangerMode", b, tmp);
    snprintf(b, sizeof b, "%d", g_wrRate); WritePrivateProfileStringA("WantedRadius", "OutOfSightFlashRate", b, tmp);
    for (int s = 1; s <= 5; ++s) { char k[32]; snprintf(k, sizeof k, "SearchRadiusStar%d", s); snprintf(b, sizeof b, "%.0f", g_radOverride[s]); WritePrivateProfileStringA("WantedRadius", k, b, tmp); }
    WritePrivateProfileStringA("PoliceSearch", "EnablePeriodicLKPRefresh", g_lkpPeriodic ? "1" : "0", tmp);
    WritePrivateProfileStringA("PoliceSearch", "EnableDistanceBasedLKPRefresh", g_lkpDistance ? "1" : "0", tmp);
    WritePrivateProfileStringA("Compatibility", "StoreRobberyEnhanced", g_compatAuto ? "auto" : g_compatSre ? "1" : "0", tmp);
    WritePrivateProfileStringA("StoreRobberies", "PinSearchToStore", g_vanillaStores ? "1" : "0", tmp);
    WritePrivateProfileStringA("PoliceSearch", "SmartCopsMode", g_smartCops ? "1" : "0", tmp);
    WritePrivateProfileStringA(nullptr, nullptr, nullptr, tmp);   // flush profile cache
    wchar_t wt[MAX_PATH], wi[MAX_PATH]; MultiByteToWideChar(CP_ACP, 0, tmp, -1, wt, MAX_PATH); MultiByteToWideChar(CP_ACP, 0, g_iniPath, -1, wi, MAX_PATH);
    bool ok = MoveFileExW(wt, wi, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    L("Settings saved to CombatTweaksNG.ini: %s", ok ? "ok" : "FAILED");
    return ok;
}

// ---------------------------------------------------------------- ScriptHookV menu
typedef void (*KeyboardHandler)(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL);
static void (*shvScriptRegister)(HMODULE, void (*)());
static void (*shvScriptWait)(DWORD);
static void (*shvKeyboardHandlerRegister)(KeyboardHandler);
static void (*shvNativeInit)(UINT64);
static void (*shvNativePush64)(UINT64);
static PUINT64 (*shvNativeCall)();
static void N(uint64_t h) { shvNativeInit(h); }
static void P(uint64_t v) { shvNativePush64(v); }
static void PF(float f) { uint64_t v = 0; memcpy(&v, &f, 4); shvNativePush64(v); }
static void C() { shvNativeCall(); }
static void DrawRect(float x, float y, float w, float h, int r, int g, int b, int a) { N(0x3A618A217E5154F0); PF(x); PF(y); PF(w); PF(h); P(r); P(g); P(b); P(a); P(0); C(); }
static void DrawText(const char* t, float x, float y, float sc, int r, int g, int b, int a, float rightEdge = 0, int font = 4, bool centre = false, bool outline = false) {
    N(0x66E0276CC5F6B9DA); P(font); C();                              // SET_TEXT_FONT
    N(0x07C837F9A01C34C9); PF(sc); PF(sc); C();                       // SET_TEXT_SCALE
    N(0xBE6B23FFA53FB442); P(r); P(g); P(b); P(a); C();               // SET_TEXT_COLOUR
    if (outline) { N(0x2513DFB0FB8400FE); C(); }                      // SET_TEXT_OUTLINE
    if (centre) { N(0xC02F4DBFB51D988B); P(1); C(); }                 // SET_TEXT_CENTRE
    if (rightEdge > 0) { N(0x6B3C4650BC8BEE47); P(1); C(); N(0x63145D9C883A1A70); PF(0.f); PF(rightEdge); C(); }  // right justify + wrap
    N(0x25FBB336DF1804CB); P((uint64_t)"STRING"); C();                // BEGIN_TEXT_COMMAND_DISPLAY_TEXT
    N(0x6C188BE134E074AA); P((uint64_t)t); C();                       // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    N(0xCD015E5BB0D96A57); PF(x); PF(y); P(0); C();                   // END_TEXT_COMMAND_DISPLAY_TEXT
}
// The game takes at most 99 characters per text component: longer texts go in as several components, split at spaces.
// Use with the "CELL_EMAIL_BCON" text label (ten ~a~ slots) instead of "STRING" (one slot).
static void AddLongText(const char* t) {
    static char chunks[10][100]; int k = 0;     // separate buffers, in case the game reads them only when the text is drawn
    size_t n = strlen(t), i = 0;
    while (i < n && k < 10) {
        char* chunk = chunks[k++];
        size_t len = n - i;
        if (len > 95) { len = 95; while (len > 40 && t[i + len] != ' ') --len; if (t[i + len] == ' ') ++len; }
        memcpy(chunk, t + i, len); chunk[len] = 0;
        N(0x6C188BE134E074AA); P((uint64_t)chunk); C();                                        // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
        i += len;
    }
}
static void DisableControl(int c) { N(0xFE99B66D079CF6BC); P(0); P(c); P(1); C(); }

enum ItemKind { IK_SMART, IK_VANILLA_STORES, IK_COMPAT_SRE, IK_FEATURE, IK_SWAT, IK_RATE, IK_RADIUS, IK_LKP_P, IK_LKP_D, IK_SAVE, IK_HEADER };
struct Item { ItemKind k; const char* label; const char* fid; int star; };
static std::vector<Item> g_items;
static bool g_menuOpen; static int g_sel; static int g_top; static char g_toast[96]; static uint64_t g_toastUntil;
static CRITICAL_SECTION g_keyCs; static std::vector<int> g_keys;

static void Toast(const char* s) { snprintf(g_toast, sizeof g_toast, "%s", s); g_toastUntil = GetTickCount64() + 2500; }
static void BuildMenu() {
    auto F = [&](const char* label, const char* id) { if (FindF(id)) g_items.push_back({IK_FEATURE, label, id, 0}); };
    auto Hd = [&](const char* label) { g_items.push_back({IK_HEADER, label, nullptr, 0}); };
    Hd("Wanted radius");
    F("GTA IV search area", "F08"); F("Grey flash when unseen", "F09"); g_items.push_back({IK_RATE, "Grey flash interval", nullptr, 0});
    for (int s = 1; s <= 5; ++s) { static const char* n[] = {"", "Search radius 1 star", "Search radius 2 stars", "Search radius 3 stars", "Search radius 4 stars", "Search radius 5 stars"}; g_items.push_back({IK_RADIUS, n[s], nullptr, s}); }
    Hd("Police");
    g_items.push_back({IK_SMART, "Smart Cops Mode", nullptr, 0});
    F("Arrests above one star", "F05"); F("No psychic police", "F06"); F("Normal weapon selection", "F21");
    F("Ambient cops: own loadout", "F15"); F("Dispatch crews: own loadouts", "F20");
    g_items.push_back({IK_LKP_P, "LKP refresh: periodic", nullptr, 0}); g_items.push_back({IK_LKP_D, "LKP refresh: distance", nullptr, 0});
    Hd("Dispatch");
    F("Non-law police vehicles allowed", "F11"); F("Any SWAT vehicle model", "F12"); g_items.push_back({IK_SWAT, "SWAT seating", nullptr, 0});
    F("Four-officer SWAT cars", "F14"); F("Random vehicle occupants", "F16"); F("Dirt-road roadblocks", "F17"); F("Roadblocks without cones", "F22");
    Hd("Vehicles");
    F("Boat weapons", "F01"); F("Sub weapon auto-switch", "F02"); F("Sub daytime searchlights", "F04"); F("Sub AI weapons (experimental)", "F03");
    F("Keep bullet-resistant windows", "F18"); F("ATV cops can dismount", "F19");
    Hd("Other");
    F("Gas-mask peds ignore tear gas", "F10"); F("Scenario forced props", "F07");
    Hd("Store robberies");
    g_items.push_back({IK_VANILLA_STORES, "Police search starts at the store", nullptr, 0});
    g_items.push_back({IK_COMPAT_SRE, "StoreRobberyEnhanced robberies", nullptr, 0});
    g_items.push_back({IK_SAVE, "Save settings to INI", nullptr, 0});
}
static void ApplySwat() {
    for (const char* id : {"F13_0", "F13_1", "F13_2"}) if (Feature* f = FindF(id)) Revert(*f);
    if (g_swatSeat) { char id[8]; snprintf(id, sizeof id, "F13_%d", g_swatMode); if (Feature* f = FindF(id)) Apply(*f); }
}
static void SetLkp(int periodic, int distance) {
    g_lkpPeriodic = periodic; g_lkpDistance = distance;
    if (Feature* f = FindF("F06L")) { if (periodic || distance) Apply(*f); else Revert(*f); }
}
static void Activate(Item& it, int dir) {   // dir: 0 = enter, -1/+1 = left/right
    char b[96];
    switch (it.k) {
    case IK_FEATURE: {
        Feature* f = FindF(it.fid); if (!f) break;
        if (!f->err.empty()) { Toast("Not available in this game version"); break; }
        bool ok = f->applied ? Revert(*f) : Apply(*f);
        snprintf(b, sizeof b, "%s %s", it.label, ok ? (f->applied ? "ON" : "OFF") : "- change failed (see log)"); Toast(b);
        L("Menu: %s -> %s", f->id, f->applied ? "ON" : "OFF"); break; }
    case IK_SWAT: {
        int v = g_swatSeat ? g_swatMode + 1 : 0;   // 0 = game default, 1..3 = modes 0..2
        v = (v + (dir < 0 ? 3 : 1)) % 4; g_swatSeat = v != 0; if (v) g_swatMode = v - 1; ApplySwat();
        L("Menu: SWAT seating -> %s", g_swatSeat ? (g_swatMode == 0 ? "mode 0" : g_swatMode == 1 ? "mode 1" : "mode 2") : "game default"); break; }
    case IK_RATE: SetFlashRate(g_wrRate + (dir < 0 ? -100 : 100)); break;
    case IK_RADIUS: { float& o = g_radOverride[it.star]; float base = o > 0 ? o : g_radDisplay[it.star];
        if (dir == 0) o = 0; else { o = base + dir * 10.f; if (o < 10) o = 10; if (o > 2000) o = 2000; }
        RadiusTick(); break; }
    case IK_SMART:
        g_smartCops = !g_smartCops; L("Menu: Smart Cops Mode -> %s", g_smartCops ? "ON" : "OFF");
        Toast(g_smartCops ? "Smart Cops on: stars hold inside the search area"
                          : "Smart Cops off: normal GTA V escape");
        break;
    case IK_VANILLA_STORES: g_vanillaStores = !g_vanillaStores; L("Menu: store robbery search pinning -> %s", g_vanillaStores ? "ON" : "OFF"); break;
    case IK_COMPAT_SRE: g_compatAuto = false; g_compatSre = !g_compatSre; L("Menu: StoreRobberyEnhanced compatibility -> %s", g_compatSre ? "ON" : "OFF"); break;
    case IK_LKP_P: SetLkp(!g_lkpPeriodic, g_lkpDistance); break;
    case IK_LKP_D: SetLkp(g_lkpPeriodic, !g_lkpDistance); break;
    case IK_SAVE: Toast(SaveIni() ? "Saved to CombatTweaksNG.ini" : "Saving failed (see log)"); break;
    default: break;
    }
}
static std::string ValueOf(const Item& it) {
    char b[64];
    switch (it.k) {
    case IK_FEATURE: { Feature* f = FindF(it.fid); if (!f || !f->err.empty()) return "n/a"; return f->applied ? "ON" : "OFF"; }
    case IK_SWAT: if (!g_swatSeat) return "Game default"; return g_swatMode == 0 ? "< All hang on >" : g_swatMode == 1 ? "< FBI2/SHERIFF2 hang >" : "< All seated >";
    case IK_RATE: snprintf(b, sizeof b, "< %d ms >", g_wrRate); return b;
    case IK_RADIUS: if (g_radOverride[it.star] > 0) snprintf(b, sizeof b, "< %.0f m >", g_radOverride[it.star]);
                    else if (g_radDisplay[it.star] > 0) snprintf(b, sizeof b, "< %.0f m (meta) >", g_radDisplay[it.star]); else snprintf(b, sizeof b, "< meta >"); return b;
    case IK_SMART: return g_smartCops ? "ON" : "OFF";
    case IK_VANILLA_STORES: return g_vanillaStores ? "ON" : "OFF";
    case IK_COMPAT_SRE: return g_compatSre ? "ON" : "OFF";   // auto shows its current result
    case IK_LKP_P: return g_lkpPeriodic ? "ON" : "OFF";
    case IK_LKP_D: return g_lkpDistance ? "ON" : "OFF";
    default: return "";
    }
}
static void MoveSel(int d) {
    int n = (int)g_items.size();
    for (int i = 0; i < n; ++i) { g_sel = (g_sel + d + n) % n; if (g_items[g_sel].k != IK_HEADER) break; }
}
static void OnKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (isUpNow) return;
    EnterCriticalSection(&g_keyCs); if (g_keys.size() < 64) g_keys.push_back((int)key); LeaveCriticalSection(&g_keyCs);
}
// Menu style: flat dark panel, blue accent, pill-shaped value badges (all drawn with rectangles + font 4)
static const int AR = 58, AG = 150, AB = 255;   // accent colour
// Plain-language explanation of the highlighted menu item, shown in a panel attached to the right of the menu.
static const char* Describe(const Item& it) {
    if (it.k == IK_FEATURE && it.fid) {
        static const std::map<std::string, const char*> d = {
            {"F08", "When the police lose sight of you, they search a circle on the map around where they last saw you, like in GTA IV. Get out of the circle without being seen to get away."},
            {"F09", "The search circle flashes grey while the police can't see you and red/blue when they can, so you always know whether you've been spotted."},
            {"F05", "Police can arrest you at two stars and above, instead of only shooting at you. For it to work fully you also have to edit two game files yourself: the hostility levels in combattasks.ymt, and the BF_CanBust flag on the SWAT combat behaviours in combatbehaviour.meta."},
            {"F06", "No psychic police. They search where they last saw you, instead of the search quietly drifting towards where you really are. Hiding actually works."},
            {"F21", "Cops, SWAT and soldiers choose their weapons normally, instead of always pulling out their strongest gun."},
            {"F15", "Street cops carry the weapons from their own loadout in the game's data, instead of everyone getting the same standard cop loadout."},
            {"F20", "SWAT cars, police and SWAT helicopters and police boats keep the weapons set in the game's data, instead of a forced loadout."},
            {"F11", "Police cars and boats that aren't marked as law enforcement in the game's data can still be dispatched. Lets add-on police vehicles respond."},
            {"F12", "Any vehicle in the SWAT dispatch list can respond, not only the default van and truck."},
            {"F14", "Four SWAT officers per car when they ride seated inside (see SWAT seating)."},
            {"F16", "Traffic picks a random driver and passengers from every ped allowed for that vehicle, instead of always the first one. More variety on the streets."},
            {"F17", "Police roadblocks can be set up on dirt roads too - and never on water."},
            {"F22", "Custom roadblock prop lists work even if they don't contain a traffic cone."},
            {"F01", "Boats with mounted weapons can fire them."},
            {"F02", "Armed submarines switch between their underwater and surface weapons automatically."},
            {"F04", "Submarine searchlights work in daytime too, not only at night."},
            {"F03", "EXPERIMENTAL: armed subs and boats chasing you actually use their weapons. cpast never finished this one, so it may misbehave."},
            {"F18", "AI won't smash out bullet-resistant windows to shoot from a vehicle."},
            {"F19", "Cops riding ATVs and quad bikes can get off them to chase you on foot."},
            {"F10", "Peds wearing gas masks ignore tear-gas clouds instead of choking and running."},
            {"F07", "Peds using scenarios get the props their scenario asks for (tools, phones, drinks...)."},
        };
        auto f = d.find(it.fid); return f == d.end() ? "" : f->second;
    }
    switch (it.k) {
    case IK_RATE:   return "How fast the search circle flashes grey while you're out of sight. Left/Right to change. Higher is slower.";
    case IK_RADIUS: return "Size of the search circle at this wanted level. Left/Right changes it in 10 m steps; Enter goes back to the game's own size.";
    case IK_SMART: {
        static char b[700]; int t1 = g_hiddenEscapeMs / 1000, ex = g_hiddenPerStarMs / 1000;
        auto mins = [](int secs, char* o, size_t n) { if (secs % 60 == 0) snprintf(o, n, "%d min", secs / 60); else snprintf(o, n, "%d:%02d", secs / 60, secs % 60); };
        char m[5][16]; for (int k = 0; k < 5; ++k) mins(t1 + k * ex, m[k], sizeof m[k]);
        int pct = (int)((1.f - g_spawnMul) * 100.f + 0.5f);
        snprintf(b, sizeof b, "Cops arrive on the scene %d percent faster and search the area thoroughly. Stay inside the grey search circle and you won't lose your wanted level at the normal rate: they keep looking for %s at 1 star, %s at 2, %s at 3, %s at 4 and %s at 5 stars before they leave. Slip out of the circle unseen and the normal escape countdown starts. Happy hiding. "
                             "Off: normal GTA V - your stars go %d/%d/%d/%d/%d seconds after the police lose sight of you, inside the circle or not.",
                 pct, m[0], m[1], m[2], m[3], m[4], g_normalEscapeS[1], g_normalEscapeS[2], g_normalEscapeS[3], g_normalEscapeS[4], g_normalEscapeS[5]);
        return b; }
    case IK_LKP_P:  return "Optional hint (off by default): every so often the police get a rough idea of where you are. Makes them harder to shake.";
    case IK_LKP_D:  return "Optional hint (off by default): if you get far from where the police last saw you, they get a rough new idea of where you are.";
    case IK_SWAT:   return "How SWAT ride to a call. Game default, or: 0 = officers hang off the sides of every vehicle that allows it, 1 = only FBI2 and SHERIFF2 carry side-hangers, 2 = everyone sits inside.";
    case IK_VANILLA_STORES: return "When you rob a store, the police search starts at the store, not on you: they respond to the robbery and search from there, so a quick getaway can leave them looking in the wrong place. Without StoreRobberyEnhanced this also adds a POLICE IN countdown, and a silent alarm that cuts it short if things turn violent.";
    case IK_COMPAT_SRE: return "Gives StoreRobberyEnhanced's robberies the same police overhaul, including its extra stores. Set to auto in the INI by default: on whenever StoreRobberyEnhanced is installed.";
    case IK_SAVE:   return "Writes your current settings to CombatTweaksNG.ini, so they're kept the next time you start the game.";
    default:        return "";
    }
}

// Width on screen of one line of text in the panel's font (font 4, scale sc).
static float TextWidth(const char* t, float sc) {
    N(0x54CE8AC98E120CAB); P((uint64_t)"STRING"); C();                                       // BEGIN_TEXT_COMMAND_GET_SCREEN_WIDTH_OF_DISPLAY_TEXT
    N(0x6C188BE134E074AA); P((uint64_t)t); C();                                              // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    N(0x66E0276CC5F6B9DA); P(4); C(); N(0x07C837F9A01C34C9); PF(sc); PF(sc); C();             // SET_TEXT_FONT / SCALE
    N(0x85F061DA64ED2F67); P(1); return *(float*)shvNativeCall();                            // END_TEXT_COMMAND_GET_SCREEN_WIDTH_OF_DISPLAY_TEXT
}
// The description is word-wrapped here, line by line, and each line drawn on its own: the game's own wrapping can't take
// long texts (over ~99 characters per piece, and long multi-piece texts can vanish altogether).
static void DrawInfoPanel(float x, float y) {
    if (g_sel < 0 || g_sel >= (int)g_items.size()) return;
    const Item& it = g_items[g_sel]; const char* text = Describe(it);
    if (!text || !*text) return;
    const float w = 0.22f, pad = 0.012f, sc = 0.3f, lineH = 0.0225f, maxW = w - 2 * pad;
    static std::vector<std::string> lines; static std::string cached;
    if (cached != text) {
        cached = text; lines.clear();
        std::string cur, word; const char* c = text;
        auto flushWord = [&]() {
            if (word.empty()) return;
            std::string tryLine = cur.empty() ? word : cur + " " + word;
            if (!cur.empty() && (tryLine.size() > 95 || TextWidth(tryLine.c_str(), sc) > maxW)) { lines.push_back(cur); cur = word; }
            else cur = tryLine;
            word.clear();
        };
        for (; *c; ++c) { if (*c == ' ') flushWord(); else word += *c; }
        flushWord(); if (!cur.empty()) lines.push_back(cur);
        if (lines.size() > 30) lines.resize(30);
    }
    float bodyH = lines.size() * lineH + 0.014f, h = 0.034f + bodyH;
    DrawRect(x + w / 2, y + h / 2, w, h, 12, 14, 20, 235);
    DrawRect(x + 0.0015f, y + h / 2, 0.003f, h, AR, AG, AB, 255);
    char head[64]; snprintf(head, sizeof head, "%s", it.label); for (char* ch = head; *ch; ++ch) *ch = (char)toupper((unsigned char)*ch);
    DrawText(head, x + pad, y + 0.008f, 0.3f, AR, AG, AB, 255);
    DrawRect(x + w / 2, y + 0.031f, w - 2 * pad, 0.0008f, 60, 70, 90, 200);
    for (size_t k = 0; k < lines.size(); ++k)
        DrawText(lines[k].c_str(), x + pad, y + 0.036f + k * lineH, sc, 215, 222, 235, 255);
}

static void DrawMenu() {
    for (int c : {27, 172, 173, 174, 175, 176, 177, 199, 200, 201, 202}) DisableControl(c);
    const float x = 0.018f, w = 0.25f, ih = 0.03f; float y = 0.07f; const int vis = 16;
    if (g_sel < g_top) g_top = g_sel; if (g_sel >= g_top + vis) g_top = g_sel - vis + 1;
    const float cx = x + w / 2;
    // header
    DrawRect(cx, y + 0.028f, w, 0.056f, 12, 14, 20, 240);
    DrawRect(x + 0.0015f, y + 0.028f, 0.003f, 0.056f, AR, AG, AB, 255);
    DrawText("COMBAT TWEAKS", x + 0.012f, y + 0.006f, 0.55f, 255, 255, 255, 255);
    DrawText("NG " NG_VERSION "  -  GTA V Enhanced", x + 0.012f, y + 0.034f, 0.28f, 150, 160, 180, 255);
    y += 0.056f;
    DrawRect(cx, y + 0.001f, w, 0.002f, AR, AG, AB, 200);
    y += 0.002f;
    int count = (int)g_items.size();
    float listTop = y;
    for (int i = g_top; i < count && i < g_top + vis; ++i) {
        const Item& it = g_items[i]; bool sel = i == g_sel;
        if (it.k == IK_HEADER) {
            DrawRect(cx, y + ih / 2, w, ih, 8, 9, 13, 225);
            char up[64]; snprintf(up, sizeof up, "%s", it.label); for (char* c = up; *c; ++c) *c = (char)toupper((unsigned char)*c);
            DrawText(up, x + 0.012f, y + 0.007f, 0.27f, AR, AG, AB, 255);
            DrawRect(cx, y + ih - 0.0008f, w - 0.02f, 0.0008f, 60, 70, 90, 200);
            y += ih; continue;
        }
        DrawRect(cx, y + ih / 2, w, ih, sel ? 30 : 16, sel ? 44 : 18, sel ? 70 : 26, sel ? 235 : 215);
        if (sel) DrawRect(x + 0.0015f, y + ih / 2, 0.003f, ih, AR, AG, AB, 255);
        DrawText(it.label, x + 0.012f, y + 0.005f, 0.33f, sel ? 255 : 215, sel ? 255 : 220, sel ? 255 : 230, 255);
        std::string v = ValueOf(it);
        if (v == "ON" || v == "OFF" || v == "n/a") {      // pill badge
            bool on = v == "ON"; float pw = 0.028f, ph = 0.019f, px = x + w - 0.008f - pw / 2, py = y + ih / 2;
            DrawRect(px, py, pw, ph, on ? 40 : 70, on ? 170 : 74, on ? 95 : 84, 255);
            DrawRect(px, py, pw - 0.004f, ph + 0.002f, on ? 40 : 70, on ? 170 : 74, on ? 95 : 84, 255);   // soften corners
            DrawText(v.c_str(), px, py - 0.0105f, 0.28f, 255, 255, 255, 255, 0, 4, true);
        } else if (!v.empty()) {
            DrawText(v.c_str(), x, y + 0.005f, 0.31f, sel ? 255 : 180, sel ? 255 : 200, sel ? 255 : 230, 255, x + w - 0.008f);
        }
        y += ih;
    }
    // scrollbar
    if (count > vis) {
        float th = y - listTop, bh = th * vis / count, by = listTop + th * g_top / count;
        DrawRect(x + w - 0.0012f, listTop + th / 2, 0.0016f, th, 30, 34, 44, 200);
        DrawRect(x + w - 0.0012f, by + bh / 2, 0.0016f, bh, AR, AG, AB, 230);
    }
    // footer
    DrawRect(cx, y + 0.013f, w, 0.026f, 12, 14, 20, 240);
    char hint[96]; snprintf(hint, sizeof hint, "%d / %d", g_sel + 1, count);
    DrawText(hint, x, y + 0.004f, 0.26f, 140, 150, 170, 255, x + w - 0.008f);
    DrawText("Arrows  navigate / change      Enter  toggle      Backspace  close", x + 0.012f, y + 0.004f, 0.24f, 140, 150, 170, 255);
    y += 0.026f;
    DrawInfoPanel(x + w + 0.006f, 0.07f);
    if (GetTickCount64() < g_toastUntil) {
        y += 0.006f;
        DrawRect(cx, y + 0.015f, w, 0.03f, 12, 14, 20, 240); DrawRect(x + 0.0015f, y + 0.015f, 0.003f, 0.03f, AR, AG, AB, 255);
        DrawText(g_toast, x + 0.012f, y + 0.005f, 0.31f, 255, 255, 255, 255);
    }
}
// ---------------------------------------------------------------- store robberies
// Neither mod talks to the other: CombatTweaksNG watches the wanted level itself. [Compatibility] StoreRobberyEnhanced=1
// only adds that mod's extra stores and the wider alarm range below.
extern "C" __declspec(dllexport) int CTNG_Version() { return 123; }
static int g_sreHidden; static float g_sreLastPos[3]; static int g_sreLastWanted; static uint64_t g_sreLastTime;
// Centre the police search on a store. Shared by vanilla robberies and StoreRobberyEnhanced alarms.
// Acts once per store and star level, and again only after 30 s (an alarm may be re-reported every frame).
static bool CopsSeePlayer(uint64_t ped, float range = 120.f);
// ---- the search circle itself.
// The GTA IV circle (drawn on the map, and "leave it unseen for ~9 s and you're free") is centred on a point inside the
// player's wanted record (CWanted +0x60), which SET_PLAYER_WANTED_CENTRE_POSITION does NOT move. The game only sets that
// point when a crime is reported or a cop spots you - so after a scripted wanted level (store alarm) it stays wherever it
// was last: no circle near you, and the game clears the stars ~9 s later because you're "outside" it.
// Layout (this build, from the minimap and escape code): ped +0x10A8 -> player info; +0x830 -> CWanted;
// CWanted +0xB8 wanted level, +0x4E0 owning ped, +0x60 circle centre (x, y, z), +0x30 time spent outside the circle (ms).
static uint8_t* (*shvGetBase)(int);
static uint64_t g_lastSeenMs;   // last time the police had eyes on you (SightTick, 4x a second while wanted)
static void ReleaseResponders(const char* why);
static bool g_robResponding;    // store alarm: police units are driving to the store; nobody is searching (or escaping) yet
static uint8_t* WantedRecord() {
    if (!shvGetBase) return nullptr;
    N(0xD80958FC74E988A6); int ped = (int)(*shvNativeCall() & 0xFFFFFFFF);                  // PLAYER_PED_ID
    uint8_t* base = shvGetBase(ped); if (!base) return nullptr;
    uint8_t* info = *(uint8_t**)(base + 0x10A8); if (!info) return nullptr;
    uint8_t* w = info + 0x830;
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xE28E54788CE8F12D); P(player); int lvl = (int)*shvNativeCall();                      // GET_PLAYER_WANTED_LEVEL
    if (*(uint8_t**)(w + 0x4E0) != base || *(int*)(w + 0xB8) != lvl) {                     // not what we expect: don't touch it
        static bool warned; if (!warned) { warned = true; L("Search circle: wanted record layout not recognised - circle placement off."); }
        return nullptr;
    }
    return w;
}
static bool GetCircleCentre(float c[3]) {
    uint8_t* w = WantedRecord(); if (!w) return false;
    const float* v = (const float*)(w + 0x60); c[0] = v[0]; c[1] = v[1]; c[2] = v[2]; return true;
}
static bool SetCircleCentre(const float c[3]) {
    uint8_t* w = WantedRecord(); if (!w) return false;
    float* v = (float*)(w + 0x60); v[0] = c[0]; v[1] = c[1]; v[2] = c[2];
    *(int*)(w + 0x30) = 0;                                                                     // restart "time outside the circle"
    return true;
}
static int g_pinLvl; static uint64_t g_pinAt, g_hideUntil, g_alarmAt, g_lastEscapeMs; static bool g_robSeen;   // g_robSeen: a cop has seen you since the alarm   // stars the last pin was made with, and when (see StoreRobberyTick)
static void PinSearchToStore(const float p[3], const char* why, bool force = false) {
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    if (wanted <= 0) return;
    uint64_t now = GetTickCount64();
    float ddx = p[0] - g_sreLastPos[0], ddy = p[1] - g_sreLastPos[1];
    if (!force && ddx * ddx + ddy * ddy < 4.f && wanted == g_sreLastWanted && now - g_sreLastTime < 30000) return;
    memcpy(g_sreLastPos, p, sizeof g_sreLastPos); g_sreLastWanted = wanted; g_sreLastTime = now;
    static float v[6]; v[0] = p[0]; v[2] = p[1]; v[4] = p[2]; v[1] = v[3] = v[5] = 0;
    // The police were called, not sent after you: unless a cop can see you right now, the stars start grey and the
    // search area forms around the store (units are on their way; the escape countdown runs while they look).
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    bool hide = g_sreHidden && !CopsSeePlayer(ped);
    N(0x520E541A97A13354); P(player); P((uint64_t)v); P(0); P(0); C();                    // SET_PLAYER_WANTED_CENTRE_POSITION
    if (hide) { N(0xAD73CE5A09E42D12); P(player); C();                                       // FORCE_START_HIDDEN_EVASION
                N(0x520E541A97A13354); P(player); P((uint64_t)v); P(0); P(0); C(); }        // (centre again: evasion starts at the store)
    bool circled = SetCircleCentre(p);                                                         // the circle on the map, and the one you escape from
    if (wanted > g_pinLvl) g_pinLvl = wanted;
    if (!g_alarmAt) { g_alarmAt = now; g_robResponding = true; }
    g_pinAt = now;
    if (hide) g_hideUntil = now + 4000;   // the game may apply the new level a moment later and undo the grey: keep at it
    ng_hits[24]++;
    L("%s: %d star(s), police search centred on the store (%.0f, %.0f, %.0f)%s.", why, wanted, p[0], p[1], p[2], hide ? ", stars grey until a cop sees you" : "");
    if (!circled) L("Store robbery: could not move the search circle to the store.");
}

// Store robberies. CombatTweaksNG watches for a robbery starting at one of the robbable shops:
//   - the player aims at someone inside the shop (how every hold-up begins: the clerk bags the cash or fights back), or
//   - the player hurts, knocks out or kills someone inside the shop (clerk killed before bagging the cash -> you empty
//     the till yourself; also StoreRobberyEnhanced's mask + knockout silent robbery).
// While that robbery is in progress, any stars gained centre the police search on the shop - even if you've already
// run off - so the cops respond to the store and you can be gone before they arrive. The robbery is over once you've
// lost the stars it gave you, or you're 200 m+ away with no stars, or after 10 minutes.
// With StoreRobberyEnhanced compatibility on, that mod's extra shops count too.
static const float kStores[][3] = {
    {27.306f, -1345.502f, 29.497f},   {-3242.65f, 1003.8f, 12.83f},  {-3040.77f, 588.65f, 7.9f},     {376.675f, 325.75f, 103.56f},
    {544.405f, 2670.425f, 42.156f},   {2679.925f, 3283.55f, 55.24f}, {1963.475f, 3742.45f, 32.34f},  {1728.44f, 6414.13f, 35.037f},
    {2555.5f, 380.8f, 108.6f},        {1392.5f, 3606.f, 34.9f},      {-48.5f, -1757.5f, 29.4f},      {-707.4f, -914.6f, 19.2f},
    {-1822.9f, 792.05f, 138.2f},      {1161.8f, -322.88f, 69.2f},    {1698.3f, 4924.4f, 42.1f},      {-1221.9f, -908.3f, 12.3f},
    {-2966.4f, 391.f, 15.f},          {-1487.5f, -378.f, 40.2f},     {1134.2f, -982.4f, 46.4f},      {1166.66f, 2708.02f, 38.157f},
};
static const float kSreStores[][3] = {   // StoreRobberyEnhanced's additional (Online-map) shops
    {200.728f, -29.773f, 69.917f}, {-693.725f, -858.959f, 23.727f}, {153.277f, 240.093f, 106.976f},
    {164.011f, 6638.728f, 31.699f}, {533.34f, -156.15f, 57.045f},   {-578.48f, -1014.375f, 22.325f},
};
static int (*shvWorldGetAllPeds)(int*, int);
static int g_prevWanted; static const float* g_robStore; static uint64_t g_robStart; static bool g_robHadStars;
// Police timer for robberies (only when StoreRobberyEnhanced is NOT installed - it has its own timer):
// stars the game hands out during the robbery are held back until the "Police in" countdown runs out; violence trips a
// silent alarm that cuts the countdown short. A cop actually seeing you releases the stars at once.
static bool g_sreInstalled; static int g_respSecs = 120, g_alarmSecs = 60, g_showTimer = 1;
static bool g_robTimer, g_robAlarm, g_copsSee; static uint64_t g_robTimerEnd; static int g_robPending;
static uint64_t g_lastNoWanted;   // last time the player had no stars (updated every frame)
static const float kShopRadius = 12.f;   // "inside the shop"
static void Notify(const char* msg) {
    N(0x202709F4C58A0424); P((uint64_t)"STRING"); C();                                       // BEGIN_TEXT_COMMAND_THEFEED_POST
    N(0x6C188BE134E074AA); P((uint64_t)msg); C();                                            // ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME
    N(0x2ED7843F8F801023); P(0); P(1); C();                                                  // END_TEXT_COMMAND_THEFEED_POST_TICKER
}
static void GetPos(uint64_t ent, float out[3]) {
    N(0x3FEF770D40960D5A); P(ent); P(1); float* c = (float*)shvNativeCall();                 // GET_ENTITY_COORDS -> x@0 y@8 z@16
    out[0] = c[0]; out[1] = c[2]; out[2] = c[4];
}
static const float* ShopAt(const float p[3], float r) {
    const float* best = nullptr; float bestD = r * r;
    auto scan = [&](const float (*list)[3], int n) {
        for (int i = 0; i < n; ++i) {
            float dx = p[0] - list[i][0], dy = p[1] - list[i][1], dz = p[2] - list[i][2];
            float d = dx * dx + dy * dy;
            if (d <= bestD && dz > -6.f && dz < 6.f) { bestD = d; best = list[i]; }
        }
    };
    scan(kStores, (int)(sizeof kStores / sizeof kStores[0]));
    if (g_compatSre) scan(kSreStores, (int)(sizeof kSreStores / sizeof kSreStores[0]));
    return best;
}
static void RobberyStarted(const float* shop, const char* how, int wanted) {
    if (g_robStore == shop) return;
    g_robStore = shop; g_robStart = GetTickCount64(); g_robHadStars = false; g_pinLvl = 0; g_pinAt = 0; g_hideUntil = 0; g_robSeen = false; g_alarmAt = 0; ReleaseResponders("new robbery");
    g_robAlarm = false; g_robPending = 0;
    // Already wanted (for more than 5 s) -> nothing to hold back. Stars that appeared in the last few seconds came from
    // this very robbery (e.g. the clerk pulling a gun as you walked in) and are held back like any other.
    bool alreadyWanted = wanted > 0 && GetTickCount64() - g_lastNoWanted > 5000;
    g_robTimer = !g_sreInstalled && !alreadyWanted;
    g_robTimerEnd = g_robStart + (uint64_t)g_respSecs * 1000;
    L("Store robbery started at (%.0f, %.0f, %.0f): %s.%s", shop[0], shop[1], shop[2], how,
      g_robTimer ? "" : g_sreInstalled ? " (StoreRobberyEnhanced runs the police timer)" : " (already wanted - no police timer)");
}
static void SilentAlarm(const char* why) {
    if (!g_robTimer || g_robAlarm) return;
    g_robAlarm = true; if (g_robPending < 2) g_robPending = 2;
    uint64_t now = GetTickCount64(), cut = now + (uint64_t)g_alarmSecs * 1000;
    if (g_robTimerEnd > cut) g_robTimerEnd = cut;
    Notify("~r~Silent alarm triggered!~s~ Police are on the way.");
    L("Store robbery: silent alarm (%s), police in %llu s.", why, (unsigned long long)((g_robTimerEnd - now) / 1000));
}
static void ReleaseStars(uint64_t player, const char* why) {
    g_robTimer = false;
    int lvl = g_robPending < 1 ? 1 : g_robPending > 5 ? 5 : g_robPending;
    N(0xE28E54788CE8F12D); P(player); int cur = (int)*shvNativeCall();                     // GET_PLAYER_WANTED_LEVEL
    if (cur < lvl) { N(0x39FF19C64EF7DA5B); P(player); P(lvl); P(0); C();                  // SET_PLAYER_WANTED_LEVEL
                     N(0xE0A7D1E497FFCD6F); P(player); P(0); C(); }                         // SET_PLAYER_WANTED_LEVEL_NOW
    if (!strcmp(why, "timer")) Notify("~r~Police are responding to the store.");
    L("Store robbery: police called (%s), %d star(s).", why, lvl);
}
// "POLICE RESPONSE" timer, same flat style as the F7 menu: dark panel, accent bar, big time, draining progress bar.
// Turns red after a silent alarm and pulses in the last 10 seconds. Horizontal sizes follow the screen's aspect ratio.
static void DrawPoliceTimer(uint64_t now) {
    uint64_t leftMs = g_robTimerEnd > now ? g_robTimerEnd - now : 0;
    uint64_t totalMs = (uint64_t)(g_robAlarm ? g_alarmSecs : g_respSecs) * 1000;
    if (totalMs < leftMs) totalMs = leftMs;
    float frac = totalMs ? (float)leftMs / (float)totalMs : 0.f;
    N(0xF1307EF624A80D87); P(0); float ar = *(float*)shvNativeCall();                      // GET_ASPECT_RATIO
    if (ar < 1.f || ar > 6.f) ar = 16.f / 9.f;
    float k = (16.f / 9.f) / ar;
    float w = 0.112f * k, h = 0.056f, left = 0.185f * k, cx = left + w / 2, cy = 0.912f, top = cy - h / 2;
    int ar_ = g_robAlarm ? 230 : AR, ag_ = g_robAlarm ? 60 : AG, ab_ = g_robAlarm ? 60 : AB;
    bool last10 = leftMs <= 10000; bool blink = last10 && (now / 250) % 2 == 0;
    DrawRect(cx, cy, w, h, 12, 14, 20, 228);                                                  // panel
    DrawRect(left + 0.0015f * k, cy, 0.003f * k, h, ar_, ag_, ab_, 255);                     // accent bar
    DrawText(g_robAlarm ? "SILENT ALARM" : "POLICE RESPONSE", left + 0.010f * k, top + 0.005f, 0.27f,
             g_robAlarm ? 235 : 150, g_robAlarm ? 90 : 160, g_robAlarm ? 90 : 180, 255);
    int secs = (int)((leftMs + 999) / 1000);
    char t[16]; snprintf(t, sizeof t, "%d:%02d", secs / 60, secs % 60);
    DrawText(t, 0.f, top + 0.008f, 0.62f, 255, blink ? 90 : 255, blink ? 90 : 255, 255, left + w - 0.008f * k);
    float bw = w - 0.020f * k, bx = left + 0.010f * k, by = top + h - 0.008f;               // progress bar
    DrawRect(bx + bw / 2, by, bw, 0.004f, 40, 46, 60, 255);
    if (frac > 0.f) DrawRect(bx + bw * frac / 2, by, bw * frac, 0.004f, ar_, ag_, ab_, 255);
}

// every frame: remember when the player last had no stars; run the police timer if one is going
static void RobberyFrame() {
    if (!(g_vanillaStores || g_compatSre) || g_sreInstalled) return;
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    { N(0xE28E54788CE8F12D); P(player); if ((int)*shvNativeCall() == 0) g_lastNoWanted = GetTickCount64(); }
    if (!g_robStore || !g_robTimer) return;
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    N(0x424D4687FA1E5652); P(player); if (*shvNativeCall() & 0xFF) {                        // IS_PLAYER_DEAD
        L("Store robbery over: player died."); g_robStore = nullptr; g_robTimer = false; return; }
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    if (wanted > 0) {
        if (g_copsSee) { ReleaseStars(player, "a cop saw you"); return; }
        if (wanted > g_robPending) g_robPending = wanted;
        if (wanted >= 2) SilentAlarm("the game raised a 2+ star crime");
        N(0x39FF19C64EF7DA5B); P(player); P(0); P(0); C();                                  // SET_PLAYER_WANTED_LEVEL 0 (held back)
        N(0xE0A7D1E497FFCD6F); P(player); P(0); C();                                        // SET_PLAYER_WANTED_LEVEL_NOW
    }
    N(0x34616828CD07F1A1); P(ped); if (*shvNativeCall() & 0xFF) {                           // IS_PED_SHOOTING
        float me[3]; GetPos(ped, me); float dx = me[0] - g_robStore[0], dy = me[1] - g_robStore[1];
        if (dx * dx + dy * dy < g_storeRadius * g_storeRadius) SilentAlarm("shots fired in the shop"); }
    uint64_t now = GetTickCount64();
    // the countdown stops while the game is paused (pause menu, or no frames at all - loading, alt-tab)
    static uint64_t lastFrame; uint64_t gap = lastFrame && now > lastFrame ? now - lastFrame : 0; lastFrame = now;
    N(0xB0034A223497FFCB); bool paused = *shvNativeCall() & 0xFF;                             // IS_PAUSE_MENU_ACTIVE
    if (paused || gap > 500) g_robTimerEnd += gap;
    if (paused) return;
    if (now >= g_robTimerEnd) { ReleaseStars(player, "timer"); return; }
    if (g_showTimer) DrawPoliceTimer(now);
}
// cops within 60 m with a clear line of sight to the player
// Every ped worth checking around the player: the whole ped pool when ScriptHookV hands it over, and always the game's
// own "nearby peds" list plus whoever sits in nearby vehicles (ScriptHookV's pool export can come back empty).
static int CollectPeds(uint64_t ped, uint32_t* out, int max) {
    int n = 0;
    auto add = [&](uint32_t h) { if (!h || h == (uint32_t)ped) return; for (int k = 0; k < n; ++k) if (out[k] == h) return; if (n < max) out[n++] = h; };
    int fromPool = 0;
    if (shvWorldGetAllPeds) { static int pool[256]; int c = shvWorldGetAllPeds(pool, 256); fromPool = c; for (int i = 0; i < c; ++i) add((uint32_t)pool[i]); }
    static int arr[2 + 2 * 64]; arr[0] = 64;
    N(0x23F8F5FC7E8C4A6B); P(ped); P((uint64_t)arr); P((uint64_t)-1); int c = (int)*shvNativeCall();   // GET_PED_NEARBY_PEDS
    for (int i = 0; i < c && i < 64; ++i) add((uint32_t)arr[2 + 2 * i]);
    static int veh[2 + 2 * 32]; veh[0] = 32;
    N(0xCFF869CBFA210D82); P(ped); P((uint64_t)veh); c = (int)*shvNativeCall();                         // GET_PED_NEARBY_VEHICLES
    for (int i = 0; i < c && i < 32; ++i) {
        uint64_t v = (uint32_t)veh[2 + 2 * i]; if (!v) continue;
        N(0xA7C4F2C6E744A550); P(v); int seats = (int)*shvNativeCall();                    // GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS
        if (seats < 0 || seats > 15) seats = 3;
        for (int s = -1; s < seats; ++s) { N(0xBB40DD2270B65366); P(v); P((uint64_t)(int64_t)s); P(0); add((uint32_t)*shvNativeCall()); }   // GET_PED_IN_VEHICLE_SEAT
    }
    static int logged; if (logged < 3 && n > 5) { ++logged; L("Ped scan: %d peds (ScriptHookV pool gave %d).", n, fromPool); }
    return n;
}
// A cop, SWAT or soldier within range (helicopter crews: 5x the range) with a clear line of sight to the player.
static bool CopsScan(uint64_t ped, float range, bool needLos);
static bool CopsSeePlayer(uint64_t ped, float range) {   // (the answer is kept for 200 ms: several checks run each tick)
    static uint64_t at; static bool res; uint64_t now = GetTickCount64();
    if (at && now - at < 200) return res;
    at = now; res = CopsScan(ped, range, true); return res;
}
// Any live cop, SWAT or soldier within range (helicopter crews: 5x), line of sight or not: are the police around at all?
static bool CopsNear(uint64_t ped, float range) {
    static uint64_t at; static bool res; uint64_t now = GetTickCount64();
    if (at && now - at < 200) return res;
    at = now; res = CopsScan(ped, range, false); return res;
}
static bool CopsScan(uint64_t ped, float range, bool needLos) {
    float me[3]; GetPos(ped, me);
    static uint32_t peds[400]; int n = CollectPeds(ped, peds, 400);
    for (int i = 0; i < n; ++i) {
        uint64_t p = peds[i];
        N(0x7239B21A38F536BA); P(p); if (!(*shvNativeCall() & 0xFF)) continue;               // DOES_ENTITY_EXIST
        N(0xFF059E1E4C01E63C); P(p); int t = (int)*shvNativeCall();                         // GET_PED_TYPE
        if (t != 6 && t != 27 && t != 29) continue;
        N(0x5F9532F3B5CC2551); P(p); P(0); if (*shvNativeCall() & 0xFF) continue;            // IS_ENTITY_DEAD
        float pp[3]; GetPos(p, pp); float dx = pp[0] - me[0], dy = pp[1] - me[1], dz = pp[2] - me[2];
        float r = range;
        if (dx * dx + dy * dy + dz * dz > r * r) {
            N(0x298B91AE825E5705); P(p); if (!(*shvNativeCall() & 0xFF)) continue;           // IS_PED_IN_ANY_HELI
            r *= 5.f; if (dx * dx + dy * dy + dz * dz > r * r) continue; }
        if (!needLos) return true;
        N(0xFC52E0F37E446528); P(p); P(ped); P(17); if (*shvNativeCall() & 0xFF) return true; // HAS_ENTITY_CLEAR_LOS_TO_ENTITY
    }
    return false;
}
static uint32_t g_resp[24]; static int g_respN; static uint64_t g_respAt;
static void ReleaseResponders(const char* why) {
    for (int i = 0; i < g_respN; ++i) {
        N(0x7239B21A38F536BA); P(g_resp[i]); if (!(*shvNativeCall() & 0xFF)) continue;      // DOES_ENTITY_EXIST
        N(0xE1EF3C1216AFF2CD); P(g_resp[i]); C();                                            // CLEAR_PED_TASKS: back to the police AI (search / chase)
    }
    if (g_robResponding || g_respN) L("Store robbery: police response over (%s) - %d unit(s) back to normal police work.", why, g_respN);
    g_respN = 0; g_robResponding = false;
}
static void ResponseTick(uint64_t ped, int wanted) {
    if (!g_robResponding || !g_robStore) return;
    uint64_t now = GetTickCount64();
    if (wanted <= 0) { ReleaseResponders("no stars"); return; }
    if (g_robSeen) { ReleaseResponders("they saw you"); return; }
    if (now - g_alarmAt > 150000) { ReleaseResponders("2.5 minutes passed"); return; }
    if (now - g_respAt < 500) return; g_respAt = now;
    static uint32_t peds[400]; int n = CollectPeds(ped, peds, 400);
    for (int i = 0; i < n; ++i) {
        uint64_t p = peds[i];
        N(0xFF059E1E4C01E63C); P(p); int t = (int)*shvNativeCall();                         // GET_PED_TYPE
        if (t != 6 && t != 27) continue;
        N(0x5F9532F3B5CC2551); P(p); P(0); if (*shvNativeCall() & 0xFF) continue;            // IS_ENTITY_DEAD
        float pp[3]; GetPos(p, pp); float dx = pp[0] - g_robStore[0], dy = pp[1] - g_robStore[1];
        if (dx * dx + dy * dy < 35.f * 35.f) {                                                 // a unit is at the store
            ReleaseResponders("police reached the store - searching the area"); return; }
        bool mine = false; for (int k = 0; k < g_respN; ++k) if (g_resp[k] == (uint32_t)p) { mine = true; break; }
        if (mine || g_respN >= 24) continue;
        N(0x997ABD671D25CA0B); P(p); P(0); if (!(*shvNativeCall() & 0xFF)) continue;         // IS_PED_IN_ANY_VEHICLE
        N(0x9A9112A0FE9A4713); P(p); P(0); uint64_t veh = *shvNativeCall() & 0xFFFFFFFF;      // GET_VEHICLE_PED_IS_IN
        N(0xBB40DD2270B65366); P(veh); P((uint64_t)(int64_t)-1); P(0);                        // GET_PED_IN_VEHICLE_SEAT (driver)
        if ((*shvNativeCall() & 0xFFFFFFFF) != p) continue;
        N(0x298B91AE825E5705); P(p); if (*shvNativeCall() & 0xFF) continue;                  // IS_PED_IN_ANY_HELI (helicopters search from the air)
        if (dx * dx + dy * dy > 600.f * 600.f) continue;
        N(0xF4924635A19EB37D); P(veh); P(1); C();                                             // SET_VEHICLE_SIREN
        N(0x158BB33F920D360C); P(p); P(veh); PF(g_robStore[0]); PF(g_robStore[1]); PF(g_robStore[2]);
                               PF(30.f); P(787004); PF(20.f); C();                             // TASK_VEHICLE_DRIVE_TO_COORD_LONGRANGE (rushed)
        g_resp[g_respN++] = (uint32_t)p;
        L("Store robbery: police unit responding to the alarm - driving to the store (%.0f m away).", sqrtf(dx * dx + dy * dy));
    }
}
static void StoreRobberyTick() {
    if (!(g_vanillaStores || g_compatSre)) { g_robStore = nullptr; g_robTimer = false; return; }
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    int prev = g_prevWanted; g_prevWanted = wanted;
    float me[3]; GetPos(ped, me);
    // 1) a robbery starting at the shop the player is in, or turning violent
    if (const float* shop = ShopAt(me, g_storeRadius)) {
        uint64_t target = 0;
        N(0x2975C866E6713290); P(player); P((uint64_t)&target);                               // GET_ENTITY_PLAYER_IS_FREE_AIMING_AT
        bool aiming = (*shvNativeCall() & 0xFF) && target;
        if (!aiming) { target = 0; N(0x13EDE1A5DBF797C9); P(player); P((uint64_t)&target);    // GET_PLAYER_TARGET_ENTITY
                       aiming = (*shvNativeCall() & 0xFF) && target; }
        if (aiming) {
            target &= 0xFFFFFFFF;
            N(0x524AC5ECEA15343E); P(target); bool isPed = *shvNativeCall() & 0xFF;             // IS_ENTITY_A_PED
            float tp[3]; GetPos(target, tp);
            float dx = tp[0] - shop[0], dy = tp[1] - shop[1];
            if (isPed && dx * dx + dy * dy < kShopRadius * kShopRadius) RobberyStarted(shop, "player aimed at someone in the shop", wanted);
        }
        {
            static uint32_t peds[400]; int n = CollectPeds(ped, peds, 400);
            for (int i = 0; i < n; ++i) {
                uint64_t p = peds[i];
                float pp[3]; GetPos(p, pp);
                float dx = pp[0] - shop[0], dy = pp[1] - shop[1], dz = pp[2] - shop[2];
                if (dx * dx + dy * dy > kShopRadius * kShopRadius || dz < -4.f || dz > 4.f) continue;
                N(0xC86D67D52A707CF8); P(p); P(ped); P(1);                                      // HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY
                if (!(*shvNativeCall() & 0xFF)) continue;
                static uint32_t seen[64]; static int seenN;   // each attacked ped counts only once
                bool old = false; for (int k = 0; k < 64; ++k) if (seen[k] == (uint32_t)p) { old = true; break; }
                if (old) continue;
                seen[seenN++ & 63] = (uint32_t)p;
                RobberyStarted(shop, "player attacked someone in the shop", wanted);
                if (g_robStore == shop) SilentAlarm("someone in the shop was attacked");
                break;
            }
        }
    }
    if (!g_robStore) return;
    // 2) police timer running: is a cop looking at the player?
    if (g_robTimer) { g_copsSee = CopsSeePlayer(ped); return; }
    // 3) stars gained while the robbery is in progress -> the search starts at the shop. Once a cop has seen you it's a
    //    normal police chase: more stars (shooting at cops...) come the usual vanilla way, centred on you, not the shop.
    if (g_pinLvl > 0 && !g_robSeen && wanted > 0 && g_lastSeenMs && GetTickCount64() - g_lastSeenMs < 600) {
        g_robSeen = true; L("Store robbery: the police have seen you - normal chase from here."); }
    if (wanted > prev) {
        g_robHadStars = true;
        if (!g_robSeen) PinSearchToStore(g_robStore, "Store robbery");
        else if (wanted > g_pinLvl) g_pinLvl = wanted;
    }
    // diagnostics: every change of the wanted level while a robbery is on, with the state of the game's own shop scripts
    static int lastLogged = -1;
    if (wanted != lastLogged) {
        N(0x0A6EB355EE14A2DB); P(player); bool grey = *shvNativeCall() & 0xFF;                // ARE_PLAYER_STARS_GREYED_OUT
        auto running = [](const char* name) { N(0xD24D37CC275948CC); P((uint64_t)name); uint64_t h = *shvNativeCall() & 0xFFFFFFFF;   // GET_HASH_KEY
                                              N(0x2C83A9DA6BFFC4F9); P(h); return (int)*shvNativeCall(); };                          // GET_NUMBER_OF_THREADS_RUNNING_...
        L("Store robbery: wanted %d -> %d (%s); shoprobberies=%d ob_cashregister=%d", lastLogged < 0 ? prev : lastLogged, wanted,
          grey ? "grey" : "solid", running("shoprobberies"), running("ob_cashregister"));
        lastLogged = wanted;
    }
    // 3a) the stars vanished before you could possibly have lost the police (the escape time for that level hasn't even
    //     passed since the alarm, and it wasn't CombatTweaksNG's own escape countdown): something else wiped them. Put them back.
    if (wanted == 0 && prev > 0 && g_pinLvl > 0 && !g_robSeen && g_alarmAt) {
        uint64_t t = GetTickCount64(), need = g_smartCops ? (uint64_t)(g_hiddenEscapeMs + (g_pinLvl - 1) * g_hiddenPerStarMs)
                                                          : (uint64_t)g_normalEscapeS[g_pinLvl > 5 ? 5 : g_pinLvl] * 1000;
        N(0x424D4687FA1E5652); P(player); bool dead = *shvNativeCall() & 0xFF;                // IS_PLAYER_DEAD
        N(0x388A47C51ABDAC8E); P(player); P(1); bool busted = *shvNativeCall() & 0xFF;       // IS_PLAYER_BEING_ARRESTED
        (void)need;
        if (!dead && !busted && t - g_lastEscapeMs > 3000) {   // CombatTweaksNG's own escape is the only way out while unseen
            int lvl = g_pinLvl;
            N(0x39FF19C64EF7DA5B); P(player); P(lvl); P(0); C();                               // SET_PLAYER_WANTED_LEVEL
            N(0xE0A7D1E497FFCD6F); P(player); P(0); C();                                       // SET_PLAYER_WANTED_LEVEL_NOW
            g_prevWanted = lvl; wanted = lvl;
            L("Store robbery: stars wiped %llu s after the alarm (not by the escape countdown) - restored to %d.", (unsigned long long)((t - g_alarmAt) / 1000), lvl);
            PinSearchToStore(g_robStore, "Store robbery (restored)", true);
        }
    }
    // 3b) after the police are called the stars can't drop below that level while the robbery is on (something else in
    //     the game knocks 3 stars down to 1 a few seconds later). Put them back and keep the search at the shop.
    if (wanted > 0 && wanted < g_pinLvl && GetTickCount64() - g_pinAt > 1000) {
        int lvl = g_pinLvl;
        N(0x39FF19C64EF7DA5B); P(player); P(lvl); P(0); C();                                   // SET_PLAYER_WANTED_LEVEL
        N(0xE0A7D1E497FFCD6F); P(player); P(0); C();                                           // SET_PLAYER_WANTED_LEVEL_NOW
        g_prevWanted = lvl; g_pinAt = GetTickCount64();
        L("Store robbery: stars dropped from %d to %d - restored.", lvl, wanted);
        if (!g_robSeen) PinSearchToStore(g_robStore, "Store robbery (restored)", true);
    }
    // 3c) right after the police are called: make sure the stars really went grey (unless a cop can see you)
    else if (wanted > 0 && !g_robSeen && GetTickCount64() < g_hideUntil) {
        N(0x0A6EB355EE14A2DB); P(player); bool grey = *shvNativeCall() & 0xFF;                // ARE_PLAYER_STARS_GREYED_OUT
        if (!grey && !CopsSeePlayer(ped)) {
            N(0xAD73CE5A09E42D12); P(player); C();                                             // FORCE_START_HIDDEN_EVASION
            static float v[6]; v[0] = g_robStore[0]; v[2] = g_robStore[1]; v[4] = g_robStore[2]; v[1] = v[3] = v[5] = 0;
            N(0x520E541A97A13354); P(player); P((uint64_t)v); P(0); P(0); C();                // SET_PLAYER_WANTED_CENTRE_POSITION
        }
    }
    // 3d) until a cop has actually seen you, the search circle stays on the store (the game moves it to wherever a
    //     witness reports you, or to you when the wanted level is set)
    if (wanted > 0 && !g_robSeen && g_pinLvl > 0) SetCircleCentre(g_robStore);
    // 3e) the alarm went off: the police drive straight to the store (sirens on); the search only starts once the
    //     first unit gets there and finds nothing - or as soon as anyone sees you.
    ResponseTick(ped, wanted);
    // 4) is it over?
    uint64_t now = GetTickCount64();
    const char* end = nullptr;
    N(0x424D4687FA1E5652); P(player); bool dead = *shvNativeCall() & 0xFF;                   // IS_PLAYER_DEAD
    if (dead) end = "player died";
    else if (wanted == 0 && g_robHadStars) end = "the police lost you";
    else if (!g_robHadStars && now - g_robStart > 360000) end = "no police response within 6 minutes";
    else if (now - g_robStart > 900000) end = "15 minutes passed";
    if (end) { L("Store robbery over: %s.", end); ReleaseResponders("robbery over"); g_robStore = nullptr; }
}

// Wanted tuning, re-applied every few seconds (the game can reset it on load / mission changes):
//  - MustLeaveRadius: the "stay hidden long enough" escape inside the GTA IV search circle takes 10 minutes, so in practice
//    the stars only start going away once you're out of the grey circle (what cpast did with dispatch.meta edits).
//  - DispatchSpawnTimeMultiplier: police dispatch tries to spawn units a bit sooner once a crime is reported (0.9 = 10% faster).
// Both only in Smart Cops Mode (off by default: then nothing here touches the game).
static void WantedTuningTick() {
    static bool spawnTouched;
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    Feature* wr = FindF("F08");
    // SET_WANTED_LEVEL_HIDDEN_ESCAPE_TIME: the game's own "grey long enough -> stars gone" clock. With the GTA IV search
    // CombatTweaksNG alone decides when you've escaped (NormalEscapeFrame: Smart Cops times, 30/45/60/75/90 s, and no
    // countdown while police are still driving to a store alarm), so the game's clock is set out of the way (10 min).
    if (wr && wr->applied)
        for (int lvl = 1; lvl <= 5; ++lvl) { N(0x49B856B1360C47C7); P(player); P(lvl); P(600000); C(); }
    else   // GTA IV search off: the game's own clock decides, at the normal escape times
        for (int lvl = 1; lvl <= 5; ++lvl) { N(0x49B856B1360C47C7); P(player); P(lvl); P(g_normalEscapeS[lvl] * 1000); C(); }
    float mul = g_smartCops ? g_spawnMul : 1.f;
    if (mul != 1.f || spawnTouched) {
        for (int svc : {1, 2, 4, 6, 8, 12, 13}) { N(0x48838ED9937A15D1); P(svc); PF(mul); C(); }            // SET_DISPATCH_TIME_BETWEEN_SPAWN_ATTEMPTS_MULTIPLIER
        spawnTouched = mul != 1.f;   // after switching off, reset to 1.0 once and leave it alone
    }
}

// The GTA IV radius clears your wanted level once you're outside the circle and police have lost you for long enough -
// but its "lost you" clock also runs while you hide inside, so stepping out after a while cleared the stars instantly.
// When the stars vanish within a second of leaving the circle unseen, put them straight back on the same search area and
// restart the "lost you" clock there: the escape countdown really starts when you leave the circle.
static void RadiusEscapeFrame() {
    static int prevWanted; static float centre[3], radius; static uint64_t lastInside;
    Feature* wr = FindF("F08");
    if (!wr || !wr->applied) { prevWanted = 0; return; }   // both modes: leaving the circle never ends the chase by itself
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    float me[3]; GetPos(ped, me);
    uint64_t now = GetTickCount64();
    if (wanted > 0) {
        N(0x0C92BA89F1AF26F8); P(player); float* c = (float*)shvNativeCall();                 // GET_PLAYER_WANTED_CENTRE_POSITION
        centre[0] = c[0]; centre[1] = c[2]; centre[2] = c[4];
        float r = g_radOverride[wanted <= 5 ? wanted : 5] > 0 ? g_radOverride[wanted <= 5 ? wanted : 5] : g_radOrig[0][wanted <= 5 ? wanted : 5];
        if (r > 0) radius = r;
        N(0x0A6EB355EE14A2DB); P(player); bool hidden = *shvNativeCall() & 0xFF;             // ARE_PLAYER_STARS_GREYED_OUT
        float dx = me[0] - centre[0], dy = me[1] - centre[1];
        if (hidden && radius > 0 && dx * dx + dy * dy <= radius * radius) lastInside = now;
        prevWanted = wanted;
        return;
    }
    if (prevWanted > 0 && radius > 0 && now - lastInside < 1500) {
        float dx = me[0] - centre[0], dy = me[1] - centre[1];
        bool outside = dx * dx + dy * dy > radius * radius;
        N(0x424D4687FA1E5652); P(player); bool dead = *shvNativeCall() & 0xFF;                // IS_PLAYER_DEAD
        N(0x388A47C51ABDAC8E); P(player); P(1); bool busted = *shvNativeCall() & 0xFF;       // IS_PLAYER_BEING_ARRESTED
        if (outside && !dead && !busted && now - g_lastEscapeMs > 1500) {   // (not CombatTweaksNG's own escape countdown)
            int lvl = prevWanted;
            N(0x39FF19C64EF7DA5B); P(player); P(lvl); P(0); C();                                // SET_PLAYER_WANTED_LEVEL
            N(0xE0A7D1E497FFCD6F); P(player); P(0); C();                                        // SET_PLAYER_WANTED_LEVEL_NOW
            static float v[6]; v[0] = centre[0]; v[2] = centre[1]; v[4] = centre[2]; v[1] = v[3] = v[5] = 0;
            N(0x520E541A97A13354); P(player); P((uint64_t)v); P(0); P(0); C();                 // SET_PLAYER_WANTED_CENTRE_POSITION
            N(0xAD73CE5A09E42D12); P(player); C();                                              // FORCE_START_HIDDEN_EVASION
            L(g_smartCops ? "Search radius: left the circle unseen - %d star(s) kept, escape countdown starts now."
                          : "Search radius: left the circle unseen - %d star(s) kept, the unseen countdown carries on.", lvl);
            prevWanted = lvl; lastInside = 0;
            return;
        }
    }
    prevWanted = 0;
}

// Smart Cops Mode OFF: normal GTA V escape. The GTA IV search circle on its own keeps your stars for as long as you stay
// inside it; with Smart Cops off you should lose them the normal way - as soon as the police lose sight of you, inside
// the circle or not. Count the time you've been unseen and clear the stars after the per-star time (NormalEscapeSeconds).
// How you lose the police. The game's own GTA IV rule ("leave the circle unseen and you're free ~9 s later") is switched
// off here - CombatTweaksNG keeps the game's "time outside the circle" at zero - and replaced by:
//   Smart Cops off: once no cop can see you (grey stars), the stars go after 30/45/60/75/90 s, inside the circle or not.
//   Smart Cops on : grey inside the circle, they search for 3 min at 1 star (+1 min per extra star); grey outside it,
//                   the normal 30/45/60/75/90 s countdown applies.
// Being seen, or a new crime (more stars), starts the count over.
static void NormalEscapeFrame() {
    static uint64_t greySince, outSince, lastWantedMs, shownSince, lastFrame; static int lastLvl;
    Feature* wr = FindF("F08");
    uint64_t now = GetTickCount64(); uint64_t dt = lastFrame && now > lastFrame ? now - lastFrame : 0; lastFrame = now;
    if (!wr || !wr->applied) { greySince = outSince = 0; lastLvl = 0; return; }
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    if (g_robTimer) { greySince = outSince = 0; lastLvl = 0; return; }                         // (a store robbery's own timer comes first)
    if (wanted <= 0) { if (now - lastWantedMs > 2000) { greySince = outSince = 0; lastLvl = 0; } return; }
    lastWantedMs = now;
    if (uint8_t* w = WantedRecord()) *(int*)(w + 0x30) = 0;                                   // the game's own exit rule: off
    // a pause (menu, loading) must not count as hiding
    if (dt > 500) { if (greySince) greySince += dt; if (outSince) outSince += dt; }
    // "unseen" = the police haven't had eyes on you for a second (SightTick: the game's own perception when police are
    // around; with no police within 150 m nobody can see you, whatever a witness reported)
    bool grey = now - g_lastSeenMs > 1000;
    if (g_robResponding) { greySince = outSince = 0; lastLvl = wanted; return; }              // police still on their way: nobody's searching yet
    if (wanted > lastLvl) { greySince = grey ? now : 0; outSince = 0; lastLvl = wanted; return; }   // a new crime: start over
    lastLvl = wanted;
    if (!grey) { if (!shownSince) shownSince = now; if (now - shownSince > 500) greySince = outSince = 0; return; }   // seen (not a flicker)
    shownSince = 0;
    if (!greySince) greySince = now;
    int lvl = wanted > 5 ? 5 : wanted;
    uint64_t normal = (uint64_t)g_normalEscapeS[lvl] * 1000;
    if (!g_smartCops) {
        if (now - greySince < normal) return;
        N(0xB302540597885499); P(player); C();                                                 // CLEAR_PLAYER_WANTED_LEVEL
        L("Escaped: %d star(s) lost after %d s unseen (Smart Cops off).", wanted, g_normalEscapeS[lvl]);
    } else {
        float c[3], me[3]; bool inside = true;
        N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                 // PLAYER_PED_ID
        GetPos(ped, me);
        float r = g_radOverride[lvl] > 0 ? g_radOverride[lvl] : g_radOrig[0][lvl];
        if (r > 0 && GetCircleCentre(c)) { float dx = me[0] - c[0], dy = me[1] - c[1]; inside = dx * dx + dy * dy <= r * r; }
        if (inside) outSince = 0; else if (!outSince) outSince = now;
        uint64_t smart = (uint64_t)(g_hiddenEscapeMs + (lvl - 1) * g_hiddenPerStarMs);
        if (outSince && now - outSince >= normal) {
            N(0xB302540597885499); P(player); C();                                             // CLEAR_PLAYER_WANTED_LEVEL
            L("Escaped: %d star(s) lost - out of the search circle and unseen for %d s (Smart Cops).", wanted, g_normalEscapeS[lvl]);
        } else if (now - greySince >= smart) {
            N(0xB302540597885499); P(player); C();                                             // CLEAR_PLAYER_WANTED_LEVEL
            L("Escaped: %d star(s) lost - the police gave up the search after %llu s (Smart Cops).", wanted, (unsigned long long)(smart / 1000));
        } else return;
    }
    g_lastEscapeMs = now;
    greySince = outSince = 0; lastLvl = 0;
}

// The stars say whether the police can see you. When no cop has had a line of sight to you for 1.5 s, they go grey
// (the police search instead of homing in on you) - even right after a crime was reported, with no cop near yet.
// Who decides whether the police can see you:
//  - the game, whenever police are around (its own perception: line of sight, hearing, helicopters... - the stars go
//    solid / grey and the circle red-blue / grey accordingly). CombatTweaksNG doesn't second-guess it then.
//  - CombatTweaksNG, when there's no cop, SWAT or soldier within 150 m (helicopters 750 m): then nobody can see you, so
//    the stars and the circle go grey - even if a witness just reported you (the game would show you as "seen").
static void SightTick() {
    static uint64_t unseenSince;
    N(0x4F8644AF03D0E0D6); uint64_t player = *shvNativeCall() & 0xFFFFFFFF;                  // PLAYER_ID
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    N(0xE28E54788CE8F12D); P(player); int wanted = (int)*shvNativeCall();                   // GET_PLAYER_WANTED_LEVEL
    uint64_t now = GetTickCount64();
    if (wanted <= 0) { unseenSince = 0; g_lastSeenMs = 0; s_f09_grey = 0; return; }
    N(0x0A6EB355EE14A2DB); P(player); bool grey = *shvNativeCall() & 0xFF;                   // ARE_PLAYER_STARS_GREYED_OUT
    bool copsAround = CopsNear(ped, 150.f);
    if (copsAround) {                                                                                 // police around: the game decides
        unseenSince = 0;
        if (!grey && now >= g_hideUntil) g_lastSeenMs = now;
        s_f09_grey = grey ? 1 : 2;
        return;
    }
    s_f09_grey = 1;                                                                              // nobody can see you
    if (g_robTimer || grey) { unseenSince = 0; return; }
    N(0x424D4687FA1E5652); P(player); if (*shvNativeCall() & 0xFF) { unseenSince = 0; return; }   // IS_PLAYER_DEAD
    if (!unseenSince) { unseenSince = now; return; }
    if (now - unseenSince < 1000) return;
    float c[3]; bool have = GetCircleCentre(c);                                                // grey the stars; the search stays put
    N(0xAD73CE5A09E42D12); P(player); C();                                                     // FORCE_START_HIDDEN_EVASION
    if (have) SetCircleCentre(c);
    static uint64_t lastLog; if (now - lastLog > 30000) { lastLog = now; L("No police nearby: %d star(s) grey, search stays where it was.", wanted); }
    unseenSince = 0;
}

// Loaded / StoreRobberyEnhanced-detected popups (feed ticker on the left), once the player is in the game.
static void StartupMessages() {
    static bool done; if (done) return;
    N(0xD80958FC74E988A6); uint64_t ped = *shvNativeCall() & 0xFFFFFFFF;                     // PLAYER_PED_ID
    N(0x7239B21A38F536BA); P(ped); if (!(*shvNativeCall() & 0xFF)) return;                   // DOES_ENTITY_EXIST
    N(0x5A859503B0C08678); if (!(*shvNativeCall() & 0xFF)) return;                            // IS_SCREEN_FADED_IN
    N(0xD9D2CFFF49FAB35F); if (*shvNativeCall() & 0xFF) return;                                // IS_PLAYER_SWITCH_IN_PROGRESS
    static uint64_t readySince; uint64_t now = GetTickCount64();
    if (!readySince) { readySince = now; return; }
    if (now - readySince < 4000) return;                                                         // let the loading screen fade away
    done = true;
    char kn[32] = "F7"; UINT sc = MapVirtualKeyA(g_menuKey, MAPVK_VK_TO_VSC); GetKeyNameTextA((LONG)(sc << 16), kn, sizeof kn);
    static char m1[160], m2[200];
    snprintf(m1, sizeof m1, "~b~Combat Tweaks NG v" NG_VERSION "~w~ is now active. Press ~y~%s~w~ for the menu.", kn);
    N(0x202709F4C58A0424); P((uint64_t)"STRING"); C();                                       // BEGIN_TEXT_COMMAND_THEFEED_POST
    N(0x6C188BE134E074AA); P((uint64_t)m1); C();
    N(0x2ED7843F8F801023); P(1); P(1); C();                                                  // END_..._TICKER (important)
    if (g_sreInstalled)
        snprintf(m2, sizeof m2, g_compatSre ? "~g~StoreRobberyEnhanced detected.~w~ Police overhaul applied to its robberies."
                                            : "~y~StoreRobberyEnhanced detected~w~, but compatibility is switched off in CombatTweaksNG.ini.");
    else
        snprintf(m2, sizeof m2, "~c~StoreRobberyEnhanced not detected.~w~ Using Combat Tweaks NG's own robbery timer.");
    N(0x202709F4C58A0424); P((uint64_t)"STRING"); C();
    N(0x6C188BE134E074AA); P((uint64_t)m2); C();
    N(0x2ED7843F8F801023); P(0); P(1); C();
    L("Startup messages shown.");
}

static void ScriptMain() {
    uint64_t lastRad = 0, lastStore = 0, lastTune = 0, lastStat = GetTickCount64();
    for (;;) {
        StartupMessages();
        std::vector<int> keys; EnterCriticalSection(&g_keyCs); keys.swap(g_keys); LeaveCriticalSection(&g_keyCs);
        for (int k : keys) {
            if (k == g_menuKey) { g_menuOpen = !g_menuOpen; if (g_items[g_sel].k == IK_HEADER) MoveSel(1); continue; }
            if (!g_menuOpen) continue;
            if (k == VK_UP || k == VK_NUMPAD8) MoveSel(-1);
            else if (k == VK_DOWN || k == VK_NUMPAD2) MoveSel(1);
            else if (k == VK_LEFT || k == VK_NUMPAD4) Activate(g_items[g_sel], -1);
            else if (k == VK_RIGHT || k == VK_NUMPAD6) Activate(g_items[g_sel], +1);
            else if (k == VK_RETURN || k == VK_NUMPAD5) Activate(g_items[g_sel], 0);
            else if (k == VK_BACK || k == VK_ESCAPE) g_menuOpen = false;
        }
        if (g_menuOpen) DrawMenu();
        uint64_t now = GetTickCount64();
        if (now - lastStore > 250) { StoreRobberyTick(); SightTick(); lastStore = now; }
        RobberyFrame();
        NormalEscapeFrame();   // (RadiusEscapeFrame retired: the game's exit rule is now off, nothing to undo)

        if (now - lastRad > 1000) { RadiusTick(); lastRad = now; }
        if (now - lastTune > 3000) { WantedTuningTick(); lastTune = now; }
        if (now - lastStat > 60000) { Verify("periodic"); Stats("periodic", false); lastStat = now; }
        shvScriptWait(0);
    }
}
static bool HookUpShv() {
    HMODULE shv = nullptr;
    for (int i = 0; i < 1200 && !shv; ++i) { shv = GetModuleHandleA("ScriptHookV.dll"); if (!shv) Sleep(100); }
    if (!shv) return false;
    shvScriptRegister = (decltype(shvScriptRegister))GetProcAddress(shv, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z");
    shvScriptWait = (decltype(shvScriptWait))GetProcAddress(shv, "?scriptWait@@YAXK@Z");
    shvKeyboardHandlerRegister = (decltype(shvKeyboardHandlerRegister))GetProcAddress(shv, "?keyboardHandlerRegister@@YAXP6AXKGEHHHH@Z@Z");
    shvNativeInit = (decltype(shvNativeInit))GetProcAddress(shv, "?nativeInit@@YAX_K@Z");
    shvNativePush64 = (decltype(shvNativePush64))GetProcAddress(shv, "?nativePush64@@YAX_K@Z");
    shvNativeCall = (decltype(shvNativeCall))GetProcAddress(shv, "?nativeCall@@YAPEA_KXZ");
    shvWorldGetAllPeds = (decltype(shvWorldGetAllPeds))GetProcAddress(shv, "?worldGetAllPeds@@YAHPEAHH@Z");
    shvGetBase = (decltype(shvGetBase))GetProcAddress(shv, "?getScriptHandleBaseAddress@@YAPEAEH@Z");
    if (!shvScriptRegister || !shvScriptWait || !shvKeyboardHandlerRegister || !shvNativeInit || !shvNativePush64 || !shvNativeCall) return false;
    shvKeyboardHandlerRegister(OnKey);
    shvScriptRegister(g_self, ScriptMain);
    return true;
}

// ---------------------------------------------------------------- build all features
static void Build() {
    g_fs.reserve(48);
    auto add = [&](const char* id, const char* name, const char* sec, const char* key, int def) -> Feature& { g_fs.push_back(Feature{id, name, sec, key, def}); return g_fs.back(); };
    uint8_t* p;

    { auto& f = add("F08", "GTA IV wanted radius", "WantedRadius", "Enabled", 1);
      p = Sig("F08_RESET"); Need(f, p, "F08_RESET"); if (p) AddBytes(f, p + 6, "00", "01");
      p = Sig("F08_CALL"); Need(f, p, "F08_CALL"); if (p) AddCallRetarget(f, p + 9, (void*)st_ret_f08, nullptr); }
    { auto& f = add("F09", "Radius flashes grey while police can't see you", "WantedRadius", "FlashGrayWhenNotSeen", 1);
      p = Sig("F09_RATE"); Need(f, p, "F09_RATE"); if (p) { AddBytes(f, p + 1, "FA 00 00 00", "E8 03 00 00"); }
      p = Sig("F09_COLOR"); Need(f, p, "F09_COLOR"); if (p) AddCall(f, p, 9, (void*)st_f09, "41 89 C0"); }
    { auto& f = add("F05", "Police may arrest above one star", "Police", "ArrestsAboveOneStar", 1);
      p = Sig("F05"); Need(f, p, "F05"); if (p) AddBytes(f, p + 8, "02", "00"); }
    { auto& f = add("F06", "No psychic police (wider search radius, no live position drift)", "Police", "DisableCopSixthSense", 1);
      p = Sig("F06"); Need(f, p, "F06");
      if (p && !g_near) f.err = "no near memory";
      if (p) { AddDisp(f, p + 9, p + 5, g_snapTable); AddDisp(f, p + 0x18, p + 0x14, g_snapConst); AddBytes(f, p + 0x37, "58", "10"); if (f.err.empty()) f.spans.back().overlapF06L = true; } }
    { auto& f = add("F06L", "Last-known-position refresh (periodic/distance)", nullptr, nullptr, 0);
      p = Sig("F06"); Need(f, p, "F06"); if (p) { s_f06_cont = (uint64_t)(p + 0x3C); AddJmp(f, p + 0x32, 10, (void*)st_f06); } }
    { auto& f = add("F21", "Law peds use normal weapon selection", "Police", "NormalLawWeaponSelection", 1);
      p = Sig("F21"); Need(f, p, "F21"); if (p) { AddBytes(f, p + 0xC, "40 00 00 28", "00 00 00 00"); AddBytes(f, p + 0x34, "40 00 00 28", "00 00 00 00"); } }
    { auto& f = add("F15", "Ambient cops use their ped-personality loadout", "Police", "DisableForcedAmbientCopLoadout", 1);
      p = Sig("F15"); Need(f, p, "F15"); if (p) AddCallRetarget(f, p + 3, (void*)st_ret_f15, nullptr); }
    { auto& f = add("F20", "Dispatch crews keep metadata loadouts", "Police", "DisableForcedDispatchLoadouts", 1);
      for (const char* n : {"F20_SWAT", "F20_DRIVER", "F20_HELI", "F20_BOAT"}) Need(f, Sig(n), n);
      if (f.err.empty()) {
          AddCallRetarget(f, Sig("F20_SWAT") + 9, (void*)st_f20_swat, &s_f20_orig);
          AddCallRetarget(f, Sig("F20_DRIVER") + 9, (void*)st_f20_swat, &s_f20_orig);
          AddCallRetarget(f, Sig("F20_HELI") + 5, (void*)st_f20_heli, &s_f20_orig);
          AddCallRetarget(f, Sig("F20_BOAT") + 9, (void*)st_f20_boat, &s_f20_orig);
      } }
    { auto& f = add("F11", "Dispatched police vehicles/boats need not be FLAG_LAW_ENFORCEMENT", "Dispatch", "DisablePoliceAutomobileFlagRequirement", 1);
      p = Sig("F11"); Need(f, p, "F11");
      if (p) { uint8_t* s = p + 4; s_f11_cont = (uint64_t)(s + 9); s_f11_take = (uint64_t)Rel8(s + 8); AddJmp(f, s, 9, (void*)st_f11); } }
    { auto& f = add("F12", "Any DT_SwatAutomobile model may be used", "Dispatch", "RemoveSwatAutomobileRestriction", 1);
      p = Sig("F12"); Need(f, p, "F12"); if (p) AddBytes(f, p + 0x27, "73", "00"); }
    p = Sig("F13");
    { auto& f = add("F13_0", "SWAT seating mode 0: straphangers on every eligible vehicle", nullptr, nullptr, 0); Need(f, p, "F13"); if (p) AddBytes(f, p + 0x32, "74", "EB"); }
    { auto& f = add("F13_1", "SWAT seating mode 1: only FBI2/SHERIFF2 carry straphangers", nullptr, nullptr, 0); Need(f, p, "F13");
      if (p) { s_f13_model = (uint64_t)Rip(p + 0x32, p + 0x2E); s_f13_join = (uint64_t)Rel8(p + 0x33); AddJmp(f, p + 0x2C, 8, (void*)st_f13m1); } }
    { auto& f = add("F13_2", "SWAT seating mode 2: everyone seated inside", nullptr, nullptr, 0); Need(f, p, "F13"); if (p) AddBytes(f, p + 0x18, "74", "EB"); }
    { auto& f = add("F14", "Four-officer SWAT cars (seated layout)", "Dispatch", "FourManSwatCars", 1);
      Need(f, Sig("F14_OWNER"), "F14_OWNER"); Need(f, Sig("F14"), "F14");
      if (f.err.empty()) { AddBytes(f, Sig("F14_OWNER") + 2, "03", "04"); AddCallRetarget(f, Sig("F14") + 0xC, (void*)st_f14, &s_f14_orig); } }
    { auto& f = add("F16", "Ambient vehicles pick a random occupant", "Dispatch", "RandomizeVehicleOccupants", 1);
      p = Sig("F16"); Need(f, p, "F16"); if (p) AddCall(f, p + 0x1B, 7, (void*)st_f16, "89 C3"); }
    { auto& f = add("F17", "Roadblocks on dirt roads, never on water nodes", "Dispatch", "EnableDirtRoadRoadblocks", 1);
      for (const char* n : {"F17A", "F17B", "F17C"}) Need(f, Sig(n), n);
      if (f.err.empty()) {
          AddBytes(f, Sig("F17A") + 7, "00", "01"); AddBytes(f, Sig("F17A") + 9, "00", "01");
          AddCallRetarget(f, Sig("F17B") + 5, (void*)st_f17b, &s_f17b_orig);
          AddCallRetarget(f, Sig("F17C") + 0xB, (void*)st_f17c, &s_f17c_orig);
      } }
    { auto& f = add("F22", "Roadblock prop lists without a traffic cone are accepted", "Dispatch", "AllowAlternativeRoadblockProps", 1);
      p = Sig("F22"); Need(f, p, "F22"); if (p) AddCallRetarget(f, p + 3, (void*)st_f22, &s_f22_orig); }
    { auto& f = add("F01", "Boat-mounted weapons", "Vehicles", "BoatWeapons", 1);
      p = Sig("F01"); Need(f, p, "F01"); if (p) AddBytes(f, p + 0xB, "83 B9 28 0C 00 00 0D", "81 7F 10 7E 31 76 D2"); }
    { auto& f = add("F02", "Submarines switch between underwater and surface weapons", "Vehicles", "SubWeaponsAutoSwitch", 1);
      p = Sig("F02"); Need(f, p, "F02"); if (p) { s_f02_ok = (uint64_t)(p + 13); s_f02_fail = (uint64_t)Rip(p + 13, p + 9); AddJmp(f, p, 13, (void*)st_f02); } }
    { auto& f = add("F03", "Armed subs/boats in SubmarineChase use their weapons (experimental)", "Vehicles", "SubAiWeaponUse", 0);
      p = Sig("F03"); Need(f, p, "F03"); Need(f, Sig("F03_CTOR"), "F03_CTOR");
      if (f.err.empty()) {
          s_f03_pool = (uint64_t)Rip(p + 7, p + 3); s_f03_alloc = (uint64_t)Rip(p + 0x17, p + 0x13); s_f03_ctor = (uint64_t)Sig("F03_CTOR");
          s_f03_vt = g_stamp == 0x6AA45F10 ? (uint64_t)(g_base + 0x26F7760) : 0;
          AddCallRetarget(f, p + 0x31, (void*)st_f03, &s_f03_orig);
      } }
    { auto& f = add("F04", "Submarine searchlights work in daylight", "Vehicles", "SubDaytimeSearchlights", 1);
      p = Sig("F04"); Need(f, p, "F04"); if (p) AddCallRetarget(f, p + 5, (void*)st_f04, &s_f04_orig); }
    { auto& f = add("F18", "AI won't smash out bullet-resistant windows", "Vehicles", "DontBreakBulletResistantWindows", 1);
      Need(f, Sig("F18G"), "F18G"); Need(f, Sig("F18P"), "F18P");
      if (f.err.empty()) {
          p = Sig("F18G"); s_f18g_cont = (uint64_t)(p + 13); s_f18g_take = (uint64_t)Rel8(p + 12); AddJmp(f, p, 13, (void*)st_f18g);
          p = Sig("F18P"); s_f18p_cont = (uint64_t)(p + 16); AddJmp(f, p, 16, (void*)st_f18p);
      } }
    { auto& f = add("F19", "Police on ATVs can dismount", "Vehicles", "LetAtvCopsDismount", 1);
      p = Sig("F19"); Need(f, p, "F19"); if (p) { s_f19_cont = (uint64_t)(p + 6); AddJmp(f, p, 6, (void*)st_f19); } }
    { auto& f = add("F10", "Smoke-proof (gas mask) peds ignore tear-gas clouds", "GasMaskPeds", "IgnoreSmokeClouds", 1);
      p = Sig("F10"); Need(f, p, "F10"); if (p) { uint64_t o = 0; AddCallRetarget(f, p + 6, (void*)F10_Hook, &o); g_f10Orig = (EventCheckFn)o; } }
    { auto& f = add("F07", "Scenarios may use their forced props", "Misc", "AllowForcedPropsInScenarios", 1);
      p = Sig("F07"); Need(f, p, "F07"); if (p) AddBytes(f, p, "8B 44 24 60 85", "41 B6 01 EB 11"); }

    if ((p = Sig("RADIUS"))) { g_radArr[1] = Rip(p + 0x11, p + 0xD); g_radArr[0] = Rip(p + 0x27, p + 0x23); }
}

static DWORD WINAPI Worker(LPVOID) {
    GetModuleFileNameA(nullptr, g_dir, MAX_PATH); char* sl = strrchr(g_dir, '\\'); if (sl) sl[1] = 0;
    snprintf(g_iniPath, MAX_PATH, "%sCombatTweaksNG.ini", g_dir);
    char lp[MAX_PATH]; snprintf(lp, MAX_PATH, "%sCombatTweaksNG.log", g_dir); g_log = fopen(lp, "w");
    g_base = (uint8_t*)GetModuleHandleA(nullptr);
    auto nt = (IMAGE_NT_HEADERS64*)(g_base + ((IMAGE_DOS_HEADER*)g_base)->e_lfanew);
    g_stamp = nt->FileHeader.TimeDateStamp;
    L("CombatTweaksNG v" NG_VERSION " - game build stamp 0x%X%s", g_stamp, g_stamp == 0x6AA45F10 ? " (1.0.1158.16)" : " (untested build - using signatures)");
    if (Ini("General", "Enabled", 1) == 0) { L("Disabled in CombatTweaksNG.ini."); return 0; }
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) if (!memcmp(sec[i].Name, ".text", 6)) { g_text = g_base + sec[i].VirtualAddress; g_textSize = sec[i].Misc.VirtualSize; break; }
    if (!g_text) { L("No .text section found - nothing patched."); return 0; }

    // wait for the protector to decrypt the code: two anchor signatures must be found twice in a row
    int stable = 0, waited = 0, n;
    while (stable < 2 && waited < 180000) {
        bool ok = FindUnique(kSigs[4].pat, &n) && FindUnique(kSigs[13].pat, &n);
        stable = ok ? stable + 1 : 0; if (stable < 2) { Sleep(100); waited += 100; }
    }
    if (stable < 2) { L("Game code never became readable within 3 minutes - nothing patched."); return 0; }
    DWORD t0 = GetTickCount();
    int found = 0;
    for (auto& s : kSigs) {
        uint8_t* p = FindUnique(s.pat, &n);
        if (p) { g_sig[s.name] = p; ++found; if (g_stamp == 0x6AA45F10 && (uint32_t)(p - g_base) != s.rva) L("  note: %s found at RVA 0x%X (expected 0x%X)", s.name, (unsigned)(p - g_base), s.rva); }
        else L("  signature %s: %s", s.name, n == 0 ? "not found" : "ambiguous");
    }
    L("Code ready after %d ms; %d/%zu signatures located in %lu ms.", waited, found, sizeof kSigs / sizeof kSigs[0], GetTickCount() - t0);
    if (!AllocNear()) L("Could not reserve memory near the game image - only byte patches will be applied.");

    // ---------------- configuration
    s_rng = GetTickCount() | 1; g_lkpRng = GetTickCount() * 2654435761u | 1; s_lkp_fn = (uint64_t)&LkpTick;
    g_smokeRange = IniF("GasMaskPeds", "SmokeExplosionVisualRangeOverride", 10.0625f);
    g_lkpPeriodic = Ini("PoliceSearch", "EnablePeriodicLKPRefresh", 0); g_lkpDistance = Ini("PoliceSearch", "EnableDistanceBasedLKPRefresh", 0);
    g_lkpIntervalS = Ini("PoliceSearch", "LKPRefreshIntervalSeconds", 30); if (g_lkpIntervalS < 1) g_lkpIntervalS = 1;
    g_lkpRadius = IniF("PoliceSearch", "LKPRandomOffsetRadiusMetres", 100.f); g_lkpMaxDist = IniF("PoliceSearch", "LKPMaxPlayerDistanceMetres", 100.f);
    g_swatSeat = Ini("Dispatch", "SwatSeatingOverride", 1); g_swatMode = Ini("Dispatch", "SwatStraphangerMode", 2); if (g_swatMode < 0 || g_swatMode > 2) g_swatMode = 2;
    for (int s = 1; s <= 5; ++s) { char k[32]; snprintf(k, sizeof k, "SearchRadiusStar%d", s); g_radOverride[s] = IniF("WantedRadius", k, 0.f); if (g_radOverride[s] < 0) g_radOverride[s] = 0; }
    { char cv[16]; GetPrivateProfileStringA("Compatibility", "StoreRobberyEnhanced", "auto", cv, sizeof cv, g_iniPath);
      g_compatAuto = _stricmp(cv, "0") != 0 && _stricmp(cv, "1") != 0; g_compatSre = !_stricmp(cv, "1"); }
    g_vanillaStores = Ini("StoreRobberies", "PinSearchToStore", 1);
    g_smartCops = Ini("PoliceSearch", "SmartCopsMode", 0);
    g_hiddenEscapeMs = Ini("PoliceSearch", "SmartCopsHiddenEscapeSeconds", 180) * 1000;
    g_hiddenPerStarMs = Ini("PoliceSearch", "SmartCopsExtraSecondsPerStar", 60) * 1000; if (g_hiddenPerStarMs < 0) g_hiddenPerStarMs = 0;
    for (int st = 1; st <= 5; ++st) { char k[40]; snprintf(k, sizeof k, "NormalEscapeSecondsStar%d", st); g_normalEscapeS[st] = Ini("PoliceSearch", k, g_normalEscapeS[st]); if (g_normalEscapeS[st] < 3) g_normalEscapeS[st] = 3; } if (g_hiddenEscapeMs < 5000) g_hiddenEscapeMs = 5000;
    g_spawnMul = IniF("PoliceSearch", "SmartCopsSpawnTimeMultiplier", 0.9f); if (g_spawnMul < 0.25f) g_spawnMul = 0.25f; if (g_spawnMul > 4.f) g_spawnMul = 4.f;
    g_respSecs = Ini("StoreRobberies", "PoliceResponseSeconds", 120); if (g_respSecs < 5) g_respSecs = 5;
    g_alarmSecs = Ini("StoreRobberies", "SilentAlarmSeconds", 60); if (g_alarmSecs < 5) g_alarmSecs = 5;
    g_showTimer = Ini("StoreRobberies", "ShowPoliceTimer", 1);
    { char sre[MAX_PATH]; snprintf(sre, MAX_PATH, "%sscripts\\StoreRobberyEnhanced.dll", g_dir); g_sreInstalled = GetFileAttributesA(sre) != INVALID_FILE_ATTRIBUTES; }
    if (g_compatAuto) g_compatSre = g_sreInstalled;   // auto: on exactly when StoreRobberyEnhanced is installed
    g_storeRadius = IniF("StoreRobberies", "StoreRadiusMetres", 30.f); if (g_storeRadius < 5.f) g_storeRadius = 5.f; g_sreHidden = Ini("StoreRobberies", "StarsStartGrey", 1);
    char kb[32]; GetPrivateProfileStringA("Menu", "Key", "F7", kb, sizeof kb, g_iniPath); g_menuKey = ParseKey(kb);

    Build();
    SetFlashRate(Ini("WantedRadius", "OutOfSightFlashRate", 1000));
    L("Applying features:");
    int on = 0, want = 0;
    for (auto& f : g_fs) {
        if (!f.key) continue;
        if (!Ini(f.sec, f.key, f.def)) { L("  %s off (ini)%s", f.id, f.err.empty() ? "" : " - and unavailable"); continue; }
        ++want;
        if (!f.err.empty()) { L("  %s UNAVAILABLE: %s", f.id, f.err.c_str()); continue; }
        if (Apply(f)) { ++on; L("  %s ON  - %s", f.id, f.name); }
    }
    if (g_swatSeat) { ++want; ApplySwat(); char id[8]; snprintf(id, sizeof id, "F13_%d", g_swatMode); Feature* f = FindF(id);
        if (f && f->applied) { ++on; L("  %s ON  - %s", id, f->name); } else L("  %s UNAVAILABLE: %s", id, f ? f->err.c_str() : "?"); }
    else L("  F13 off (SwatSeatingOverride=0)");
    if (g_lkpPeriodic || g_lkpDistance) { ++want; SetLkp(g_lkpPeriodic, g_lkpDistance); Feature* f = FindF("F06L"); if (f && f->applied) { ++on; L("  F06L ON - %s", f->name); } else L("  F06L UNAVAILABLE"); }
    for (int s = 1; s <= 5; ++s) if (g_radOverride[s] > 0) L("  Search radius %d star(s) overridden to %.0f m", s, g_radOverride[s]);
    if (!g_radArr[0]) L("  Search radius overrides unavailable (signature not found)");
    L("%d of %d requested features active.", on, want);

    BuildMenu();
    InitializeCriticalSection(&g_keyCs);
    if (HookUpShv()) {

        L("StoreRobberyEnhanced %s; compatibility %s (%s)", g_sreInstalled ? "detected" : "not installed", g_compatSre ? "ON" : "off", g_compatAuto ? "auto" : "set in INI");
        L("Store robberies: police search starts at the store %s", g_vanillaStores ? "ON" : "off");
        L("Smart Cops Mode %s (inside the search radius: %d s + %d s per extra star; dispatch spawn time x%.2f). Normal escape (Smart off): %d/%d/%d/%d/%d s",
          g_smartCops ? "ON" : "off", g_hiddenEscapeMs / 1000, g_hiddenPerStarMs / 1000, g_spawnMul, g_normalEscapeS[1], g_normalEscapeS[2], g_normalEscapeS[3], g_normalEscapeS[4], g_normalEscapeS[5]);
        L("Store robberies: police timer %s (%d s, silent alarm %d s)", g_sreInstalled ? "off - StoreRobberyEnhanced is installed and runs its own" : "ON", g_respSecs, g_alarmSecs);
        char kn[32] = "?"; UINT sc = MapVirtualKeyA(g_menuKey, MAPVK_VK_TO_VSC); GetKeyNameTextA((LONG)(sc << 16), kn, sizeof kn);
        L("In-game menu ready: press %s.", kn);
    } else {
        L("ScriptHookV not found - no in-game menu; settings come from the INI only.");
        for (;;) { Sleep(1000); RadiusTick(); static int t; if (++t % 60 == 0) { Verify("periodic"); Stats("periodic", false); } }
    }
    Sleep(30000); Verify("after 30 s"); Stats("after 30 s", true);
    return 0;
}
BOOL APIENTRY DllMain(HMODULE h, DWORD r, LPVOID reserved) {
    if (r == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); InitializeCriticalSection(&g_logCs); CloseHandle(CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr)); }
    if (r == DLL_PROCESS_DETACH && g_log) {
        // game is closing: final activity report (no locking - other threads are already gone)
        std::string s;
        for (int i = 0; i < 25; ++i) if (ng_hits[i]) { char b[96]; snprintf(b, sizeof b, "%s=%llu; ", kHitNames[i], (unsigned long long)ng_hits[i]); s += b; }
        SYSTEMTIME t; GetLocalTime(&t);
        fprintf(g_log, "[%02d:%02d:%02d.%03d] Game closing. Hook activity this session: %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, s.empty() ? "none" : s.c_str());
        fflush(g_log);
    }
    return TRUE;
}
