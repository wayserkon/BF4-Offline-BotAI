"""Run only our standalone tests. Build the upstream integration without loading it."""
import argparse
import csv
import json
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--zig", type=Path, required=True)
parser.add_argument("--src", type=Path, help="Battl4Bots src folder, for adapter tests")
args = parser.parse_args()
cc = [str(args.zig.resolve()), "cc", "-std=gnu11", "-O2"]

with tempfile.TemporaryDirectory(prefix="BotPolicy-") as tmp:
    root = Path(tmp)
    check = root / "check.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"check.c", "-o", check], check=True)
    report = sp.check_output([check])
    for case in ("siege", "smoke", "countergear", "advice", "deployable", "deployable_relay",
                 "close_arms", "close_host", "zoom", "lip"):
        test = root / (case+".exe")
        sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/(case+"_tests.c"), "-o", test], check=True)
        sp.run([test], check=True)
    teams = root / "teams.exe"
    sp.run(cc + [here/"team_tests.c", "-o", teams], check=True)
    sp.run([teams], check=True)
    smoke = root / "screen_host.exe"
    sp.run(cc + [here/"screen_host_tests.c", "-o", smoke], check=True)
    sp.run([smoke], check=True)
    routes = root / "routes.exe"
    sp.run(cc + [here/"route_tests.c","-o",routes],check=True)
    sp.run([routes,root/"fixture.bin"],check=True)
    jumping=root/"gap.exe"
    sp.run(cc + [here/"gap_tests.c","-o",jumping],check=True)
    sp.run([jumping],check=True)
    logistics = root / "logistics.exe"
    sp.run(cc + [here/"logistics_tests.c", "-o", logistics], check=True)
    sp.run([logistics], check=True)
    vehicles = root / "vehicles.exe"
    sp.run(cc + [here/"vehicle_tests.c", "-o", vehicles], check=True)
    sp.run([vehicles], check=True)
    lanes = root / "lanes.exe"
    sp.run(cc + [here/"lane_tests.c", "-o", lanes], check=True)
    sp.run([lanes], check=True)
    stalled = root / "stranded.exe"
    sp.run(cc + [here/"stranded_tests.c", "-o", stalled], check=True)
    sp.run([stalled], check=True)
    fleet = root / "fleet.exe"
    sp.run(cc + [here/"fleet_tests.c", "-o", fleet], check=True)
    sp.run([fleet], check=True)
    radio = root / "radio.exe"
    sp.run(cc + [here/"radio_tests.c", "-o", radio], check=True)
    sp.run([radio], check=True)
    squads = root / "squads.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"player_squad_tests.c", "-o", squads], check=True)
    sp.run([squads], check=True)
    decisions = root / "decisions.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"decision_tests.c", "-o", decisions], check=True)
    sp.run([decisions], check=True)
    angles = root / "angles.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"bearing_tests.c", "-o", angles], check=True)
    sp.run([angles], check=True)
    deploy = root / "deploy.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"deploy_tests.c", "-o", deploy], check=True)
    sp.run([deploy], check=True)
    field = root / "field.exe"
    sp.run(cc + ["-Wall", "-Wextra", "-Werror", here/"field_tests.c", "-o", field], check=True)
    sp.run([field],check=True)
    rescue = root / "rescue.exe"
    sp.run(cc + [here/"rescue_tests.c", "-o", rescue], check=True)
    sp.run([rescue],check=True)
    sim = root / "field_sim.exe"
    sp.run(cc + [here/"field_sim.c", "-o", sim], check=True)
    sp.run([sim],check=True)
    relief = root / "relief.exe"
    sp.run(cc + [here/"relief_tests.c", "-o", relief], check=True)
    sp.run([relief],check=True)
    (here/"sample.csv").write_bytes(report)
    data = {}
    for row in csv.reader(report.decode("ascii").splitlines()[1:]):
        data.setdefault(row[0], {})[row[1]] = list(map(int,row[2:]))
    page = (here/"preview.template").read_text(encoding="utf-8")
    (here/"交战模拟.html").write_text(page.replace("__DATA__",json.dumps(data)),encoding="utf-8")
    if args.src:
        stage = root / "stage"
        sp.run([sys.executable, here/"prepare.py", args.src, stage], check=True)
        mock = root / "mock.exe"
        sp.run(cc + ["-I", stage, here/"scenarios.c", "-o", mock], check=True)
        sp.run([mock], check=True)
        layer = root / "layer.exe"
        paths=stage/"path_tests.exe"
        sp.run(cc + ["-I",stage,here/"path_tests.c",stage/"nav.c","-o",paths],check=True)
        sp.run([paths],check=True)
        pool=stage/"pool_tests.exe"
        sp.run(cc + ["-I",stage,here/"pool_tests.c",stage/"nav.c","-o",pool],check=True)
        for workers in ("0","1","4"):
            sp.run([pool],env=dict(os.environ,BF4_AI_WORKERS=workers),timeout=20,check=True)
        sp.run(cc + ["-I",stage,here/"layer_tests.c",stage/"nav.c","-o",layer],check=True)
        sp.run([layer],check=True)
        shore = root / "shore.exe"
        sp.run(cc + ["-I",stage,here/"shore_tests.c","-o",shore],check=True)
        sp.run([shore],check=True)
        sp.run(cc + ["-shared", stage/"core.c", stage/"chat.c", stage/"nav.c", "-lws2_32",
                      "-o", stage/"BotModCore.test.dll"], check=True)
        print("Integration linked successfully. Test DLL not loaded.")
