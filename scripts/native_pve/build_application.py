"""Build the paired worldserver in the verified foundation cache for private native fixtures."""
import argparse,datetime,json,subprocess
from pathlib import Path
from build_foundation import build_lock,sha,write_json

parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--foundation-receipt",type=Path,required=True)
parser.add_argument("--cache",type=Path,required=True)
parser.add_argument("--core",type=Path,required=True)
parser.add_argument("--evidence",type=Path,required=True)
args=parser.parse_args()
module=Path(__file__).resolve().parents[2]
cache=args.cache.resolve(strict=True)
core=args.core.resolve(strict=True)
evidence=args.evidence.resolve(strict=True)
with build_lock(cache):
    state=json.loads((cache/"cache-state.json").read_text())
    seed_path=args.foundation_receipt.resolve(strict=True)
    seed=json.loads(seed_path.read_text())
    assert seed["exit_code"]==0 and seed["tests"]["tests"]>=681
    assert not state["dirty_paths"] and state["input_manifest"]==state["last_built_manifest"]
    assert Path(state["last_pass_receipt"]).resolve()==seed_path
    assert subprocess.check_output(["git","-C",str(core),"rev-parse","HEAD"],text=True).strip()==seed["core"]
    subprocess.run(["git","-C",str(core),"diff","--quiet","HEAD","--","src","data/sql","deps"],check=True)
    manifest=Path(seed["source_manifest"]).resolve(strict=True)
    for row in json.loads(manifest.read_text())["files"]:
        if Path(row["path"]).suffix in [".cpp",".h",".sql"]:
            assert not Path(row["path"]).is_absolute() and ".." not in Path(row["path"]).parts
            assert sha(module/row["path"])==row["sha256"],row["path"]
    unit=cache/"build/src/test/unit_tests"
    before=sha(unit)
    assert before==seed["binary_sha256"]
    command=next(step["command"].copy() for step in seed["steps"] if step["name"]=="build")
    assert command[command.index("--target")+1]=="unit_tests"
    command[command.index("--target")+1]="worldserver"
    jobs=min(int(subprocess.check_output(["nproc"],text=True).strip()),8)
    assert jobs>0
    command[command.index("--parallel")+1]=str(jobs)
    stamp=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S%f")
    command[command.index("--name")+1]="pb-pve-private-application-build-"+stamp.lower()
    run=evidence/("native-worldserver-fixture-build-"+stamp)
    run.mkdir()
    print(json.dumps(dict(stage="paired-worldserver-fixture-build",run=str(run),jobs=jobs)),flush=True)
    with (run/"build.log").open("w") as log:
        result=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT)
    assert sha(unit)==before,"Application target must not replace the verified unit-test binary"
    binary=cache/"build/src/server/apps/worldserver"
    receipt=dict(at=datetime.datetime.now(datetime.timezone.utc).isoformat(),exit_code=result.returncode,
        kind="Paired native application for isolated fixtures; no deployment or gameplay oracle",
        core=seed["core"],image=seed["image"],source_manifest=str(manifest),native_seed_receipt=str(seed_path),
        module_commit=subprocess.check_output(["git","-C",str(module),"rev-parse","HEAD"],text=True).strip(),
        command=command,jobs=jobs,binary=str(binary),binary_sha256=sha(binary) if binary.is_file() else None,
        unit_tests_sha256_before=before,unit_tests_sha256_after=sha(unit),
        tooling_sha256={Path(__file__).name:sha(Path(__file__))},
        server_started=False,database_connections=0,live_sql=False,live_deployment=False,full_feature_complete=False)
    write_json(run/"receipt.json",receipt)
    if result.returncode:
        print((run/"build.log").read_text(errors="replace")[-3000:])
    print(json.dumps(dict(receipt=str(run/"receipt.json"),exit_code=result.returncode)),flush=True)
    raise SystemExit(result.returncode)
