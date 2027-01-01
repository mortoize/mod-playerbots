"""Read the latest complete native party sample without inferring completion."""

from math import isfinite


# These describe the controller's current plan, not actual hits, kills or completion.
ROUTE_FIELDS = ("goal", "step", "stop", "blocker", "ground", "length", "secondary", "spawns",
                "throwCd", "helpers", "worker", "task", "authorized", "budget", "reserve",
                "drake", "spawn", "admission", "knocks", "spread", "throw", "auraSpell", "auraMs")


def _opening_sample(lines):
    # Opening has no route row. Its writer emits actors 1..5 in order for each tick.
    # Require five adjacent rows so a truncated tick cannot borrow a previous actor.
    for end in range(len(lines), 4, -1):
        if lines[end - 1].split("\t", 2)[1:2] != ["5"]:
            continue
        actors = {}
        stamp = None
        for index, line in enumerate(lines[end - 5:end], 1):
            fields = line.rstrip("\r").split("\t")
            if len(fields) != 13 or fields[1] != str(index) or not fields[0].isdecimal() or len(fields[0]) > 12:
                break
            if stamp is not None and stamp != fields[0]:
                break
            stamp = fields[0]
            try:
                hp, combat = int(fields[2]), int(fields[4])
                position = tuple(map(float, fields[5:8]))
            except ValueError:
                break
            if combat not in (0, 1) or hp < 0 or not all(isfinite(n) for n in position):
                break
            actors[fields[1]] = hp, combat, position
        else:
            return dict(trace="owned-opening.tsv", elapsed_ms=int(stamp), living=sum(a[0] > 0 for a in actors.values()),
                        fighting=sum(a[1] for a in actors.values()), positions={k: a[2] for k, a in actors.items()},
                        route={"step": "opening", "stop": fields[10]})
    return None


def route_progress(run):
    for name, prince in (("owned-prince.tsv", True), ("forge-combat.tsv", False), ("owned-opening.tsv", False)):
        try:
            with (run / name).open("rb") as trace:
                # The writer can be between member rows or midway through a line.
                size = trace.seek(0, 2)
                trace.seek(max(0, size - 131072))
                data = trace.read(131072)
        except FileNotFoundError:
            continue
        lines = data.decode("utf-8", errors="replace").split(chr(10))[:-1]
        if size > 131072:
            lines = lines[1:]
        if name == "owned-opening.tsv":
            return _opening_sample(lines)
        samples = {}
        for line in reversed(lines):
            fields = line.rstrip(chr(13)).split(chr(9))
            if len(fields) != (13 if prince else 15) or not fields[0].isdecimal():
                continue
            stamp, event = fields[:2]
            if len(stamp) > 12:
                continue
            info = dict(pair.split("=", 1) for pair in fields[-1].split(",") if "=" in pair)
            if event == "route":
                samples[stamp] = (info, {})
                continue
            if stamp not in samples or event != ("member" if prince else "player"):
                continue
            route, actors = samples[stamp]
            actor = fields[8 if prince else 2]
            if not actor.isdecimal() or len(actor) > 20 or actor in actors:
                del samples[stamp]
                continue
            try:
                combat = int(info["combat"] if prince else fields[8])
                hp = int(info["hp"] if prince else fields[6])
                start = 9 if prince else 10
                position = tuple(float(n) for n in fields[start:start + 3])
            except (KeyError, ValueError):
                del samples[stamp]
                continue
            if combat not in (0, 1) or hp < 0 or not all(isfinite(n) for n in position):
                del samples[stamp]
                continue
            actors[actor] = hp, combat, position
            if len(actors) == 5:
                return dict(trace=name, elapsed_ms=int(stamp), living=sum(row[0] > 0 for row in actors.values()),
                            fighting=sum(row[1] for row in actors.values()),
                            positions={key: row[2] for key, row in actors.items()},
                            route={key: route[key] for key in ROUTE_FIELDS if key in route})
    return None
