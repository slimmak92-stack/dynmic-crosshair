// DynamicCrosshair - PC port (GTA San Andreas 1.0 US, x86 ASI plugin)
//
// Drop DynamicCrosshair.asi into the GTA SA folder (needs an ASI loader).
// dynamiccrosshair.ini is created next to the .asi on first launch.
//
// How it works: hooks IDirect3DDevice9::EndScene (vtable patch, chains to any
// earlier hook such as SA-MP's), and draws the crosshair with DrawPrimitiveUP.
// Game data is read from fixed addresses of the 1.0 US exe; other exe versions
// are refused instead of being patched blindly.
//
// NOTE: addresses/offsets below come from the commonly documented 1.0 US layout
// and were NOT runtime-tested in the build environment. Debug=1 logs what is read.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstdarg>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cmath>
#include <algorithm>

namespace {

// ---------------- game addresses (GTA SA 1.0 US) ----------------
constexpr uintptr_t ADDR_VERSION_CHECK = 0x82457C;  // uint16 == 0x94BF on 1.0 US
constexpr uintptr_t ADDR_D3D_DEVICE    = 0xC97C28;  // IDirect3DDevice9*
constexpr uintptr_t ADDR_PLAYER_PED    = 0xB6F5F0;  // CPlayerPed*
constexpr uintptr_t ADDR_CAMERA        = 0xB6F028;  // TheCamera
constexpr uintptr_t ADDR_CHAIR_MULT_X  = 0xB6EC14;  // CCamera::m_f3rdPersonCHairMultX
constexpr uintptr_t ADDR_CHAIR_MULT_Y  = 0xB6EC10;  // CCamera::m_f3rdPersonCHairMultY
constexpr uintptr_t ADDR_USER_PAUSE    = 0xB7CB49;  // CTimer::m_UserPause
constexpr uintptr_t ADDR_CODE_PAUSE    = 0xB7CB48;  // CTimer::m_CodePause
constexpr uintptr_t ADDR_MENU_ACTIVE   = 0xBA67A4;  // FrontEndMenuManager.m_bMenuActive
constexpr uintptr_t ADDR_PED_POOL      = 0xB74490;  // CPool<CPed>** (CPools::ms_pPedPool)
constexpr uintptr_t ADDR_VEH_POOL      = 0xB74494;  // CPool<CVehicle>**
constexpr int POOL_OBJECTS = 0x0, POOL_FLAGS = 0x4, POOL_SIZE = 0x8;
constexpr int PED_STRIDE = 0x7C4, VEH_STRIDE = 0x5A0;
constexpr int PED_HEALTH = 0x540;      // float
constexpr int PED_LAST_DAM_ENT = 0x764; // CEntity* of last damager
constexpr int VEH_HEALTH = 0x4C0;      // float
constexpr int WEAPON_CLIP = 0x8;       // ammo in clip
constexpr uintptr_t ADDR_GAME_TIME     = 0xB7CB84;  // CTimer::m_snTimeInMilliseconds
constexpr int WEAPON_NEXT_SHOT = 0x10;  // CWeapon::m_nTimer (game ms when reload/next shot ends)
constexpr uintptr_t ADDR_CHud_DrawCrossHairs = 0x58E020; // optional hide (CrosshairHideHud)

// CPed offsets
constexpr int PED_WEAPONS     = 0x5A0;  // CWeapon[13], 0x1C each
constexpr int PED_ACTIVE_SLOT = 0x718;  // byte
constexpr int PED_MOVESPEED   = 0x44;   // CVector (CPhysical::m_vecMoveSpeed)
constexpr int PED_FLAGS_DUCK  = 0x46F;  // bit 2 = bIsDucking
constexpr int WEAPON_SIZE     = 0x1C;
constexpr int WEAPON_STATE    = 0x4;    // 2 = reloading

// CCam array
constexpr int CAM_ACTIVE_IDX  = 0x59;   // byte in TheCamera
constexpr int CAM_ARRAY       = 0x174;
constexpr int CAM_SIZE        = 0x238;
constexpr int CAM_MODE        = 0x0C;   // u16

template <class T> T rd(uintptr_t a) { return *reinterpret_cast<T*>(a); }

// ---------------- settings ----------------
struct Settings {
    int enabled = 1, mode = 0, style = 0;
    int showPistol = 1, showShotgun = 1, showSMG = 1, showRifle = 1, showHeavy = 1;
    float spread = 12.f, standSpread = 0.f, crouchSpread = -3.f, stanceSpeed = 8.f;
    int r = 255, g = 255, b = 255, a = 230;
    float size = 9.f, thickness = 2.f, gap = 4.f, offX = 0.f, offY = 0.f;
    int hideHud = 1, hideRender = 0;
    float gameX = 0.f, gameY = 0.f;   // optional overrides (fraction of screen) for Mode=0
    int reloadAnim = 1; float reloadLineDim = 0.35f; int reloadPulse = 1;
    int hitMark = 1; float hitSize = 8.f; int hitAlpha = 255; float hitKillScale = 1.6f;
    int hitR = 255, hitG = 255, hitB = 255; float hitTime = 0.25f; int hitVehicle = 0;
    int debug = 0;
    int forceShow = 0;   // test: draw crosshair always (ignores aim/slot checks)
};
Settings S;
char g_iniPath[MAX_PATH];
char g_logPath[MAX_PATH];
const char* SEC = "DynamicCrosshair";

int  GI(const char* k, int d) {
    char def[32], out[64]; sprintf_s(def, "%d", d);
    GetPrivateProfileStringA(SEC, k, "", out, sizeof(out), g_iniPath);
    if (!out[0]) { WritePrivateProfileStringA(SEC, k, def, g_iniPath); return d; }
    return atoi(out);
}
float GF(const char* k, float d) {
    char def[32], out[64]; sprintf_s(def, "%g", d);
    GetPrivateProfileStringA(SEC, k, "", out, sizeof(out), g_iniPath);
    if (!out[0]) { WritePrivateProfileStringA(SEC, k, def, g_iniPath); return d; }
    return (float)atof(out);
}

void LoadConfig() {
    S.enabled = GI("Enabled", S.enabled);
    S.mode = GI("CrosshairMode", 0);           // 1 = screen centre, 0 = game's own aim point
    S.style = GI("CrosshairStyle", S.style);        // 0 cross, 1 cross+dot, 2 T-shape, 3 square ring
    S.showPistol = GI("ShowPistol", 1); S.showShotgun = GI("ShowShotgun", 1);
    S.showSMG = GI("ShowSMG", 1); S.showRifle = GI("ShowRifle", 1); S.showHeavy = GI("ShowHeavy", 1);
    S.spread = GF("CrosshairSpread", S.spread);
    S.standSpread = GF("CrosshairStandSpread", S.standSpread);
    S.crouchSpread = GF("CrosshairCrouchSpread", S.crouchSpread);
    S.stanceSpeed = GF("CrosshairStanceSpeed", S.stanceSpeed);
    S.r = GI("CrosshairR", S.r); S.g = GI("CrosshairG", S.g); S.b = GI("CrosshairB", S.b);
    S.a = GI("CrosshairAlpha", S.a);
    S.size = GF("CrosshairSize", S.size); S.thickness = GF("CrosshairThickness", S.thickness);
    S.gap = GF("CrosshairGap", S.gap);
    S.offX = GF("CrosshairOffsetX", 0.f); S.offY = GF("CrosshairOffsetY", 0.f);
    S.hideHud = GI("CrosshairHideHud", 1); S.hideRender = GI("CrosshairHideRender", 0);
    S.gameX = GF("CrosshairGameX", 0.f); S.gameY = GF("CrosshairGameY", 0.f);
    S.reloadAnim = GI("ReloadAnim", 1); S.reloadLineDim = GF("ReloadLineDim", S.reloadLineDim);
    S.reloadPulse = GI("ReloadPulse", 1);
    S.hitMark = GI("HitMark", 1); S.hitSize = GF("HitMarkSize", S.hitSize);
    S.hitAlpha = GI("HitMarkAlpha", S.hitAlpha); S.hitKillScale = GF("HitMarkKillScale", S.hitKillScale);
    S.hitR = GI("HitMarkR", 255); S.hitG = GI("HitMarkG", 255); S.hitB = GI("HitMarkB", 255);
    S.hitTime = GF("HitMarkTime", S.hitTime); S.hitVehicle = GI("HitMarkVehicle", 0);
    S.debug = GI("Debug", 0);
    S.forceShow = GI("CrosshairForceShow", 0);
}

// ---------------- logging ----------------
void Log(const char* fmt, ...) {
    char buf[512]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    char line[600]; sprintf_s(line, "[DXH] %s\n", buf);
    OutputDebugStringA(line);
    if (g_logPath[0]) { FILE* f = nullptr; if (fopen_s(&f, g_logPath, "a") == 0 && f) { fputs(line, f); fclose(f); } }
}

// ---------------- game state ----------------
struct Vtx { float x, y, z, rhw; DWORD c; };
float g_curSpread = 0.f;
DWORD g_lastTick = 0;

bool IsAimMode(unsigned m) {
    // 53 = aim weapon (confirmed in log); 7 = sniper scope (log: slot 6, cam 7) is excluded on purpose.
    // 55/65 = aim from car / attached, 8/51 = rocket launcher: from the usual eCamMode list, not yet confirmed.
    return m == 53 || m == 55 || m == 65 || m == 8 || m == 51;
}

bool SlotAllowed(int slot) {
    switch (slot) {
        case 2: return S.showPistol;
        case 3: return S.showShotgun;
        case 4: return S.showSMG;
        case 5: case 6: return S.showRifle;
        case 7: return S.showHeavy;
        default: return false;
    }
}

void AddRect(Vtx*& v, float x0, float y0, float x1, float y1, DWORD c) {
    v[0] = {x0, y0, 0.f, 1.f, c}; v[1] = {x1, y0, 0.f, 1.f, c}; v[2] = {x0, y1, 0.f, 1.f, c};
    v[3] = {x1, y0, 0.f, 1.f, c}; v[4] = {x1, y1, 0.f, 1.f, c}; v[5] = {x0, y1, 0.f, 1.f, c};
    v += 6;
}

void Flush(IDirect3DDevice9* dev, Vtx* buf, UINT tris) {
    IDirect3DStateBlock9* sb = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb)) || !sb) return;
    sb->Capture();

    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    dev->SetTexture(0, nullptr);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, tris, buf, sizeof(Vtx));

    sb->Apply(); sb->Release();

}


void CenterPos(IDirect3DDevice9* dev, float& W, float& H, float& cx, float& cy) {
    D3DVIEWPORT9 vp; dev->GetViewport(&vp);
    W = (float)vp.Width; H = (float)vp.Height;
    float scale = H / 720.f;
    if (S.mode == 1) { cx = W * 0.5f; cy = H * 0.5f; }
    else {
        float mx = S.gameX > 0.f ? S.gameX : rd<float>(ADDR_CHAIR_MULT_X);
        float my = S.gameY > 0.f ? S.gameY : rd<float>(ADDR_CHAIR_MULT_Y);
        if (mx < 0.05f || mx > 0.95f) mx = 0.5f;   // sanity: fall back to centre on garbage
        if (my < 0.05f || my > 0.95f) my = 0.5f;
        cx = W * mx; cy = H * my;
    }
    cx += S.offX * scale; cy += S.offY * scale;
}

// ---- hit detection by polling pools (no hook on CWeapon::DoBulletImpact) ----
struct Track { float hp = -1.f; };
Track g_pedTrack[140 + 64], g_vehTrack[110 + 64];
DWORD g_hitStart = 0; bool g_hitKill = false;
DWORD g_lastFire = 0; int g_lastClip = -1; int g_lastSlot = -1;

void UpdateHits() {
    DWORD now = GetTickCount();
    uintptr_t player = rd<uintptr_t>(ADDR_PLAYER_PED);
    if (!player || !S.hitMark) return;

    // detect the player firing (clip drops) - used to attribute vehicle damage
    int slot = rd<uint8_t>(player + PED_ACTIVE_SLOT);
    if (slot >= 0 && slot < 13) {
        int clip = (int)rd<uint32_t>(player + PED_WEAPONS + slot * WEAPON_SIZE + WEAPON_CLIP);
        if (slot == g_lastSlot && g_lastClip >= 0 && clip < g_lastClip) g_lastFire = now;
        g_lastSlot = slot; g_lastClip = clip;
    }

    uintptr_t pool = rd<uintptr_t>(ADDR_PED_POOL);
    if (pool) {
        uintptr_t objs = rd<uintptr_t>(pool + POOL_OBJECTS), flags = rd<uintptr_t>(pool + POOL_FLAGS);
        int n = std::min<int>(rd<int>(pool + POOL_SIZE), (int)(sizeof(g_pedTrack) / sizeof(Track)));
        for (int i = 0; i < n; ++i) {
            if (rd<uint8_t>(flags + i) & 0x80) { g_pedTrack[i].hp = -1.f; continue; }
            uintptr_t ped = objs + (uintptr_t)i * PED_STRIDE;
            if (ped == player) { g_pedTrack[i].hp = -1.f; continue; }
            float hp = rd<float>(ped + PED_HEALTH);
            float prev = g_pedTrack[i].hp;
            if (prev > 0.f && hp < prev && rd<uintptr_t>(ped + PED_LAST_DAM_ENT) == player) {
                g_hitStart = now; g_hitKill = hp <= 0.f;
            }
            g_pedTrack[i].hp = hp;
        }
    }
    pool = rd<uintptr_t>(ADDR_VEH_POOL);
    if (pool) {
        uintptr_t objs = rd<uintptr_t>(pool + POOL_OBJECTS), flags = rd<uintptr_t>(pool + POOL_FLAGS);
        int n = std::min<int>(rd<int>(pool + POOL_SIZE), (int)(sizeof(g_vehTrack) / sizeof(Track)));
        for (int i = 0; i < n; ++i) {
            if (rd<uint8_t>(flags + i) & 0x80) { g_vehTrack[i].hp = -1.f; continue; }
            float hp = rd<float>(objs + (uintptr_t)i * VEH_STRIDE + VEH_HEALTH);
            float prev = g_vehTrack[i].hp;
            if (S.hitVehicle && prev > 0.f && hp < prev && now - g_lastFire < 400) {
                g_hitStart = now; g_hitKill = hp <= 0.f;
            }
            g_vehTrack[i].hp = hp;
        }
    }
}

void AddLine(Vtx*& v, float x0, float y0, float x1, float y1, float th, DWORD c) {
    float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy);
    if (l < 0.001f) return;
    float nx = -dy / l * th * 0.5f, ny = dx / l * th * 0.5f;
    Vtx a{x0 + nx, y0 + ny, 0.f, 1.f, c}, b{x0 - nx, y0 - ny, 0.f, 1.f, c},
        d{x1 + nx, y1 + ny, 0.f, 1.f, c}, e{x1 - nx, y1 - ny, 0.f, 1.f, c};
    v[0] = a; v[1] = b; v[2] = d; v[3] = d; v[4] = b; v[5] = e; v += 6;
}

void DrawHitMark(IDirect3DDevice9* dev) {
    if (!S.hitMark || !g_hitStart) return;
    DWORD now = GetTickCount();
    float life = S.hitTime * 1000.f, age = (float)(now - g_hitStart);
    if (age >= life || life <= 0.f) return;
    if (rd<uint8_t>(ADDR_USER_PAUSE) || rd<uint8_t>(ADDR_CODE_PAUSE) || rd<uint8_t>(ADDR_MENU_ACTIVE)) return;

    float W, H, cx, cy; CenterPos(dev, W, H, cx, cy);
    float scale = H / 720.f, k = 1.f - age / life;
    float sz = S.hitSize * scale * (g_hitKill ? S.hitKillScale : 1.f);
    float inner = (S.gap + 3.f) * scale + (1.f - k) * 3.f * scale, outer = inner + sz;
    float th = std::max(1.f, 2.f * scale * (g_hitKill ? 1.3f : 1.f));
    int ia = std::clamp((int)(S.hitAlpha * k), 0, 255);
    DWORD col = g_hitKill ? D3DCOLOR_ARGB(ia, 255, 40, 40)
                          : D3DCOLOR_ARGB(ia, std::clamp(S.hitR,0,255), std::clamp(S.hitG,0,255), std::clamp(S.hitB,0,255));
    const float d = 0.70710678f;
    Vtx buf[6 * 4], *v = buf;
    for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2)
        AddLine(v, cx + sx * inner * d, cy + sy * inner * d, cx + sx * outer * d, cy + sy * outer * d, th, col);
    Flush(dev, buf, (UINT)((v - buf) / 3));
}

// returns true while our crosshair owns the aim display (used to hide the native one)
bool DrawCrosshair(IDirect3DDevice9* dev) {
    if (!S.enabled) return false;
    if (rd<uint8_t>(ADDR_USER_PAUSE) || rd<uint8_t>(ADDR_CODE_PAUSE) || rd<uint8_t>(ADDR_MENU_ACTIVE)) return false;

    uintptr_t ped = rd<uintptr_t>(ADDR_PLAYER_PED);
    if (!ped) { if (S.debug) { static int n; if (n++ < 3) Log("player ped pointer is null"); } return false; }

    int camIdx = rd<uint8_t>(ADDR_CAMERA + CAM_ACTIVE_IDX);
    if (camIdx < 0 || camIdx > 2) camIdx = 0;
    unsigned camMode = rd<uint16_t>(ADDR_CAMERA + CAM_ARRAY + camIdx * CAM_SIZE + CAM_MODE);
    int slot = rd<uint8_t>(ped + PED_ACTIVE_SLOT);
    if (S.debug) {
        static DWORD lastSt; DWORD t = GetTickCount();
        if (t - lastSt > 1000) { lastSt = t; Log("state: ped=%p camIdx=%d camMode=%u slot=%d aimMode=%d slotOk=%d",
            (void*)ped, camIdx, camMode, slot, (int)IsAimMode(camMode), (int)SlotAllowed(slot)); }
    }
    if (!S.forceShow) {
        if (!IsAimMode(camMode)) return false;
        if (!SlotAllowed(slot)) return false;
    }
    if (slot < 0 || slot > 12) slot = 0;

    uintptr_t wep = ped + PED_WEAPONS + slot * WEAPON_SIZE;
    bool reloading = rd<uint32_t>(wep + WEAPON_STATE) == 2;

    // spread (stance + movement), smoothed
    float speed = std::sqrt(rd<float>(ped + PED_MOVESPEED) * rd<float>(ped + PED_MOVESPEED) +
                            rd<float>(ped + PED_MOVESPEED + 4) * rd<float>(ped + PED_MOVESPEED + 4));
    bool ducking = (rd<uint8_t>(ped + PED_FLAGS_DUCK) & 0x04) != 0;
    float target = (ducking ? S.crouchSpread : S.standSpread) + S.spread * std::min(speed / 0.08f, 1.f);
    DWORD now = GetTickCount();
    float dt = g_lastTick ? std::min((now - g_lastTick) / 1000.f, 0.1f) : 0.016f;
    g_lastTick = now;
    g_curSpread += (target - g_curSpread) * std::min(1.f, S.stanceSpeed * dt);

    D3DVIEWPORT9 vp; dev->GetViewport(&vp);
    float W = (float)vp.Width, H = (float)vp.Height;
    float scale = H / 720.f;  // settings are in 720p pixels

    float cx, cy;
    if (S.mode == 1) { cx = W * 0.5f; cy = H * 0.5f; }
    else {
        float mx = S.gameX > 0.f ? S.gameX : rd<float>(ADDR_CHAIR_MULT_X);
        float my = S.gameY > 0.f ? S.gameY : rd<float>(ADDR_CHAIR_MULT_Y);
        cx = W * mx; cy = H * my;
    }
    cx += S.offX * scale; cy += S.offY * scale;

    float alpha = (float)S.a;
    if (reloading && S.reloadAnim) {
        alpha *= S.reloadLineDim;
        if (S.reloadPulse) alpha *= 0.6f + 0.4f * std::sin(now * 0.012f);
    }
    int ia = std::clamp((int)alpha, 0, 255);
    DWORD col = D3DCOLOR_ARGB(ia, std::clamp(S.r,0,255), std::clamp(S.g,0,255), std::clamp(S.b,0,255));

    float gap = std::max(0.f, S.gap + g_curSpread) * scale;
    float len = S.size * scale, th = std::max(1.f, S.thickness * scale), h = th * 0.5f;

    bool shown = false; (void)shown;
    Vtx buf[6 * 8], *v = buf;
    auto lines = [&](bool top) {
        AddRect(v, cx - h, cy + gap, cx + h, cy + gap + len, col);              // bottom
        AddRect(v, cx - gap - len, cy - h, cx - gap, cy + h, col);              // left
        AddRect(v, cx + gap, cy - h, cx + gap + len, cy + h, col);              // right
        if (top) AddRect(v, cx - h, cy - gap - len, cx + h, cy - gap, col);     // top
    };
    switch (S.style) {
        default:
        case 0: lines(true); break;
        case 1: lines(true); AddRect(v, cx - h, cy - h, cx + h, cy + h, col); break;
        case 2: lines(false); break;
        case 3: {
            float r = gap + len;
            AddRect(v, cx - r, cy - r, cx + r, cy - r + th, col);
            AddRect(v, cx - r, cy + r - th, cx + r, cy + r, col);
            AddRect(v, cx - r, cy - r + th, cx - r + th, cy + r - th, col);
            AddRect(v, cx + r - th, cy - r + th, cx + r, cy + r - th, col);
            break;
        }
    }
    UINT tris = (UINT)((v - buf) / 3);
    if (!tris) return true;

    Flush(dev, buf, tris);
    shown = true;

    // ---- reload progress ring ----
    {
        static bool prevReload = false; static int prevSlot = -1;
        static uint32_t rStart = 0, rTotal = 2000;
        uint32_t gnow = rd<uint32_t>(ADDR_GAME_TIME);
        if (reloading && (!prevReload || slot != prevSlot)) {
            uint32_t endT = rd<uint32_t>(wep + WEAPON_NEXT_SHOT);
            int32_t total = (int32_t)(endT - gnow);
            rTotal = (total >= 200 && total <= 10000) ? (uint32_t)total : 2000;  // fallback if timer value is unusable
            rStart = gnow;
            if (S.debug) Log("reload start: total=%u ms", rTotal);
        }
        prevReload = reloading; prevSlot = slot;
        if (reloading && S.reloadAnim) {
            float prog = std::clamp((float)(gnow - rStart) / (float)rTotal, 0.f, 1.f);
            float rad = (S.gap + S.size + 7.f) * scale + std::max(0.f, g_curSpread) * scale;
            float rth = std::max(1.f, th);
            const int SEG = 48;
            const float PI2 = 6.2831853f;
            Vtx rb[6 * SEG * 2], *rv = rb;
            DWORD trackCol = D3DCOLOR_ARGB(std::clamp(S.a / 4, 0, 255), std::clamp(S.r,0,255), std::clamp(S.g,0,255), std::clamp(S.b,0,255));
            DWORD fillCol  = D3DCOLOR_ARGB(std::clamp(S.a, 0, 255), std::clamp(S.r,0,255), std::clamp(S.g,0,255), std::clamp(S.b,0,255));
            for (int i = 0; i < SEG; ++i) {
                float a0 = -1.5707963f + PI2 * i / SEG, a1 = -1.5707963f + PI2 * (i + 1) / SEG;
                AddLine(rv, cx + std::cos(a0) * rad, cy + std::sin(a0) * rad, cx + std::cos(a1) * rad, cy + std::sin(a1) * rad, rth, trackCol);
            }
            int fillSeg = (int)std::ceil(prog * SEG);
            for (int i = 0; i < fillSeg && i < SEG; ++i) {
                float a0 = -1.5707963f + PI2 * i / SEG, a1 = -1.5707963f + PI2 * (i + 1) / SEG;
                AddLine(rv, cx + std::cos(a0) * rad, cy + std::sin(a0) * rad, cx + std::cos(a1) * rad, cy + std::sin(a1) * rad, rth, fillCol);
            }
            Flush(dev, rb, (UINT)((rv - rb) / 3));
        }
    }

    if (S.debug) {
        static DWORD lastLog; if (now - lastLog > 1000) { lastLog = now;
            Log("slot=%d cam=%u reload=%d duck=%d spread=%.2f", slot, camMode, reloading, ducking, g_curSpread); }
    }
    return true;
}


// ---- native crosshair hide: toggle a RET at CHud::DrawCrossHairs, only while our crosshair is active ----
uint8_t g_hudOrig = 0; bool g_hudPatched = false, g_hudReady = false;
void SetNativeHidden(bool hide) {
    if (!g_hudReady || hide == g_hudPatched) return;
    *(volatile uint8_t*)ADDR_CHud_DrawCrossHairs = hide ? 0xC3 : g_hudOrig;
    g_hudPatched = hide;
}

// ---------------- EndScene hook ----------------
typedef HRESULT (__stdcall *EndScene_t)(IDirect3DDevice9*);
EndScene_t g_origEndScene = nullptr;

HRESULT __stdcall HookedEndScene(IDirect3DDevice9* dev) {
    static int calls = 0; static int mainCalls = 0; ++calls;
    IDirect3DSurface9 *rt = nullptr, *bb = nullptr;
    bool isMain = false;
    if (SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt) {
        if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) && bb) {
            isMain = (rt == bb);
            bb->Release();
        }
        rt->Release();
    }
    if (isMain) ++mainCalls;
    if (S.debug && (calls == 1 || calls == 600)) Log("EndScene calls=%d mainPass=%d", calls, mainCalls);
    if (isMain) { UpdateHits(); bool own = DrawCrosshair(dev); DrawHitMark(dev); if (S.hideHud) SetNativeHidden(own); }
    return g_origEndScene(dev);
}

bool InstallHook(IDirect3DDevice9* dev) {
    void** vtbl = *reinterpret_cast<void***>(dev);
    DWORD old;
    if (!VirtualProtect(&vtbl[42], sizeof(void*), PAGE_READWRITE, &old)) return false;
    g_origEndScene = reinterpret_cast<EndScene_t>(vtbl[42]);
    vtbl[42] = reinterpret_cast<void*>(&HookedEndScene);
    VirtualProtect(&vtbl[42], sizeof(void*), old, &old);
    return true;
}

DWORD WINAPI InitThread(LPVOID) {
    Log("InitThread started; version word=0x%04X (expect 0x94BF)", rd<uint16_t>(ADDR_VERSION_CHECK));
    if (rd<uint16_t>(ADDR_VERSION_CHECK) != 0x94BF) {
        Log("unsupported gta_sa.exe (need 1.0 US) - plugin disabled");
        return 0;
    }
    LoadConfig();
    if (!S.enabled) { Log("Enabled=0 - plugin inactive"); return 0; }

    if (S.hideHud) {
        DWORD old;
        if (VirtualProtect((void*)ADDR_CHud_DrawCrossHairs, 1, PAGE_EXECUTE_READWRITE, &old)) {
            g_hudOrig = *(uint8_t*)ADDR_CHud_DrawCrossHairs;
            g_hudReady = g_hudOrig != 0xC3;
            Log("CHud::DrawCrossHairs first byte=0x%02X", g_hudOrig);
        }
    }

    IDirect3DDevice9* dev = nullptr;
    for (int i = 0; i < 600 && !dev; ++i) {      // wait up to ~60s for the game's device
        dev = rd<IDirect3DDevice9*>(ADDR_D3D_DEVICE);
        if (!dev) Sleep(100);
    }
    if (!dev) { Log("D3D9 device not found"); return 0; }
    Sleep(1000); // let other plugins (SA-MP etc.) finish their own hooks first
    dev = rd<IDirect3DDevice9*>(ADDR_D3D_DEVICE);
    Log("device=%p", (void*)dev);
    Log(InstallHook(dev) ? "DynamicCrosshair v1.4-pc active" : "failed to hook EndScene");
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_iniPath, MAX_PATH);
        char* dot = strrchr(g_iniPath, '.');
        strcpy_s(g_logPath, g_iniPath);
        if (dot) { strcpy_s(dot, g_iniPath + MAX_PATH - dot, ".ini"); }
        char* d2 = strrchr(g_logPath, '.'); if (d2) strcpy_s(d2, g_logPath + MAX_PATH - d2, ".log");
        CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
