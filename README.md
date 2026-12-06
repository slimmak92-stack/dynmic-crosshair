# DynamicCrosshair - PC (GTA SA 1.0 US)

x86 ASI plugin port of the Android DynamicCrosshair mod. Install: put `DynamicCrosshair.asi` in the GTA SA folder (ASI loader required). `DynamicCrosshair.ini` is generated beside it on first launch.

- Draws the crosshair by hooking `IDirect3DDevice9::EndScene` (chains with SA-MP's hooks).
- Only gta_sa.exe 1.0 US is supported (checked at startup).
- Implemented: styles 0-3, colour/size/thickness/gap/offset, stand/crouch/move spread, reload dim+pulse, per-weapon-slot toggles, Mode 1 (centre) / Mode 0 (game aim point).
- HitMark is polling-based (ped/vehicle pool health drops attributed to the player; kills turn red). Not ported: debug overlay. Style meanings 0-3 are my own design.
- CrosshairHideHud=1 stubs CHud::DrawCrossHairs (off by default; may also remove the native sniper scope).
- Addresses are from the documented 1.0 US layout and untested at runtime; set Debug=1 and watch with DebugView.

Build: push to GitHub, run the `Build PC` workflow. Original Android sources are in `android/`.
