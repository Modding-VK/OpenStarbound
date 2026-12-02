#include "StarWorldGenerationLivePublishFakeStorage.hpp"

#include <cstring>

namespace Star {

namespace {

void appendBytes(ByteArray& out, void const* data, size_t len) {
  out.append((char const*)data, len);
}

void appendU8(ByteArray& out, uint8_t v) {
  appendBytes(out, &v, 1);
}

void appendU64(ByteArray& out, uint64_t v) {
  appendBytes(out, &v, sizeof(v));
}

void appendI32(ByteArray& out, int32_t v) {
  appendBytes(out, &v, sizeof(v));
}

bool readBytes(ByteArray const& in, size_t& offset, void* data, size_t len) {
  if (offset + len > in.size())
    return false;
  memcpy(data, in.ptr() + offset, len);
  offset += len;
  return true;
}

bool readU8(ByteArray const& in, size_t& offset, uint8_t& v) {
  return readBytes(in, offset, &v, 1);
}

bool readU64(ByteArray const& in, size_t& offset, uint64_t& v) {
  return readBytes(in, offset, &v, sizeof(v));
}

bool readI32(ByteArray const& in, size_t& offset, int32_t& v) {
  return readBytes(in, offset, &v, sizeof(v));
}

ByteArray lookupTerrainSampleBody(WorldGenerationPreparedSectorStore const* store,
    WorldGenerationPreparedProductId productId) {
  if (!store)
    return {};
  auto product = store->get(productId);
  if (!product || !product->terrainFields)
    return {};
  return product->terrainFields->sampleBody;
}

}

Vec2U WorldGenerationLivePublishFakeStorageBridge::sectorKey(Vec2I sector) {
  return Vec2U{(unsigned)sector[0], (unsigned)sector[1]};
}

ByteArray WorldGenerationLivePublishFakeStorageBridge::encodeTypedTokenBytes(
    WorldGenerationLivePublishIntent const& intent, ByteArray const& sampleBody) {
  ByteArray out;
  appendBytes(out, Magic, 8);
  appendU8(out, EnvelopeVersion);
  appendU8(out, (uint8_t)intent.payload.kind);
  appendU8(out, intent.payload.installAuthorized ? 1 : 0);
  appendU8(out, 0);
  appendU64(out, intent.payload.productId);
  appendU64(out, intent.payload.contentToken);
  appendU64(out, (uint64_t)intent.payload.payloadBytes);
  appendU64(out, intent.publishToken);
  appendU64(out, intent.path.worldEpoch);
  appendI32(out, intent.path.sector[0]);
  appendI32(out, intent.path.sector[1]);
  appendU64(out, intent.payload.identity.templateRevision);
  appendU64(out, intent.payload.identity.distributionRevision);
  appendU64(out, intent.payload.identity.placementEpoch);
  appendI32(out, intent.payload.identity.sector[0]);
  appendI32(out, intent.payload.identity.sector[1]);
  if (!sampleBody.empty())
    out.append(sampleBody);
  return out;
}

Maybe<WorldGenerationLivePublishFakeStorageEnvelope>
WorldGenerationLivePublishFakeStorageBridge::decodeTypedTokenBytes(ByteArray const& bytes) {
  if (bytes.size() < 8)
    return {};
  if (memcmp(bytes.ptr(), Magic, 8) != 0)
    return {};

  size_t offset = 8;
  WorldGenerationLivePublishFakeStorageEnvelope env;
  uint8_t kind = 0;
  uint8_t auth = 0;
  uint8_t pad = 0;
  if (!readU8(bytes, offset, env.version) || env.version != EnvelopeVersion)
    return {};
  if (!readU8(bytes, offset, kind) || !readU8(bytes, offset, auth) || !readU8(bytes, offset, pad))
    return {};
  env.kind = (WorldGenerationPreparedProductKind)kind;
  env.installAuthorized = auth != 0;

  uint64_t payloadBytes = 0;
  int32_t sx = 0;
  int32_t sy = 0;
  int32_t isx = 0;
  int32_t isy = 0;
  if (!readU64(bytes, offset, env.productId) || !readU64(bytes, offset, env.contentToken)
      || !readU64(bytes, offset, payloadBytes) || !readU64(bytes, offset, env.publishToken)
      || !readU64(bytes, offset, env.worldEpoch) || !readI32(bytes, offset, sx)
      || !readI32(bytes, offset, sy) || !readU64(bytes, offset, env.identity.templateRevision)
      || !readU64(bytes, offset, env.identity.distributionRevision)
      || !readU64(bytes, offset, env.identity.placementEpoch) || !readI32(bytes, offset, isx)
      || !readI32(bytes, offset, isy))
    return {};

  env.payloadBytes = payloadBytes;
  env.sector = Vec2I(sx, sy);
  env.identity.sector = Vec2I(isx, isy);

  if (offset < bytes.size()) {
    size_t bodyLen = bytes.size() - offset;
    env.sampleBody = ByteArray(bytes.ptr() + offset, bodyLen);
    if (payloadBytes != 0 && bodyLen != payloadBytes)
      return {};
  }
  return env;
}

WorldGenerationLivePublishFakeStorageRecord
WorldGenerationLivePublishFakeStorageBridge::commitJournalEntry(
    WorldGenerationFakeStorage& storage, WorldGenerationLivePublishJournalEntry const& entry,
    WorldGenerationPreparedSectorStore const* store) {
  WorldGenerationLivePublishFakeStorageRecord record;
  record.writesWorldStorage = false;

  if (entry.intent.writesWorldStorage) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }
  if (!entry.appliedShadow
      || entry.intent.outcome != WorldGenerationLivePublishOutcome::AppliedShadow) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::NotAppliedShadow;
    return record;
  }
  if (entry.intent.mode != WorldGenerationLivePublishMode::Shadow) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }
  if (entry.intent.payload.payloadBytes == 0 && entry.intent.payload.contentToken == 0) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::EmptyPayload;
    return record;
  }

  auto body = lookupTerrainSampleBody(store, entry.intent.payload.productId);
  if (!body.empty() && entry.intent.payload.payloadBytes != 0
      && body.size() != entry.intent.payload.payloadBytes) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::BodyMismatch;
    return record;
  }

  auto bytes = encodeTypedTokenBytes(entry.intent, body);
  if (bytes.empty()) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::EmptyPayload;
    return record;
  }
  if (!storage.put(entry.intent.path.worldEpoch, sectorKey(entry.intent.path.sector), bytes)) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::PutFailed;
    return record;
  }

  record.outcome = WorldGenerationLivePublishFakeStorageOutcome::Committed;
  record.contentToken = entry.intent.payload.contentToken;
  record.publishToken = entry.intent.publishToken;
  record.storedBytes = bytes.size();
  record.bodyBytes = body.size();
  record.writesWorldStorage = false;
  return record;
}

WorldGenerationLivePublishFakeStorageRecord
WorldGenerationLivePublishFakeStorageBridge::applyAndCommit(
    WorldGenerationLivePublishBridge& bridge, WorldGenerationFakeStorage& storage,
    WorldGenerationLivePublishIntent intent, WorldGenerationPreparedSectorStore const* store) {
  WorldGenerationLivePublishFakeStorageRecord record;
  record.writesWorldStorage = false;

  if (intent.writesWorldStorage || intent.mode != WorldGenerationLivePublishMode::Shadow) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }
  if (!bridge.applyShadow(intent)) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::NotAppliedShadow;
    return record;
  }
  auto entry = bridge.journalEntry(intent.path);
  if (!entry) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::MissingJournal;
    return record;
  }
  return commitJournalEntry(storage, *entry, store);
}

WorldGenerationLivePublishFakeStorageRecord
WorldGenerationLivePublishFakeStorageBridge::applyAuthorizedSandbox(
    WorldGenerationLivePublishBridge& bridge, WorldGenerationFakeStorage& storage,
    WorldGenerationLivePublishIntent intent, WorldGenerationPreparedSectorStore const* store) {
  WorldGenerationLivePublishFakeStorageRecord record;
  record.writesWorldStorage = false;

  if (WorldGenerationFakeStorage::WritesWorldStorage) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }
  if (intent.mode != WorldGenerationLivePublishMode::LiveDeferred
      || intent.outcome != WorldGenerationLivePublishOutcome::AuthorizedSandbox) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }
  if (!intent.payload.installAuthorized || !intent.writesWorldStorage) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }

  auto body = lookupTerrainSampleBody(store, intent.payload.productId);
  if (!body.empty() && intent.payload.payloadBytes != 0
      && body.size() != intent.payload.payloadBytes) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::BodyMismatch;
    return record;
  }
  auto bytes = encodeTypedTokenBytes(intent, body);
  if (bytes.empty()) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::EmptyPayload;
    return record;
  }
  if (!storage.put(intent.path.worldEpoch, sectorKey(intent.path.sector), bytes)) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::PutFailed;
    return record;
  }
  if (!bridge.recordAuthorizedSandbox(intent)) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::RefusedLiveWrite;
    return record;
  }

  record.outcome = WorldGenerationLivePublishFakeStorageOutcome::Committed;
  record.contentToken = intent.payload.contentToken;
  record.publishToken = intent.publishToken;
  record.storedBytes = bytes.size();
  record.bodyBytes = body.size();
  // Physical FakeStorage write only; live WorldStorage untouched.
  record.writesWorldStorage = false;
  return record;
}

WorldGenerationLivePublishFakeStorageRecord
WorldGenerationLivePublishFakeStorageBridge::loadAndVerify(
    WorldGenerationFakeStorage const& storage, uint64_t worldEpoch, Vec2I sector,
    uint64_t expectedContentToken, ByteArray const* expectedBody) {
  WorldGenerationLivePublishFakeStorageRecord record;
  record.writesWorldStorage = false;

  auto bytes = storage.get(worldEpoch, sectorKey(sector));
  if (!bytes) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::MissingBytes;
    return record;
  }
  auto env = decodeTypedTokenBytes(*bytes);
  if (!env) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::CorruptEnvelope;
    return record;
  }
  record.contentToken = env->contentToken;
  record.publishToken = env->publishToken;
  record.storedBytes = bytes->size();
  record.bodyBytes = env->sampleBody.size();
  if (expectedContentToken != 0 && env->contentToken != expectedContentToken) {
    record.outcome = WorldGenerationLivePublishFakeStorageOutcome::TokenMismatch;
    return record;
  }
  if (expectedBody) {
    if (env->sampleBody.size() != expectedBody->size()
        || env->sampleBody.compare(*expectedBody) != 0) {
      record.outcome = WorldGenerationLivePublishFakeStorageOutcome::BodyMismatch;
      return record;
    }
  }
  record.outcome = WorldGenerationLivePublishFakeStorageOutcome::Verified;
  return record;
}

}
