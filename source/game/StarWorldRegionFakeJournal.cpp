#include "StarWorldRegionFakeJournal.hpp"

namespace Star {

WorldRegionFakeJournalAppendResult WorldRegionFakeJournal::append(WorldRegionOwnerIdentity const& owner,
    uint64_t step) {
  if (m_sealed)
    return WorldRegionFakeJournalAppendResult::Sealed;
  if (step < m_committedStep)
    return WorldRegionFakeJournalAppendResult::StepRegression;
  for (auto const& entry : m_pending) {
    if (entry.owner == owner && entry.step == step)
      return WorldRegionFakeJournalAppendResult::Duplicate;
  }
  WorldRegionFakeJournalEntry entry;
  entry.owner = owner;
  entry.step = step;
  entry.sequence = ++m_nextSequence;
  m_pending.append(entry);
  return WorldRegionFakeJournalAppendResult::Appended;
}

WorldRegionFakeJournalCommitResult WorldRegionFakeJournal::commit() {
  if (m_sealed)
    return WorldRegionFakeJournalCommitResult::Sealed;
  if (m_pending.empty())
    return WorldRegionFakeJournalCommitResult::NothingPending;
  for (auto const& entry : m_pending) {
    m_committed.append(entry);
    if (entry.step > m_committedStep)
      m_committedStep = entry.step;
  }
  m_pending.clear();
  return WorldRegionFakeJournalCommitResult::Committed;
}

void WorldRegionFakeJournal::crashBeforeCommit() {
  m_pending.clear();
}

WorldRegionFakeJournalReplayResult WorldRegionFakeJournal::replayPendingOrReject() {
  if (m_sealed)
    return WorldRegionFakeJournalReplayResult::Sealed;
  if (m_pending.empty())
    return WorldRegionFakeJournalReplayResult::Empty;
  // Idempotent reject of uncommitted intent after simulated crash window:
  // callers must re-append; we refuse to silently promote pending.
  m_pending.clear();
  return WorldRegionFakeJournalReplayResult::Rejected;
}

void WorldRegionFakeJournal::seal() {
  m_pending.clear();
  m_sealed = true;
}

bool WorldRegionFakeJournal::sealed() const {
  return m_sealed;
}

uint64_t WorldRegionFakeJournal::committedStep() const {
  return m_committedStep;
}

size_t WorldRegionFakeJournal::pendingCount() const {
  return m_pending.size();
}

size_t WorldRegionFakeJournal::committedCount() const {
  return m_committed.size();
}

Maybe<WorldRegionFakeJournalEntry> WorldRegionFakeJournal::lastCommitted() const {
  if (m_committed.empty())
    return {};
  return m_committed[m_committed.size() - 1];
}

}
