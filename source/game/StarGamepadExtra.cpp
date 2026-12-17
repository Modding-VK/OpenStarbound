#include "StarGamepadExtra.hpp"

#include "StarConfiguration.hpp"
#include "StarMap.hpp"
#include "StarMathCommon.hpp"
#include "StarRoot.hpp"

// CI re-arm: keep Extra5 tips under source/** path filters for Win+Tracy gates.

namespace Star {

namespace {
GamepadExtraMode s_mode = GamepadExtraMode::Off;
HashSet<ControllerId> s_connected;
HashMap<ControllerId, GamepadConsoleFamily> s_deviceFamily;
HashMap<ControllerId, String> s_deviceName;
Maybe<ControllerId> s_primary;
unsigned s_framesSincePrimaryInput = 0;
bool s_agentStickInjectLatch = false;
// OT-383 default Bolinha = OT-351 regress; Mouse via D-pad/L bind or MCP.
GamepadExtra::AimControlMode s_aimControlMode = GamepadExtra::AimControlMode::Bolinha;
GamepadExtra::RightStickRole s_rightStickRole = GamepadExtra::RightStickRole::AimCamera;

// Mirror SDL3 SDL_GamepadType values used by StarMainApplication_sdl.
enum : int {
  SdlGamepadTypeUnknown = 0,
  SdlGamepadTypeStandard = 1,
  SdlGamepadTypeXbox360 = 2,
  SdlGamepadTypeXboxOne = 3,
  SdlGamepadTypePs3 = 4,
  SdlGamepadTypePs4 = 5,
  SdlGamepadTypePs5 = 6,
  SdlGamepadTypeSwitchPro = 7,
  SdlGamepadTypeJoyConLeft = 8,
  SdlGamepadTypeJoyConRight = 9,
  SdlGamepadTypeJoyConPair = 10
};

void clearDeviceFamily(ControllerId id) {
  s_deviceFamily.remove(id);
  s_deviceName.remove(id);
}

void clearAllDeviceFamilies() {
  s_deviceFamily.clear();
  s_deviceName.clear();
}

float configFloat(char const* key, float fallback) {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get(key))
        return v.toFloat();
    }
  }
  return fallback;
}

unsigned configUnsigned(char const* key, unsigned fallback) {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get(key))
        // MSVC/clang-cl: toInt() is int64_t; plain max(1, …) is int vs int64_t.
        return (unsigned)max<int64_t>(1, v.toInt());
    }
  }
  return fallback;
}

unsigned configUnsignedAllowZero(char const* key, unsigned fallback) {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get(key))
        return (unsigned)max<int64_t>(0, v.toInt());
    }
  }
  return fallback;
}

bool configBool(char const* key, bool fallback) {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get(key))
        return v.toBool();
    }
  }
  return fallback;
}

// G-T1 aim assist state (HybridDeck placement).
float s_aimHoldSeconds = 0.0f;
Maybe<Vec2F> s_retainedAimOffset;
unsigned s_retainFramesLeft = 0;

// H-HIDE: stick aim yields OS/UI cursor until mouseΔ (ClientApplication + renderCursor).
bool s_aimCursorHidden = false;
// OT-400: remaining frames to keep soft pointer while hardwareCursor ON.
unsigned s_softPointerFrames = 0;
// OT-406: last invisible camera edge-ball screen pos (session latch · ¬draw).
Maybe<Vec2F> s_cameraEdgeBallScreenPos;

void persistEnabledFlag() {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("controllerInput", s_mode != GamepadExtraMode::Off);
  }
}
}

GamepadExtraMode GamepadExtra::mode() {
  return s_mode;
}

void GamepadExtra::setMode(GamepadExtraMode mode) {
  s_mode = mode;
  persistEnabledFlag();
  if (s_mode == GamepadExtraMode::Off) {
    s_primary = {};
    s_framesSincePrimaryInput = 0;
    clearAllDeviceFamilies();
    resetAimAssistState();
    s_aimCursorHidden = false;
    s_softPointerFrames = 0;
    s_rightStickRole = RightStickRole::AimCamera;
    s_cameraEdgeBallScreenPos = {};
  }
}

bool GamepadExtra::enabled() {
  return s_mode != GamepadExtraMode::Off;
}

void GamepadExtra::setEnabled(bool enabled) {
  setMode(enabled ? GamepadExtraMode::HybridDeck : GamepadExtraMode::Off);
}

bool GamepadExtra::deviceConnected() {
  return !s_connected.empty();
}

size_t GamepadExtra::connectedDeviceCount() {
  return s_connected.size();
}

void GamepadExtra::notifyDeviceAdded(ControllerId id) {
  s_connected.add(id);
  s_deviceFamily.set(id, GamepadConsoleFamily::Unknown);
  s_deviceName.set(id, String());
}

void GamepadExtra::notifyDeviceAdded(ControllerId id, int sdlGamepadType, String const& name) {
  s_connected.add(id);
  s_deviceFamily.set(id, classifyDevice(sdlGamepadType, name));
  s_deviceName.set(id, name);
}

void GamepadExtra::notifyDeviceRemoved(ControllerId id) {
  s_connected.remove(id);
  clearDeviceFamily(id);
  if (s_primary && *s_primary == id) {
    s_primary = {};
    s_framesSincePrimaryInput = 0;
  }
  if (s_connected.empty()) {
    resetAimAssistState();
    s_aimCursorHidden = false;
    s_softPointerFrames = 0;
    s_rightStickRole = RightStickRole::AimCamera;
    s_cameraEdgeBallScreenPos = {};
  }
}

void GamepadExtra::clearConnectedDevices() {
  s_connected.clear();
  clearAllDeviceFamilies();
  s_primary = {};
  s_framesSincePrimaryInput = 0;
  resetAimAssistState();
  s_aimCursorHidden = false;
  s_softPointerFrames = 0;
  s_rightStickRole = RightStickRole::AimCamera;
  s_cameraEdgeBallScreenPos = {};
}

GamepadConsoleFamily GamepadExtra::classifyFromSdlType(int sdlGamepadType) {
  switch (sdlGamepadType) {
    case SdlGamepadTypeXbox360:
    case SdlGamepadTypeXboxOne:
      return GamepadConsoleFamily::Xbox;
    case SdlGamepadTypePs3:
    case SdlGamepadTypePs4:
    case SdlGamepadTypePs5:
      return GamepadConsoleFamily::PlayStation;
    case SdlGamepadTypeSwitchPro:
    case SdlGamepadTypeJoyConLeft:
    case SdlGamepadTypeJoyConRight:
    case SdlGamepadTypeJoyConPair:
      return GamepadConsoleFamily::Nintendo;
    case SdlGamepadTypeStandard:
      return GamepadConsoleFamily::Generic;
    case SdlGamepadTypeUnknown:
    default:
      return GamepadConsoleFamily::Unknown;
  }
}

GamepadConsoleFamily GamepadExtra::classifyFromName(String const& name) {
  if (name.empty())
    return GamepadConsoleFamily::Generic;

  auto ci = String::CaseInsensitive;
  if (name.contains("playstation", ci) || name.contains("dualsense", ci)
      || name.contains("dualshock", ci) || name.contains("ds4", ci)
      || name.contains("ds5", ci))
    return GamepadConsoleFamily::PlayStation;

  if (name.contains("xbox", ci) || name.contains("xinput", ci)
      || (name.contains("360", ci) && name.contains("controller", ci)))
    return GamepadConsoleFamily::Xbox;

  if (name.contains("switch", ci) || name.contains("joy-con", ci)
      || name.contains("joycon", ci))
    return GamepadConsoleFamily::Nintendo;

  // Steam Deck / Neptune / Steam Virtual Gamepad → Generic family + Deck glyph sheet.
  if (looksLikeSteamDeckName(name))
    return GamepadConsoleFamily::Generic;

  return GamepadConsoleFamily::Generic;
}

bool GamepadExtra::looksLikeSteamDeckName(String const& name) {
  if (name.empty())
    return false;
  auto ci = String::CaseInsensitive;
  return name.contains("steam deck", ci) || name.contains("steamdeck", ci)
      || name.contains("neptune", ci) || name.contains("steam virtual gamepad", ci)
      || (name.contains("steam", ci) && name.contains("controller", ci));
}

bool GamepadExtra::primaryLooksLikeSteamDeck() {
  if (!s_primary)
    return false;
  return looksLikeSteamDeckName(deviceName(*s_primary));
}

String GamepadExtra::deviceName(ControllerId id) {
  if (auto* name = s_deviceName.ptr(id))
    return *name;
  return {};
}

String GamepadExtra::primaryDeviceName() {
  if (s_primary)
    return deviceName(*s_primary);
  return {};
}

bool GamepadExtra::steamInputApiActive() {
  // Residual: first-party Hybrid uses SDL + trackpad soft pointer; ¬ISteamInput.
  return false;
}

GamepadConsoleFamily GamepadExtra::classifyDevice(int sdlGamepadType, String const& name) {
  auto fromType = classifyFromSdlType(sdlGamepadType);
  if (fromType != GamepadConsoleFamily::Unknown)
    return fromType;
  return classifyFromName(name);
}

GamepadConsoleFamily GamepadExtra::deviceFamily(ControllerId id) {
  if (auto* family = s_deviceFamily.ptr(id))
    return *family;
  return GamepadConsoleFamily::Unknown;
}

GamepadConsoleFamily GamepadExtra::primaryDeviceFamily() {
  if (s_primary)
    return deviceFamily(*s_primary);
  return GamepadConsoleFamily::Unknown;
}

GamepadConsoleFamily GamepadExtra::playerFacingFamily(GamepadConsoleFamily family) {
  if (family == GamepadConsoleFamily::Unknown)
    return GamepadConsoleFamily::Generic;
  return family;
}

char const* GamepadExtra::familyLabel(GamepadConsoleFamily family) {
  switch (family) {
    case GamepadConsoleFamily::Xbox:
      return "Xbox";
    case GamepadConsoleFamily::PlayStation:
      return "PlayStation";
    case GamepadConsoleFamily::Nintendo:
      return "Nintendo";
    case GamepadConsoleFamily::Generic:
      return "Generic";
    case GamepadConsoleFamily::Unknown:
    default:
      return "Unknown";
  }
}

void GamepadExtra::setAgentStickInjectLatch(bool armed) {
  s_agentStickInjectLatch = armed;
}

bool GamepadExtra::agentStickInjectLatch() {
  return s_agentStickInjectLatch;
}

bool GamepadExtra::active() {
  return s_mode != GamepadExtraMode::Off && (!s_connected.empty() || s_agentStickInjectLatch);
}

bool GamepadExtra::usesStickAim() {
  return s_mode == GamepadExtraMode::HybridDeck;
}

bool GamepadExtra::usesStickForUiCursor() {
  // OT-351: HybridDeck drives bolinha/UI cursor via screen-edge stick mapping.
  // OT-383: only while Bolinha mode (Mouse mode leaves cursor to KBM/trackpad-as-mouse).
  // OT-405: Cursor role also owns the UI pointer via relative R-stick mouse.
  return stickBolinhaAimActive() || rightStickCursorActive();
}

char const* GamepadExtra::aimControlModeLabel(AimControlMode mode) {
  switch (mode) {
    case AimControlMode::Mouse:
      return "Mouse";
    case AimControlMode::Bolinha:
      return "Bolinha";
  }
  return "Bolinha";
}

GamepadExtra::AimControlMode GamepadExtra::aimControlMode() {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration()) {
      if (auto v = configuration->get("controllerAimControlMode")) {
        String s = v.toString().toLower();
        if (s == "mouse" || s == "kbm" || s == "cursor")
          return AimControlMode::Mouse;
        if (s == "bolinha" || s == "joystick" || s == "stick" || s == "pad")
          return AimControlMode::Bolinha;
      }
    }
  }
  return s_aimControlMode;
}

void GamepadExtra::setAimControlMode(AimControlMode mode) {
  s_aimControlMode = mode;
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("controllerAimControlMode", String(aimControlModeLabel(mode)));
  }
  if (mode != AimControlMode::Bolinha)
    setAimCursorHidden(false);
}

void GamepadExtra::toggleAimControlMode() {
  setAimControlMode(aimControlMode() == AimControlMode::Bolinha ? AimControlMode::Mouse : AimControlMode::Bolinha);
}

bool GamepadExtra::stickBolinhaAimActive() {
  return s_mode == GamepadExtraMode::HybridDeck && aimControlMode() == AimControlMode::Bolinha
      && !rightStickCursorActive();
}

char const* GamepadExtra::rightStickRoleLabel(RightStickRole role) {
  switch (role) {
    case RightStickRole::AimCamera:
      return "AimCamera";
    case RightStickRole::Cursor:
      return "Cursor";
  }
  return "AimCamera";
}

GamepadExtra::RightStickRole GamepadExtra::rightStickRole() {
  return s_rightStickRole;
}

void GamepadExtra::setRightStickRole(RightStickRole role) {
  s_rightStickRole = role;
  if (role == RightStickRole::Cursor)
    setAimCursorHidden(false);
}

void GamepadExtra::toggleRightStickRole() {
  setRightStickRole(s_rightStickRole == RightStickRole::AimCamera ? RightStickRole::Cursor
                                                                  : RightStickRole::AimCamera);
}

bool GamepadExtra::rightStickCursorActive() {
  return s_mode == GamepadExtraMode::HybridDeck && s_rightStickRole == RightStickRole::Cursor;
}

float GamepadExtra::rightStickCursorSpeed() {
  // px/s at full deflection — relative mouse feel for menus + soft pointer.
  return 520.f;
}

Maybe<ControllerId> GamepadExtra::primaryDevice() {
  return s_primary;
}

float GamepadExtra::primaryAcquireThreshold() {
  // Slightly below default deadzone so soft tilts can still lock primary.
  return clamp(configFloat("controllerPrimaryAcquireThreshold", 0.15f), 0.05f, 0.95f);
}

unsigned GamepadExtra::primaryIdleFrames() {
  return configUnsigned("controllerPrimaryIdleFrames", 120u);
}

bool GamepadExtra::acceptAxisFrom(ControllerId id, float axisMagnitude) {
  if (!s_connected.contains(id))
    return false;

  float mag = fabs(axisMagnitude);
  bool significant = mag >= primaryAcquireThreshold();

  if (!s_primary) {
    if (!significant)
      return false;
    s_primary = id;
    s_framesSincePrimaryInput = 0;
    return true;
  }

  if (*s_primary != id)
    return false;

  if (significant)
    s_framesSincePrimaryInput = 0;
  return true;
}

void GamepadExtra::tickPrimaryIdle() {
  if (!s_primary)
    return;
  ++s_framesSincePrimaryInput;
  if (s_framesSincePrimaryInput >= primaryIdleFrames()) {
    s_primary = {};
    s_framesSincePrimaryInput = 0;
  }
}

float GamepadExtra::deadzone() {
  return clamp(configFloat("controllerDeadzone", 0.20f), 0.0f, 0.95f);
}

float GamepadExtra::aimRange() {
  return max(0.5f, configFloat("controllerAimRange", 12.0f));
}

float GamepadExtra::aimSensitivity() {
  return clamp(configFloat("controllerAimSensitivity", 1.0f), 0.25f, 4.0f);
}

float GamepadExtra::aimAccel() {
  return max(0.0f, configFloat("controllerAimAccel", 0.0f));
}

unsigned GamepadExtra::aimRetainFrames() {
  return configUnsignedAllowZero("controllerAimRetainFrames", 0u);
}

float GamepadExtra::verticalThreshold() {
  return clamp(configFloat("controllerVerticalMoveThreshold", 0.55f), 0.05f, 1.0f);
}

float GamepadExtra::triggerThreshold() {
  return clamp(configFloat("controllerTriggerThreshold", 0.50f), 0.05f, 1.0f);
}

bool GamepadExtra::leftStickJumpHeld(Vec2F leftStick, float vertThresh) {
  // SDL gamepad Y+ is down — stick up is negative Y.
  return leftStick[1] <= -vertThresh;
}

bool GamepadExtra::leftStickCrouchHeld(Vec2F leftStick, float vertThresh) {
  return leftStick[1] >= vertThresh;
}

Vec2F GamepadExtra::applyDeadzone(Vec2F stick, float deadzoneRadius) {
  float mag = stick.magnitude();
  if (mag <= deadzoneRadius || mag <= 0.0f)
    return Vec2F();
  float scale = (mag - deadzoneRadius) / (1.0f - deadzoneRadius);
  return stick * (scale / mag);
}

Maybe<Vec2F> GamepadExtra::cameraPanDirection(Vec2F rightStick, float deadzoneRadius) {
  Vec2F filtered = applyDeadzone(rightStick, deadzoneRadius);
  if (filtered == Vec2F())
    return {};
  // Invert Y: SDL gamepad axis Y+ is down; camera/world Y+ is up.
  return Vec2F(filtered[0], -filtered[1]);
}

float GamepadExtra::cameraPanFactor() {
  // >1 compensates DualSense R3-click reducing usable right-stick travel.
  return clamp(configFloat("controllerCameraPanFactor", 2.5f), 0.5f, 8.0f);
}

float GamepadExtra::cameraPanSensitivity() {
  // OT-377 Fix B: mid-tilt pan closer to mouse CameraShift saturation (~100 px).
  return clamp(configFloat("controllerCameraPanSensitivity", 2.0f), 0.25f, 8.0f);
}

Maybe<Vec2F> GamepadExtra::aimOffset(Vec2F rightStick, float deadzoneRadius, float range) {
  if (auto dir = cameraPanDirection(rightStick, deadzoneRadius))
    return *dir * range;
  return {};
}

float GamepadExtra::applyAimSensitivity(float magnitude01, float sensitivity) {
  float mag = clamp(magnitude01, 0.0f, 1.0f);
  if (mag <= 0.0f)
    return 0.0f;
  // sensitivity 1 = linear; >1 reaches farther at mid-stick; <1 compresses.
  float exp = 1.0f / max(0.25f, sensitivity);
  return pow(mag, exp);
}

void GamepadExtra::resetAimAssistState() {
  s_aimHoldSeconds = 0.0f;
  s_retainedAimOffset = {};
  s_retainFramesLeft = 0;
}

Maybe<Vec2F> GamepadExtra::hybridAimOffset(Vec2F rightStick, float dt) {
  float dz = deadzone();
  float range = aimRange();
  Vec2F filtered = applyDeadzone(rightStick, dz);
  if (filtered == Vec2F()) {
    if (s_retainFramesLeft > 0 && s_retainedAimOffset) {
      --s_retainFramesLeft;
      s_aimHoldSeconds = 0.0f;
      return s_retainedAimOffset;
    }
    resetAimAssistState();
    return {};
  }

  float mag = filtered.magnitude();
  Vec2F dir = filtered / mag;
  // SDL Y+ down → world Y up
  dir = Vec2F(dir[0], -dir[1]);

  float magSens = applyAimSensitivity(mag, aimSensitivity());
  float accel = aimAccel();
  s_aimHoldSeconds += max(0.0f, dt);
  float magAcc = magSens;
  if (accel > 0.0f)
    magAcc = min(1.0f, magSens * (1.0f + accel * s_aimHoldSeconds));

  Vec2F offset = dir * (range * magAcc);
  s_retainedAimOffset = offset;
  s_retainFramesLeft = aimRetainFrames();
  return offset;
}

Maybe<Vec2F> GamepadExtra::screenEdgeAimScreenPos(Vec2F rightStick, Vec2U screenSize) {
  return screenEdgeAimScreenPos(rightStick, screenSize, deadzone());
}

Maybe<Vec2F> GamepadExtra::screenEdgeAimScreenPos(Vec2F rightStick, Vec2U screenSize, float deadzoneRadius) {
  if (screenSize[0] < 2 || screenSize[1] < 2)
    return {};

  Vec2F filtered = applyDeadzone(rightStick, deadzoneRadius);
  float mag = filtered.magnitude();
  if (mag <= 0.0f)
    return {};

  // Optional mid-stick curve (controllerAimSensitivity); full tilt still reaches edge.
  float magSens = applyAimSensitivity(mag, aimSensitivity());
  magSens = clamp(magSens, 0.0f, 1.0f);
  if (magSens <= 0.0f)
    return {};

  // SDL Y+ down → screen Y+ up (matches WorldCamera / mouse).
  Vec2F dir = Vec2F(filtered[0] / mag, -filtered[1] / mag);
  Vec2F half = Vec2F(screenSize) * 0.5f;

  // Distance from screen center to rectangle edge along `dir`.
  Maybe<float> tEdge;
  if (fabs(dir[0]) > 1e-6f)
    tEdge = half[0] / fabs(dir[0]);
  if (fabs(dir[1]) > 1e-6f) {
    float ty = half[1] / fabs(dir[1]);
    tEdge = tEdge ? min(*tEdge, ty) : ty;
  }
  if (!tEdge || *tEdge <= 0.0f)
    return {};

  Vec2F screenPos = half + dir * (magSens * *tEdge);
  screenPos = screenPos.piecewiseClamp(Vec2F(), Vec2F(screenSize) - Vec2F(1, 1));
  return screenPos;
}

Maybe<Vec2F> GamepadExtra::cameraEdgeBallScreenPos(Vec2F rightStick, Vec2U screenSize) {
  return cameraEdgeBallScreenPos(rightStick, screenSize, deadzone());
}

Maybe<Vec2F> GamepadExtra::cameraEdgeBallScreenPos(Vec2F rightStick, Vec2U screenSize, float deadzoneRadius) {
  // Always pin to the rectangle extremity along the stick ray (magSens = 1).
  if (screenSize[0] < 2 || screenSize[1] < 2)
    return {};

  Vec2F filtered = applyDeadzone(rightStick, deadzoneRadius);
  float mag = filtered.magnitude();
  if (mag <= 0.0f)
    return {};

  Vec2F dir = Vec2F(filtered[0] / mag, -filtered[1] / mag);
  Vec2F half = Vec2F(screenSize) * 0.5f;

  Maybe<float> tEdge;
  if (fabs(dir[0]) > 1e-6f)
    tEdge = half[0] / fabs(dir[0]);
  if (fabs(dir[1]) > 1e-6f) {
    float ty = half[1] / fabs(dir[1]);
    tEdge = tEdge ? min(*tEdge, ty) : ty;
  }
  if (!tEdge || *tEdge <= 0.0f)
    return {};

  Vec2F screenPos = half + dir * (*tEdge);
  screenPos = screenPos.piecewiseClamp(Vec2F(), Vec2F(screenSize) - Vec2F(1, 1));
  return screenPos;
}

void GamepadExtra::setCameraEdgeBallScreenPos(Maybe<Vec2F> screenPos) {
  s_cameraEdgeBallScreenPos = screenPos;
}

Maybe<Vec2F> GamepadExtra::cameraEdgeBallScreenPosLatch() {
  return s_cameraEdgeBallScreenPos;
}

bool GamepadExtra::cameraTracksEdgeBall() {
  return aimCursorHidden() && stickBolinhaAimActive();
}

bool GamepadExtra::aimGridSnap() {
  return configBool("controllerAimGridSnap", false);
}

Vec2F GamepadExtra::snapAimToTile(Vec2F worldAim) {
  // Floor = tile under aim point (OSB-ish). Not tile-center.
  return Vec2F(floor(worldAim[0]), floor(worldAim[1]));
}

Vec2F GamepadExtra::maybeSnapAim(Vec2F worldAim) {
  if (!aimGridSnap())
    return worldAim;
  return snapAimToTile(worldAim);
}

namespace {
bool s_aimSmartAssist = false;
bool s_aimSmartPreferSolid = false;
bool s_aimSmartPrefsLoaded = false;

void ensureAimSmartPrefsLoaded() {
  if (s_aimSmartPrefsLoaded)
    return;
  s_aimSmartAssist = configBool("controllerAimSmartAssist", false);
  s_aimSmartPreferSolid = configBool("controllerAimSmartPreferSolid", false);
  s_aimSmartPrefsLoaded = true;
}

void persistAimSmartAssist() {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("controllerAimSmartAssist", s_aimSmartAssist);
  }
}

void persistAimSmartPreferSolid() {
  if (auto root = Root::singletonPtr()) {
    if (auto configuration = root->configuration())
      configuration->set("controllerAimSmartPreferSolid", s_aimSmartPreferSolid);
  }
}
}

bool GamepadExtra::aimSmartAssist() {
  ensureAimSmartPrefsLoaded();
  return s_aimSmartAssist;
}

void GamepadExtra::setAimSmartAssist(bool enabled) {
  ensureAimSmartPrefsLoaded();
  s_aimSmartAssist = enabled;
  persistAimSmartAssist();
}

bool GamepadExtra::aimSmartPreferSolid() {
  ensureAimSmartPrefsLoaded();
  return s_aimSmartPreferSolid;
}

void GamepadExtra::setAimSmartPreferSolid(bool enabled) {
  ensureAimSmartPrefsLoaded();
  s_aimSmartPreferSolid = enabled;
  persistAimSmartPreferSolid();
}

GamepadExtra::AimSmartMode GamepadExtra::aimSmartMode() {
  ensureAimSmartPrefsLoaded();
  // UX C: PreferSolid wins; Assist alone → PlaceSurface; neither → Off.
  // Assist never implies PreferSolid (N8).
  if (s_aimSmartPreferSolid)
    return AimSmartMode::PreferSolid;
  if (s_aimSmartAssist)
    return AimSmartMode::PlaceSurface;
  return AimSmartMode::Off;
}

unsigned GamepadExtra::aimSmartMaxSteps() {
  return configUnsigned("controllerAimSmartMaxSteps", 12u);
}

List<Vec2I> GamepadExtra::tilesAlongAim(Vec2I fromTile, Vec2I toTile, unsigned maxSteps) {
  List<Vec2I> path;
  if (maxSteps == 0)
    return path;

  int x0 = fromTile[0];
  int y0 = fromTile[1];
  int x1 = toTile[0];
  int y1 = toTile[1];
  int dx = abs(x1 - x0);
  int dy = abs(y1 - y0);
  int sx = x0 < x1 ? 1 : -1;
  int sy = y0 < y1 ? 1 : -1;
  int err = dx - dy;

  for (unsigned n = 0; n < maxSteps; ++n) {
    path.append(Vec2I(x0, y0));
    if (x0 == x1 && y0 == y1)
      break;
    int e2 = 2 * err;
    if (e2 > -dy) {
      err -= dy;
      x0 += sx;
    }
    if (e2 < dx) {
      err += dx;
      y0 += sy;
    }
  }
  return path;
}

Maybe<Vec2I> GamepadExtra::firstSurfaceEmptyOnPath(List<Vec2I> const& path, HashSet<Vec2I> const& occupiedForeground) {
  static Vec2I const neighbors[4] = {Vec2I(1, 0), Vec2I(-1, 0), Vec2I(0, 1), Vec2I(0, -1)};
  for (auto const& tile : path) {
    if (occupiedForeground.contains(tile))
      continue;
    for (auto const& d : neighbors) {
      if (occupiedForeground.contains(tile + d))
        return tile;
    }
  }
  return {};
}

Maybe<Vec2I> GamepadExtra::firstOccupiedOnPath(List<Vec2I> const& path, HashSet<Vec2I> const& occupiedForeground) {
  for (auto const& tile : path) {
    if (occupiedForeground.contains(tile))
      return tile;
  }
  return {};
}

Vec2F GamepadExtra::maybeSmartAim(Vec2F playerPos, Vec2F worldAim, HashSet<Vec2I> const& occupiedForeground, bool useHeld) {
  auto mode = aimSmartMode();
  if (mode == AimSmartMode::Off)
    return worldAim;

  auto path = tilesAlongAim(Vec2I::floor(playerPos), Vec2I::floor(worldAim), aimSmartMaxSteps());
  if (mode == AimSmartMode::PlaceSurface) {
    if (auto surface = firstSurfaceEmptyOnPath(path, occupiedForeground))
      return Vec2F(*surface) + Vec2F(0.5f, 0.5f);
    return worldAim;
  }

  // PreferSolid: stick to first occupied FG only while primary use held.
  if (useHeld) {
    if (auto occupied = firstOccupiedOnPath(path, occupiedForeground))
      return Vec2F(*occupied) + Vec2F(0.5f, 0.5f);
  }
  return worldAim;
}

bool GamepadExtra::aimUseWhileAiming() {
  return configBool("controllerAimUseWhileAiming", false);
}

bool GamepadExtra::moveStickAim() {
  return configBool("controllerMoveStickAim", false);
}

bool GamepadExtra::autoSelectBeam() {
  return configBool("controllerAutoSelectBeam", false);
}

Maybe<unsigned> GamepadExtra::nextEssentialIndex(Maybe<unsigned> current, unsigned hasMask) {
  if (hasMask == 0)
    return {};
  unsigned start = current ? ((*current + 1u) % 4u) : 0u;
  for (unsigned i = 0; i < 4; ++i) {
    unsigned idx = (start + i) % 4u;
    if (hasMask & (1u << idx))
      return idx;
  }
  return {};
}

Maybe<size_t> GamepadExtra::pickNeighborButton(List<Vec2F> const& centers, size_t current, Vec2F direction) {
  if (centers.empty() || current >= centers.size())
    return {};
  float dirMag = direction.magnitude();
  if (dirMag <= 0.0f)
    return {};
  Vec2F dir = direction / dirMag;

  Maybe<size_t> best;
  float bestScore = 0.0f;
  Vec2F from = centers[current];
  for (size_t i = 0; i < centers.size(); ++i) {
    if (i == current)
      continue;
    Vec2F delta = centers[i] - from;
    float dist = delta.magnitude();
    if (dist <= 0.5f)
      continue;
    float forward = delta.normalized() * dir;
    if (forward < 0.35f)
      continue;
    float score = forward / (dist + 1.0f);
    if (!best || score > bestScore) {
      best = i;
      bestScore = score;
    }
  }
  return best;
}

bool GamepadExtra::hotbarChordHeld(bool prevHeld, bool nextHeld) {
  return prevHeld && nextHeld;
}

bool GamepadExtra::hotbarChordActive(bool prevHeld, bool nextHeld, bool pulseArmed) {
  return hotbarChordHeld(prevHeld, nextHeld) || pulseArmed;
}

unsigned GamepadExtra::hotbarChordExitGraceFrames() {
  return 1u;
}

bool GamepadExtra::hotbarSoloSuppressed(
    bool chordNow, unsigned exitGrace, bool wasChordRecently, bool prevHeld, bool nextHeld) {
  if (chordNow || exitGrace > 0)
    return true;
  // Peer-held after a chord: exactly one shoulder still down.
  if (wasChordRecently && (prevHeld != nextHeld))
    return true;
  return false;
}

bool GamepadExtra::hotbarSwapPulse(bool chordActive, bool latched) {
  return chordActive && !latched;
}

bool GamepadExtra::hotbarSwapBothReleased(bool prevHeld, bool nextHeld) {
  return !prevHeld && !nextHeld;
}

bool GamepadExtra::hotbarL1R2Held(bool l1Held, bool r2Held) {
  return l1Held && r2Held;
}

bool GamepadExtra::hotbarL1R2Pulse(bool chordHeld, bool latched) {
  return chordHeld && !latched;
}

void GamepadExtra::setAimCursorHidden(bool hidden) {
  s_aimCursorHidden = hidden;
}

bool GamepadExtra::aimCursorHidden() {
  return s_aimCursorHidden;
}

void GamepadExtra::noteSoftPointerActivity() {
  s_softPointerFrames = SoftPointerIdleFrames;
}

void GamepadExtra::clearSoftPointerActivity() {
  s_softPointerFrames = 0;
}

void GamepadExtra::tickSoftPointer() {
  if (s_softPointerFrames > 0)
    --s_softPointerFrames;
}

bool GamepadExtra::softPointerActive(bool hardwareCursorOn) {
  return hardwareCursorOn && s_softPointerFrames > 0;
}

}
