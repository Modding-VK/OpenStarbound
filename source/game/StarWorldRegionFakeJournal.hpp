#pragma once

#include "StarList.hpp"
#include "StarMap.hpp"
#include "StarMaybe.hpp"
#include "StarWorldRegionOwner.hpp"

namespace Star {

// IO-03 R1 apoio m75: journal de intenção de checkpoint in-memory.
// Sem .world / SQLite / WorldStorage. Crash simulado = discard uncommitted.
enum class WorldRegionFakeJournalAppendResult {
  Appended,
  Duplicate,
  StepRegression,
  Sealed
};

enum class WorldRegionFakeJournalCommitResult {
  Committed,
  NothingPending,
  Sealed
};

enum class WorldRegionFakeJournalReplayResult {
  Replayed,
  Rejected,
  Empty,
  Sealed
};

struct WorldRegionFakeJournalEntry {
  WorldRegionOwnerIdentity owner;
  uint64_t step = 0;
  uint64_t sequence = 0;
};

class WorldRegionFakeJournal {
public:
  WorldRegionFakeJournalAppendResult append(WorldRegionOwnerIdentity const& owner, uint64_t step);
  WorldRegionFakeJournalCommitResult commit();
  // Simulated crash before commit: drop pending; committed history kept.
  void crashBeforeCommit();
  WorldRegionFakeJournalReplayResult replayPendingOrReject();
  void seal();

  bool sealed() const;
  uint64_t committedStep() const;
  size_t pendingCount() const;
  size_t committedCount() const;
  Maybe<WorldRegionFakeJournalEntry> lastCommitted() const;

private:
  List<WorldRegionFakeJournalEntry> m_pending;
  List<WorldRegionFakeJournalEntry> m_committed;
  uint64_t m_nextSequence = 0;
  uint64_t m_committedStep = 0;
  bool m_sealed = false;
};

}
