// Reconstructed from strings and symbol table of libDynamicCrosshair64.so
// Target mod: DynamicCrosshair v1.4 (net.gooddoni.dynamiccrosshair)
// Host loader: Android Mod Loader (libAML.so / AMLInterface)
// Target game module: libGTASA.so (ARM64 Android, NDK r28c / Clang 19.0.1 / LLD 19.0.0)
//
// GROUND-TRUTH STATUS:
// - Verified from supplied binary strings/symbols: mod id, version, INI keys,
//   [DXH] log strings, and referenced GTASA / RenderWare / libc++ symbols.
// - Unknown / unverified (do NOT guess): exact symbol RVAs/addresses in libGTASA.so,
//   hook trampoline/detour implementations, and exact struct/global offsets.

#include <android/log.h>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace dxh {

// Build-dependent / unverified values live here.
// Any value not directly observed in a verified dump or runtime session stays unknown.
struct BuildConfig {
    // Verified strings from binary:
    const char* mod_id = "net.gooddoni.dynamiccrosshair";
    const char* mod_name = "DynamicCrosshair";
    const char* mod_version = "1.4";
    const char* target_lib = "libGTASA.so";
    const char* loader_lib = "libAML.so";
    const char* config_filename = "dynamiccrosshair.ini";

    // Unverified target addresses / offsets (must be resolved at runtime or via RE):
    uintptr_t rva_hud_draw_crosshairs = 0;      // _ZN4CHud14DrawCrossHairsEv [UNKNOWN]
    uintptr_t rva_weapon_do_bullet_impact = 0;  // _ZN7CWeapon14DoBulletImpactEP7CEntityS1_P7CVectorS3_P9CColPointi [UNKNOWN]
    uintptr_t rva_weapon_effects_render = 0;    // _ZN14CWeaponEffects6RenderEv [UNKNOWN]
    uintptr_t rva_sprite2d_draw_any_rect = 0;   // _ZN9CSprite2d11DrawAnyRectEffffffffRK5CRGBAS2_S2_S2_ [UNKNOWN]
    float default_3rd_person_ch_mult_x = 0.0f;  // m_f3rdPersonCHairMult [UNKNOWN]
    float default_3rd_person_ch_mult_y = 0.0f;  // m_f3rdPersonCHairMult [UNKNOWN]
};

// Configuration keys observed in libDynamicCrosshair64.so strings:
// Enabled, CrosshairMode, CrosshairStyle,
// ShowPistol .. ShowHeavy (weapon slots 2-7),
// CrosshairSpread, CrosshairStandSpread, CrosshairCrouchSpread, CrosshairStanceSpeed,
// CrosshairR, CrosshairG, CrosshairB, CrosshairAlpha, CrosshairSize, CrosshairThickness, CrosshairGap,
// CrosshairOffsetX, CrosshairOffsetY, CrosshairHideHud, CrosshairHideRender,
// CrosshairGameX, CrosshairGameY,
// ReloadAnim, ReloadLineDim, ReloadPulse,
// HitMark, HitMarkSize, HitMarkAlpha, HitMarkKillScale, HitMarkR, HitMarkG, HitMarkB, HitMarkTime, HitMarkVehicle,
// Debug, DebugOverlay, DebugScale.
struct IniSettings {
    int enabled = 1;                    // Enabled: 1 = aktif
    int crosshair_mode = 1;             // CrosshairMode: 1 = tengah layar, 0 = titik bidik ASLI game
    int crosshair_style = 0;            // CrosshairStyle: 0-3

    // Weapon slot toggles (slot 2-7; exact mapping between Show* and slot IDs is [UNKNOWN]):
    int show_pistol = 1;
    int show_smg = 1;
    int show_shotgun = 1;
    int show_rifle = 1;
    int show_heavy = 1;                 // ShowHeavy

    float crosshair_spread = 0.0f;
    float crosshair_stand_spread = 0.0f;
    float crosshair_crouch_spread = 0.0f;
    float crosshair_stance_speed = 0.0f;

    int crosshair_r = 255;
    int crosshair_g = 255;
    int crosshair_b = 255;
    int crosshair_alpha = 255;
    float crosshair_size = 0.0f;
    float crosshair_thickness = 0.0f;
    float crosshair_gap = 0.0f;
    float crosshair_offset_x = 0.0f;
    float crosshair_offset_y = 0.0f;
    int crosshair_hide_hud = 0;
    int crosshair_hide_render = 0;
    float crosshair_game_x = 0.0f;
    float crosshair_game_y = 0.0f;

    int reload_anim = 0;
    float reload_line_dim = 0.0f;
    int reload_pulse = 0;

    int hit_mark = 1;
    float hit_mark_size = 0.0f;
    int hit_mark_alpha = 255;
    float hit_mark_kill_scale = 0.0f;
    int hit_mark_r = 255;
    int hit_mark_g = 255;
    int hit_mark_b = 255;
    float hit_mark_time = 0.0f;
    int hit_mark_vehicle = 0;

    int debug = 0;
    int debug_overlay = 0;
    float debug_scale = 1.0f;
};

struct RuntimeState {
    bool active = false;
    int slot = 0;
    int camera_mode = 0;
    int reload = 0;
    float spread_value = 0.0f;
    int aim_source = 0;
    bool has_game_aim_pos = false;
    float game_aim_x = 0.0f;
    float game_aim_y = 0.0f;
};

inline void LogInfo(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    __android_log_print(ANDROID_LOG_INFO, "DynamicCrosshair", "[DXH] %s", buf);
}

inline void WriteDefaultIniHeader(FILE* fp) {
    std::fputs(
        "# ============================================================\n"
        "#  DynamicCrosshair - konfigurasi (dibuat otomatis)\n"
        "#  Hapus file ini kapan saja: dibuat ulang dengan nilai bawaan saat game dibuka.\n"
        "#  Key yang hilang ditambahkan otomatis.\n"
        "# ============================================================\n",
        fp);
}

inline bool LoadOrCreateConfig(const char* path, IniSettings& cfg, bool& created_new, bool& added_missing_keys) {
    created_new = false;
    added_missing_keys = false;

    FILE* fp = std::fopen(path, "r");
    if (!fp) {
        FILE* out = std::fopen(path, "w");
        if (!out) {
            LogInfo("gagal membuat %s", path);
            return false;
        }
        WriteDefaultIniHeader(out);
        std::fprintf(out, "Enabled=%d\n", cfg.enabled);
        std::fprintf(out, "CrosshairMode=%d\n", cfg.crosshair_mode);
        std::fprintf(out, "CrosshairStyle=%d\n", cfg.crosshair_style);
        std::fprintf(out, "ShowHeavy=%d\n", cfg.show_heavy);
        std::fprintf(out, "Debug=%d\n", cfg.debug);
        std::fprintf(out, "DebugOverlay=%d\n", cfg.debug_overlay);
        std::fclose(out);
        created_new = true;
        LogInfo("%s dibuat otomatis: %s", cfg.enabled ? "Konfigurasi" : "File", path);
        return true;
    }

    char line[512];
    int seen_enabled = 0;
    int seen_mode = 0;
    int seen_style = 0;
    int seen_show_heavy = 0;
    int seen_debug = 0;
    int seen_debug_overlay = 0;

    while (std::fgets(line, sizeof(line), fp)) {
        char key[128] = {0};
        int ival = 0;
        float fval = 0.0f;

        if (std::sscanf(line, " %127[^= \t\r\n] = %d", key, &ival) == 2) {
            if (std::strcmp(key, "Enabled") == 0) { cfg.enabled = ival; seen_enabled = 1; }
            else if (std::strcmp(key, "CrosshairMode") == 0) { cfg.crosshair_mode = ival; seen_mode = 1; }
            else if (std::strcmp(key, "CrosshairStyle") == 0) { cfg.crosshair_style = ival; seen_style = 1; }
            else if (std::strcmp(key, "ShowPistol") == 0) { cfg.show_pistol = ival; }
            else if (std::strcmp(key, "ShowSMG") == 0) { cfg.show_smg = ival; }
            else if (std::strcmp(key, "ShowShotgun") == 0) { cfg.show_shotgun = ival; }
            else if (std::strcmp(key, "ShowRifle") == 0) { cfg.show_rifle = ival; }
            else if (std::strcmp(key, "ShowHeavy") == 0) { cfg.show_heavy = ival; seen_show_heavy = 1; }
            else if (std::strcmp(key, "CrosshairR") == 0) { cfg.crosshair_r = ival; }
            else if (std::strcmp(key, "CrosshairG") == 0) { cfg.crosshair_g = ival; }
            else if (std::strcmp(key, "CrosshairB") == 0) { cfg.crosshair_b = ival; }
            else if (std::strcmp(key, "CrosshairAlpha") == 0) { cfg.crosshair_alpha = ival; }
            else if (std::strcmp(key, "CrosshairHideHud") == 0) { cfg.crosshair_hide_hud = ival; }
            else if (std::strcmp(key, "CrosshairHideRender") == 0) { cfg.crosshair_hide_render = ival; }
            else if (std::strcmp(key, "ReloadAnim") == 0) { cfg.reload_anim = ival; }
            else if (std::strcmp(key, "ReloadPulse") == 0) { cfg.reload_pulse = ival; }
            else if (std::strcmp(key, "HitMark") == 0) { cfg.hit_mark = ival; }
            else if (std::strcmp(key, "HitMarkAlpha") == 0) { cfg.hit_mark_alpha = ival; }
            else if (std::strcmp(key, "HitMarkR") == 0) { cfg.hit_mark_r = ival; }
            else if (std::strcmp(key, "HitMarkG") == 0) { cfg.hit_mark_g = ival; }
            else if (std::strcmp(key, "HitMarkB") == 0) { cfg.hit_mark_b = ival; }
            else if (std::strcmp(key, "HitMarkVehicle") == 0) { cfg.hit_mark_vehicle = ival; }
            else if (std::strcmp(key, "Debug") == 0) { cfg.debug = ival; seen_debug = 1; }
            else if (std::strcmp(key, "DebugOverlay") == 0) { cfg.debug_overlay = ival; seen_debug_overlay = 1; }
        } else if (std::sscanf(line, " %127[^= \t\r\n] = %f", key, &fval) == 2) {
            if (std::strcmp(key, "CrosshairSpread") == 0) { cfg.crosshair_spread = fval; }
            else if (std::strcmp(key, "CrosshairStandSpread") == 0) { cfg.crosshair_stand_spread = fval; }
            else if (std::strcmp(key, "CrosshairCrouchSpread") == 0) { cfg.crosshair_crouch_spread = fval; }
            else if (std::strcmp(key, "CrosshairStanceSpeed") == 0) { cfg.crosshair_stance_speed = fval; }
            else if (std::strcmp(key, "CrosshairSize") == 0) { cfg.crosshair_size = fval; }
            else if (std::strcmp(key, "CrosshairThickness") == 0) { cfg.crosshair_thickness = fval; }
            else if (std::strcmp(key, "CrosshairGap") == 0) { cfg.crosshair_gap = fval; }
            else if (std::strcmp(key, "CrosshairOffsetX") == 0) { cfg.crosshair_offset_x = fval; }
            else if (std::strcmp(key, "CrosshairOffsetY") == 0) { cfg.crosshair_offset_y = fval; }
            else if (std::strcmp(key, "CrosshairGameX") == 0) { cfg.crosshair_game_x = fval; }
            else if (std::strcmp(key, "CrosshairGameY") == 0) { cfg.crosshair_game_y = fval; }
            else if (std::strcmp(key, "ReloadLineDim") == 0) { cfg.reload_line_dim = fval; }
            else if (std::strcmp(key, "HitMarkSize") == 0) { cfg.hit_mark_size = fval; }
            else if (std::strcmp(key, "HitMarkKillScale") == 0) { cfg.hit_mark_kill_scale = fval; }
            else if (std::strcmp(key, "HitMarkTime") == 0) { cfg.hit_mark_time = fval; }
            else if (std::strcmp(key, "DebugScale") == 0) { cfg.debug_scale = fval; }
        }
    }
    std::fclose(fp);

    if (!seen_enabled || !seen_mode || !seen_style || !seen_show_heavy || !seen_debug || !seen_debug_overlay) {
        FILE* append_fp = std::fopen(path, "a");
        if (append_fp) {
            if (!seen_enabled) std::fprintf(append_fp, "Enabled=%d\n", cfg.enabled);
            if (!seen_mode) std::fprintf(append_fp, "CrosshairMode=%d\n", cfg.crosshair_mode);
            if (!seen_style) std::fprintf(append_fp, "CrosshairStyle=%d\n", cfg.crosshair_style);
            if (!seen_show_heavy) std::fprintf(append_fp, "ShowHeavy=%d\n", cfg.show_heavy);
            if (!seen_debug) std::fprintf(append_fp, "Debug=%d\n", cfg.debug);
            if (!seen_debug_overlay) std::fprintf(append_fp, "DebugOverlay=%d\n", cfg.debug_overlay);
            std::fclose(append_fp);
            added_missing_keys = true;
            LogInfo("%s dilengkapi key yang hilang", path);
        }
    }

    LogInfo("Konfigurasi dimuat dari %s", path);
    return true;
}

inline void InitializeMod(const BuildConfig& build, const char* config_path) {
    IniSettings cfg{};
    RuntimeState state{};
    bool created_new = false;
    bool added_missing = false;

    LoadOrCreateConfig(config_path, cfg, created_new, added_missing);

    if (cfg.enabled == 0) {
        LogInfo("Enabled=0 - mod tidak aktif");
        return;
    }

    // Hook registration is gated on verified RVAs in libGTASA.so.
    // Do not patch unverified addresses:
    if (build.rva_hud_draw_crosshairs == 0) {
        LogInfo("CHud::DrawCrossHairs tidak ditemukan (crosshair bawaan tidak bisa disembunyikan lewat jalur ini)");
    }
    if (build.rva_weapon_do_bullet_impact == 0) {
        LogInfo("CWeapon::DoBulletImpact tidak ditemukan - hit mark tidak aktif");
    }
    if (build.rva_weapon_effects_render == 0) {
        LogInfo("CWeaponEffects::Render tidak ditemukan (crosshair bawaan tidak bisa disembunyikan lewat jalur ini)");
    }
    if (build.rva_sprite2d_draw_any_rect == 0) {
        LogInfo("CSprite2d::DrawAnyRect tidak ditemukan - crosshair digambar tanpa penghalusan");
    }

    // Aim coordinate lookup status is gated until m_f3rdPersonCHairMult / game aim source is verified:
    if (!state.has_game_aim_pos) {
        LogInfo("posisi bidik game (m_f3rdPersonCHairMult) tidak ditemukan - pakai CrosshairGameX/Y atau tengah layar");
    } else {
        LogInfo("posisi bidik game ditemukan (sumber=%d): X=%.3f Y=%.3f",
                state.aim_source, state.game_aim_x, state.game_aim_y);
    }

    state.active = true;
    LogInfo("DynamicCrosshair v%s aktif (Mode=%d, HitMark=%d)",
            build.mod_version, cfg.crosshair_mode, cfg.hit_mark);

    if (cfg.debug) {
        LogInfo("DynamicCrosshair v%s aktif=%d slot=%d kameraMode=%d reload=%d %.2f",
                build.mod_version, state.active ? 1 : 0, state.slot,
                state.camera_mode, state.reload, state.spread_value);
    }
}

} // namespace dxh

extern "C" {

// Exported AML entry points seen in symbol table: __GetModInfo, OnModLoad
__attribute__((visibility("default")))
void __GetModInfo(const char** out_id, const char** out_name, const char** out_version) {
    if (out_id) *out_id = "net.gooddoni.dynamiccrosshair";
    if (out_name) *out_name = "DynamicCrosshair";
    if (out_version) *out_version = "1.4";
}

__attribute__((visibility("default")))
void OnModLoad() {
    dxh::BuildConfig build{};
    dxh::InitializeMod(build, "dynamiccrosshair.ini");
}

} // extern "C"
