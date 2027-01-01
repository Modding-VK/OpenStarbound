#pragma once

#include "StarFormat.hpp"
#include "StarJson.hpp"

namespace Star {

// Extra Extras threading controls. Reads/writes worldThreading without wiping
// sibling keys. DenseUint32 is never touched. Packaged Cap-flip defaults:
// regionalSim "on", wiring* true, performanceMode "legacy", sectorWorkers 0.

inline JsonObject worldThreadingObject(Json const& threading) {
  if (threading.type() == Json::Type::Object)
    return threading.toObject();
  return {};
}

inline JsonObject worldThreadingSet(Json const& threading, String const& key, Json const& value) {
  JsonObject out = worldThreadingObject(threading);
  out[key] = value;
  return out;
}

inline String worldThreadingPerformanceMode(Json const& threading) {
  String mode = worldThreadingObject(threading).value("performanceMode", "legacy").optString().value("legacy");
  if (mode == "adaptive" || mode == "aggressive" || mode == "dynamic" || mode == "legacy")
    return mode;
  return "legacy";
}

inline StringList worldThreadingPerformanceModeOptions() {
  return {"legacy", "adaptive", "aggressive", "dynamic"};
}

inline unsigned worldThreadingSectorWorkers(Json const& threading) {
  unsigned value = (unsigned)worldThreadingObject(threading).value("sectorWorkers", 0).optUInt().value(0);
  return value > 32 ? 32 : value;
}

inline StringList worldThreadingSectorWorkerOptions() {
  StringList options;
  for (unsigned i = 0; i <= 32; ++i)
    options.append(toString(i));
  return options;
}

inline String worldThreadingRegionalSim(Json const& threading) {
  String mode = worldThreadingObject(threading).value("regionalSim", "on").optString().value("on");
  if (mode.equalsIgnoreCase("off") || mode.equalsIgnoreCase("shadow") || mode.equalsIgnoreCase("on"))
    return mode.toLower();
  return "off";
}

inline StringList worldThreadingRegionalSimOptions() {
  return {"off", "shadow", "on"};
}

inline bool worldThreadingBool(Json const& threading, String const& key, bool defaultValue) {
  return worldThreadingObject(threading).value(key, defaultValue).optBool().value(defaultValue);
}

inline unsigned worldThreadingNpcShadowWorkers(Json const& threading) {
  unsigned value = (unsigned)worldThreadingObject(threading).value("npcShadowWorkers", 0).optUInt().value(0);
  return value > 2 ? 2 : value;
}

inline StringList worldThreadingNpcShadowWorkerOptions() {
  return {"0", "1", "2"};
}

inline JsonObject worldThreadingSetPerformanceMode(Json const& threading, String const& mode) {
  String canonical = mode;
  if (canonical != "adaptive" && canonical != "aggressive" && canonical != "dynamic" && canonical != "legacy")
    canonical = "legacy";
  return worldThreadingSet(threading, "performanceMode", canonical);
}

inline bool worldThreadingLogicalWindowPreview(Json const& threading) {
  return worldThreadingBool(threading, "logicalWindowPreview", false);
}

inline JsonObject worldThreadingSetSectorWorkers(Json const& threading, unsigned workers) {
  // While sector threads are on, the legacy pool control stays unmarked.
  if (worldThreadingLogicalWindowPreview(threading))
    workers = 0;
  if (workers > 32)
    workers = 32;
  return worldThreadingSet(threading, "sectorWorkers", workers);
}

inline JsonObject worldThreadingSetLogicalWindowPreview(Json const& threading, bool enabled) {
  JsonObject out = worldThreadingSet(threading, "logicalWindowPreview", enabled);
  // Turning sector threads on unmarks sectorWorkers and stores 0. Turning them
  // off leaves the stored worker count as it is.
  if (enabled)
    out["sectorWorkers"] = 0;
  return out;
}

inline JsonObject worldThreadingKeepSectorWorkersUnmarked(Json const& threading) {
  if (!worldThreadingLogicalWindowPreview(threading))
    return worldThreadingObject(threading);
  if (worldThreadingSectorWorkers(threading) == 0)
    return worldThreadingObject(threading);
  return worldThreadingSetSectorWorkers(threading, 0);
}

inline JsonObject worldThreadingSetRegionalSim(Json const& threading, String const& mode) {
  String canonical = mode.toLower();
  if (canonical != "off" && canonical != "shadow" && canonical != "on")
    canonical = "off";
  return worldThreadingSet(threading, "regionalSim", canonical);
}

inline JsonObject worldThreadingSetNpcShadowWorkers(Json const& threading, unsigned workers) {
  if (workers > 2)
    workers = 2;
  return worldThreadingSet(threading, "npcShadowWorkers", workers);
}

inline unsigned worldThreadingLogicalWindowSize(Json const& threading) {
  unsigned value = (unsigned)worldThreadingObject(threading).value("logicalWindowSize", 2).optUInt().value(2);
  if (value < 2)
    return 2;
  if (value > 8)
    return 8;
  return value;
}

inline StringList worldThreadingLogicalWindowSizeOptions() {
  return {"2", "3", "4", "5", "6", "7", "8"};
}

inline JsonObject worldThreadingSetLogicalWindowSize(Json const& threading, unsigned size) {
  if (size < 2)
    size = 2;
  if (size > 8)
    size = 8;
  return worldThreadingSet(threading, "logicalWindowSize", size);
}

inline JsonObject worldThreadingResetExtrasDefaults(Json const& threading) {
  JsonObject out = worldThreadingObject(threading);
  out["performanceMode"] = "legacy";
  out["sectorWorkers"] = 0;
  out["regionalSim"] = "on";
  out["wiringAdmission"] = true;
  out["wiringRegionStepHandoff"] = true;
  out["wiringRegionStepAsyncBarrier"] = true;
  out["wiringOwnerPhaseAB"] = true;
  out["wiringResidualSectorOwned"] = true;
  out["regionShadow"] = false;
  out["regionOwnerThreadMetrics"] = false;
  out["npcShadowWorkers"] = 0;
  out["logicalWindowSize"] = 2;
  out["logicalWindowPreview"] = false;
  return out;
}

}
