#pragma once

#include "StarInputEvent.hpp"
#include "StarSet.hpp"
#include "StarList.hpp"
#include "StarMaybe.hpp"
#include "StarString.hpp"
#include "StarVector.hpp"

namespace Star {

// Extra 5 G-T0 — Hybrid-Deck shell (Sector Runtime, first-party).
// Builds on OSB baseline SDL gamepad + Extra 5 #148. Does NOT import fork code.
//
// Modes: Off | HybridDeck (ORDER Focus Q1 = B+B1).
// Persisted preference controllerInput defaults ON when unset; runtime s_mode
// starts Off until ClientApplication / Extras / /gamepad applies config.
// HybridDeck: R stick tilt = bolinha/world aim via screen-edge map (OT-351);
// mouse/trackpad reclaim when stick idle; camera pan only while R3 (cameraClick)
// held. Primary device lock for Deck dual-pad.
enum class GamepadExtraMode : uint8_t {
  Off = 0,
  HybridDeck = 1
};

// OT-332 tip A — console family detect/expose.
// OT-522 Glyphs/Steam: family drives Options Map face glyphs; Steam Input API still residual.
// Player-facing set: Xbox / PlayStation / genérico (Generic). Nintendo classify OK internal.
enum class GamepadConsoleFamily : uint8_t {
  Unknown = 0,
  Generic = 1,
  Xbox = 2,
  PlayStation = 3,
  Nintendo = 4
};

class GamepadExtra {
public:
  static GamepadExtraMode mode();
  static void setMode(GamepadExtraMode mode);

  // Preference: Off ↔ HybridDeck. Keeps /gamepad + controllerInput compatibility.
  static bool enabled();
  static void setEnabled(bool enabled);

  static bool deviceConnected();
  static size_t connectedDeviceCount();
  static void notifyDeviceAdded(ControllerId id);
  // OT-332: classify from SDL type hint (SDL_GamepadType as int) + name heuristic.
  static void notifyDeviceAdded(ControllerId id, int sdlGamepadType, String const& name);
  static void notifyDeviceRemoved(ControllerId id);
  static void clearConnectedDevices();

  // OT-332 tip A identity helpers (NoAssets-testable).
  static GamepadConsoleFamily classifyFromSdlType(int sdlGamepadType);
  static GamepadConsoleFamily classifyFromName(String const& name);
  static GamepadConsoleFamily classifyDevice(int sdlGamepadType, String const& name);
  static GamepadConsoleFamily deviceFamily(ControllerId id);
  static GamepadConsoleFamily primaryDeviceFamily();
  // Unknown → Generic for Options/UI copy; keep Unknown in deviceFamily API.
  static GamepadConsoleFamily playerFacingFamily(GamepadConsoleFamily family);
  static char const* familyLabel(GamepadConsoleFamily family);

  // OT-522: Steam Deck / Steam Virtual Gamepad name heuristic (SDL path).
  static bool looksLikeSteamDeckName(String const& name);
  static bool primaryLooksLikeSteamDeck();
  static String deviceName(ControllerId id);
  static String primaryDeviceName();
  // ISteamInput first-party path: not wired — residual false until ORDER.
  static bool steamInputApiActive();

  // mode≠Off and (≥1 pad connected OR agent stick-inject latch).
  static bool active();
  // Extra5 MCP: allow HybridDeck stick path without physical pad while inject armed.
  static void setAgentStickInjectLatch(bool armed);
  static bool agentStickInjectLatch();

  // HybridDeck (and future stick-aim modes): R stick drives aim.
  static bool usesStickAim();
  // OT-351: HybridDeck drives the UI/bolinha cursor via screen-edge mapping while
  // stick is outside deadzone. Mouse/trackpad reclaim on move when stick idle.
  // OT-405: also true while RightStickRole::Cursor (Select+R3 latch).
  static bool usesStickForUiCursor();

  // OT-383: aim resource toggle Mouse ↔ Bolinha/Joystick (same aim pipeline).
  // Default Bolinha preserves OT-351 Hybrid stick path; Focus: Mouse útil ¬menu via toggle.
  // Toggle input = L-stick and/or D-pad bind (¬trackpad). Config: controllerAimControlMode.
  enum class AimControlMode : uint8_t {
    Mouse = 0,
    Bolinha = 1
  };
  static AimControlMode aimControlMode();
  static void setAimControlMode(AimControlMode mode);
  static void toggleAimControlMode();
  static char const* aimControlModeLabel(AimControlMode mode);
  // HybridDeck ∧ Bolinha — ClientApplication gates screen-edge stick aim on this.
  static bool stickBolinhaAimActive();

  // OT-405: Select+R3 switches right-stick role (session latch · ¬persist).
  // AimCamera = tip @1f82f21b aim/pan · Cursor = R stick moves soft/OS pointer (#262 path).
  enum class RightStickRole : uint8_t {
    AimCamera = 0,
    Cursor = 1
  };
  static RightStickRole rightStickRole();
  static void setRightStickRole(RightStickRole role);
  static void toggleRightStickRole();
  static char const* rightStickRoleLabel(RightStickRole role);
  static bool rightStickCursorActive(); // HybridDeck ∧ role Cursor
  // px/s at full stick deflection while Cursor role (relative mouse).
  static float rightStickCursorSpeed();

  // Primary device lock (Steam Deck Neptune + Steam Virtual Gamepad).
  static Maybe<ControllerId> primaryDevice();
  // Significant axis activity from `id`: acquire/refresh primary; return whether
  // this device may update stick/trigger state.
  static bool acceptAxisFrom(ControllerId id, float axisMagnitude);
  // Advance idle counter once per frame; release primary after idle timeout.
  static void tickPrimaryIdle();
  static unsigned primaryIdleFrames(); // controllerPrimaryIdleFrames, default 120

  static float deadzone();          // controllerDeadzone, default 0.20
  static float aimRange();          // controllerAimRange, default 12.0 world u (G-T1)
  static float aimSensitivity();    // controllerAimSensitivity, default 1.0 (power curve)
  static float aimAccel();          // controllerAimAccel, default 0.0 (OFF)
  static unsigned aimRetainFrames(); // controllerAimRetainFrames, default 0
  static float verticalThreshold(); // controllerVerticalMoveThreshold, default 0.55
  static float triggerThreshold();  // controllerTriggerThreshold, default 0.50
  static float primaryAcquireThreshold(); // significant axis to lock primary

  // B497: L-stick Y (SDL Y+ down) → jump / crouch intents at verticalThreshold.
  static bool leftStickJumpHeld(Vec2F leftStick, float vertThresh);
  static bool leftStickCrouchHeld(Vec2F leftStick, float vertThresh);

  static Vec2F applyDeadzone(Vec2F stick, float deadzoneRadius);
  // Remap deadzoned magnitude 0..1 with sensitivity (1 = linear).
  static float applyAimSensitivity(float magnitude01, float sensitivity);

  // Camera pan direction (Y inverted). Callers gate with R3 held (B1).
  static Maybe<Vec2F> cameraPanDirection(Vec2F rightStick, float deadzoneRadius);
  // Multiplier on B1 stick pan offset (DualSense R3 click reduces stick travel).
  static float cameraPanFactor(); // controllerCameraPanFactor, default 2.5
  // Power-curve sensitivity for stick pan magnitude (1 = linear; >1 saturates mid-tilt earlier).
  // OT-377 Fix B — default 2.0 so R3+mid-stick feels closer to Ctrl+mouse ~100 px.
  static float cameraPanSensitivity(); // controllerCameraPanSensitivity, default 2.0

  // Pure aim offset = direction * range (no sens/accel/retain). Tests / camera.
  static Maybe<Vec2F> aimOffset(Vec2F rightStick, float deadzoneRadius, float range);

  // G-T1 HybridDeck placement aim: deadzone → sens → accel → range → retain.
  // B1: still runs while R3 held (Ctrl-mirror — aim continues during cam).
  // Kept for tests / optional short-leash; Hybrid play path uses screenEdgeAimScreenPos (OT-351).
  static Maybe<Vec2F> hybridAimOffset(Vec2F rightStick, float dt);
  static void resetAimAssistState();

  // OT-351 bolinha: absolute stick → screen position.
  // Full tilt = viewport edge along the stick ray (≠ Terraria fixed-radius disc).
  // Stick SDL Y+ down; returned screen Y+ up (WorldCamera / mouse convention).
  static Maybe<Vec2F> screenEdgeAimScreenPos(Vec2F rightStick, Vec2U screenSize);
  static Maybe<Vec2F> screenEdgeAimScreenPos(Vec2F rightStick, Vec2U screenSize, float deadzoneRadius);

  // OT-406: invisible edge-ball extremity helper + latch for R3 cam ref / OSD.
  // B496 R3 pan prefers screenEdgeAimScreenPos (bolinha) with Ctrl-style distance
  // magnitude; latch holds last bolinha screen pos while stick returns to DZ.
  static Maybe<Vec2F> cameraEdgeBallScreenPos(Vec2F rightStick, Vec2U screenSize);
  static Maybe<Vec2F> cameraEdgeBallScreenPos(Vec2F rightStick, Vec2U screenSize, float deadzoneRadius);
  static void setCameraEdgeBallScreenPos(Maybe<Vec2F> screenPos);
  static Maybe<Vec2F> cameraEdgeBallScreenPosLatch();
  // Legacy H-HIDE∧Bolinha gate (tests/OSD). Play R3 cam uses stickBolinhaAimActive.
  static bool cameraTracksEdgeBall();

  // G-T2 optional tile snap (default OFF). Quantize world aim to floor tile.
  static bool aimGridSnap(); // controllerAimGridSnap
  static Vec2F snapAimToTile(Vec2F worldAim);
  // Passthrough when snap OFF; floor tile when ON.
  static Vec2F maybeSnapAim(Vec2F worldAim);

  // G-T4 Smart-ish aim modes (defaults OFF). No R3/L3 bind — config + /gamepadsmart.
  // Not Terraria Smart Cursor. UX C: PreferSolid bool wins over Assist → PlaceSurface.
  enum class AimSmartMode : uint8_t {
    Off = 0,
    PlaceSurface = 1,
    PreferSolid = 2
  };

  static bool aimSmartAssist(); // controllerAimSmartAssist (PlaceSurface when PreferSolid false)
  static void setAimSmartAssist(bool enabled);
  static bool aimSmartPreferSolid(); // controllerAimSmartPreferSolid
  static void setAimSmartPreferSolid(bool enabled);
  static AimSmartMode aimSmartMode();
  static unsigned aimSmartMaxSteps(); // controllerAimSmartMaxSteps, default 12
  static List<Vec2I> tilesAlongAim(Vec2I fromTile, Vec2I toTile, unsigned maxSteps);
  static Maybe<Vec2I> firstSurfaceEmptyOnPath(List<Vec2I> const& path, HashSet<Vec2I> const& occupiedForeground);
  static Maybe<Vec2I> firstOccupiedOnPath(List<Vec2I> const& path, HashSet<Vec2I> const& occupiedForeground);
  // Mode Off / no match → passthrough. PlaceSurface → surface empty. PreferSolid + useHeld → first occupied.
  static Vec2F maybeSmartAim(Vec2F playerPos, Vec2F worldAim, HashSet<Vec2I> const& occupiedForeground, bool useHeld = false);

  // G-T6 Aim Mode / MoveStick Aim (defaults OFF — status quo AimOnly).
  // aimUseWhileAiming: R stick outside DZ also drives primary fire (mira+use).
  // moveStickAim: when R idle, L stick pushes world aim via pure aimOffset (not hybrid retain).
  static bool aimUseWhileAiming(); // controllerAimUseWhileAiming
  static bool moveStickAim();      // controllerMoveStickAim

  // G-T7 essential helpers (defaults conservative).
  // autoSelectBeam: temporarily select BeamAxe while stick-aiming occupied FG.
  // nextEssentialIndex: cycle 0..3 among bits set in hasMask (bit0=BeamAxe …).
  static bool autoSelectBeam(); // controllerAutoSelectBeam, default false
  static Maybe<unsigned> nextEssentialIndex(Maybe<unsigned> current, unsigned hasMask);

  // H-SWAP — LB+RB (hotbarPrev∧hotbarNext) chord ≡ KBM InterfaceChangeBarGroup / X.
  // Pure helpers for ClientApplication + unit tests (tipQC L85–L92 edge guide).
  static bool hotbarChordHeld(bool prevHeld, bool nextHeld);
  // Held OR same-pump pulse (ViGEm can Down+Up both shoulders before update samples held).
  static bool hotbarChordActive(bool prevHeld, bool nextHeld, bool pulseArmed);
  static unsigned hotbarChordExitGraceFrames(); // 1 PC default
  // Solo Prev/Next suppressed while chord held, exit grace, or peer-held after chord.
  static bool hotbarSoloSuppressed(
      bool chordNow, unsigned exitGrace, bool wasChordRecently, bool prevHeld, bool nextHeld);
  // H-SWAP single-fire: rising edge when !latched; lock until BOTH shoulders released
  // (¬level spam · ¬re-arm while peer still held).
  static bool hotbarSwapPulse(bool chordActive, bool latched);
  static bool hotbarSwapBothReleased(bool prevHeld, bool nextHeld);

  // L1 + R2 (shoulderPrev ∧ right-trigger) — one cycle pulse while both held;
  // latch until either released (¬repeat). Rising edge when !latched.
  static bool hotbarL1R2Held(bool l1Held, bool r2Held);
  static bool hotbarL1R2Pulse(bool chordHeld, bool latched);

  // H-HIDE — R-stick aim hides OS/UI cursor until mouse move (0940: R idle ¬auto-show).
  static void setAimCursorHidden(bool hidden);
  static bool aimCursorHidden();

  // OT-400 — soft pointer overlay while hardwareCursor ON + recent mouse/trackpad use.
  // Idle frames then hide soft; does not flip Settings hardwareCursor.
  static constexpr unsigned SoftPointerIdleFrames = 45; // ~0.75s @60Hz
  static void noteSoftPointerActivity();
  static void clearSoftPointerActivity();
  static void tickSoftPointer();
  // hardwareCursorOn from Settings; false → never soft (existing drawable fallback owns OFF).
  static bool softPointerActive(bool hardwareCursorOn);

  static Maybe<size_t> pickNeighborButton(List<Vec2F> const& centers, size_t current, Vec2F direction);
};

}
