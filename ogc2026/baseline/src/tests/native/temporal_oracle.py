from __future__ import annotations

from src import EntryEventMode

TemporalAction = tuple[int, int, int]
TemporalSchedule = tuple[list[int], list[int], list[TemporalAction]]


def candidate_entries(
    release_time: int,
    duration: int,
    intervals: list[tuple[int, int]],
    mode: EntryEventMode,
) -> list[int]:
    """Apply the documented event-selection rules without using native code."""

    entries = {release_time}
    for source_entry, source_exit in intervals:
        entries.add(source_exit)
        if mode is EntryEventMode.EXPANDED:
            entries.update((source_entry, source_exit - duration))
        elif mode is EntryEventMode.SPARSIFYING and duration > 1 and source_exit - source_entry > 1:
            entries.add(min(source_entry, source_exit - duration))
    return sorted(entry for entry in entries if entry >= release_time)


def collision_state(
    source_entry: int,
    source_exit: int,
    candidate_entry: int,
    candidate_exit: int,
) -> int:
    """Return the temporal-state bits using unbounded Python integers."""

    if candidate_entry >= source_exit or source_entry >= candidate_exit:
        return 0
    state = 4
    if source_entry < candidate_entry or candidate_exit < source_exit:
        state |= 1
    if candidate_entry < source_entry or source_exit < candidate_exit:
        state |= 2
    return state


def temporal_schedule(
    release_time: int,
    duration: int,
    intervals: list[tuple[int, int]],
    mode: EntryEventMode,
) -> TemporalSchedule:
    """Exhaustively build the event-major schedule for the retained entries."""

    entries = candidate_entries(release_time, duration, intervals, mode)
    actions_by_event: list[list[TemporalAction]] = [[] for _ in entries]
    for source_index, (source_entry, source_exit) in enumerate(intervals):
        old_state = 0
        for event_index, entry in enumerate(entries):
            new_state = collision_state(
                source_entry,
                source_exit,
                entry,
                entry + duration,
            )
            if new_state != old_state:
                actions_by_event[event_index].append((source_index, old_state, new_state))
                old_state = new_state

    offsets = [0]
    actions: list[TemporalAction] = []
    for event_actions in actions_by_event:
        actions.extend(event_actions)
        offsets.append(len(actions))
    return entries, offsets, actions


def forbidden_relation_codes(
    candidate_entry: int,
    candidate_exit: int,
    source_entry: int,
    source_exit: int,
) -> set[int]:
    """Return the two-bit NFP relations forbidden by one temporal state."""

    state = collision_state(source_entry, source_exit, candidate_entry, candidate_exit)
    return {relation for relation in range(1, 4) if relation_is_forbidden(relation, state)}


def relation_is_forbidden(relation: int, state: int) -> bool:
    """Return whether a two-bit NFP relation conflicts with a temporal state."""

    if state == 0:
        return False
    directions = state & 3
    if directions == 3:
        return relation != 0
    if directions == 1:
        return relation & 1 != 0
    if directions == 2:
        return relation & 2 != 0
    return relation == 3
