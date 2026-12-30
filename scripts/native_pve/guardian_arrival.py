"""Compare main guardians at the first and last sampled UK frontier positions."""

import csv
import json
import math
import sys
from pathlib import Path


def position(row):
    point = tuple(float(row[key]) for key in "xyz")
    if not all(map(math.isfinite, point)):
        raise ValueError("Non-finite position")
    return point


def observe(trace):
    players = {}
    guardians = {}
    with trace.open(encoding="utf-8") as stream:
        for row in csv.DictReader(stream, delimiter="	"):
            role = row["role"]
            if role not in ("player", "guardian"):
                continue
            table = players if role == "player" else guardians
            actor = int(row["guid" if role == "player" else "owner"])
            key = int(row["ms"]), actor
            if actor <= 0 or key in table:
                raise ValueError(f"Missing or ambiguous {role} at {key}")
            table[key] = row
    times = sorted({ms for ms, _ in players})
    if len(times) < 2:
        raise ValueError("Need distinct start and end samples")
    start, end = times[0], times[-1]
    party = {actor for _, actor in players}
    if len(party) != 5 or len(players) != 5 * len(times) or not guardians.keys() <= players.keys():
        raise ValueError("Incomplete five-player trace or orphan guardian")
    observations = []
    for owner in sorted({actor for _, actor in guardians}):
        rows = [(ms, guardians[ms, owner]) for ms in times if (ms, owner) in guardians]
        first, last = rows[0][1], rows[-1][1]
        continuous = len(rows) == len(times) and len({row["guid"] for _, row in rows}) == 1
        quiet = all(int(row["health"]) > 0 and int(row["combat"]) == 0 and
                    int(row["charmer"]) == 0 and int(row["guid"]) > 0 and
                    int(row["entry"]) == 510 for _, row in rows)
        distances = [math.dist(position(row), position(players[ms, owner])) for ms, row in rows]
        observations.append(dict(owner=owner, samples=len(rows), same_guardian_all_samples=continuous,
                                 quiet_elemental=quiet, last_seen_ms=rows[-1][0],
                                 final_distance=round(distances[-1], 3) if rows[-1][0] == end else None,
                                 max_distance=round(max(distances), 3),
                                 displacement=round(math.dist(position(first), position(last)), 3)
                                 if continuous else None))
    return dict(start_ms=start, end_ms=end, samples=len(times), guardians=observations)


if __name__ == "__main__":
    for directory in sys.argv[1:]:
        print(json.dumps(observe(Path(directory) / "forge-frontier-units.tsv")))
