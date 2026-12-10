# Copyright Bullet.S. MIT License.
#
# End-to-end smoke test, run INSIDE the Unreal Editor (needs the Python Editor Script Plugin):
#
#   Output Log > switch "Cmd" to "Python" > paste:
#       exec(open(r"D:/path/to/AssetDoctorOne/Tools/smoke_test.py", encoding="utf-8").read())
#   or:  Tools > Execute Python Script... and pick this file.
#
# It creates a few deliberately wrong assets under /Game/_AssetDoctorSmoke, scans them, checks that the
# expected rules fire, runs the one-click fix, checks the names again, then deletes the folder.
# Every line it prints starts with "[smoke]"; the last one says PASSED or FAILED. Paste that output into a bug report.

import json

import unreal

ROOT = "/Game/_AssetDoctorSmoke"
KEEP = False  # set True to keep the test assets and try the panel on them by hand


def log(message):
    unreal.log("[smoke] " + message)


def make(name, folder, asset_class, factory):
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, asset_class, factory)
    if asset is None:
        log("could not create %s/%s" % (folder, name))
    return asset


def scan():
    report = json.loads(unreal.AssetDoctorLibrary.scan_to_json([ROOT], False))
    found = {}
    for issue in report["issues"]:
        found.setdefault(issue["rule"], []).append(issue.get("asset") or issue.get("folder"))
    return report, found


def run():
    failures = []

    def expect(condition, what):
        log(("ok    " if condition else "FAIL  ") + what)
        if not condition:
            failures.append(what)

    library = unreal.EditorAssetLibrary
    if library.does_directory_exist(ROOT):
        library.delete_directory(ROOT)

    # --- wrong on purpose ---
    make("rock", ROOT + "/Env", unreal.Material, unreal.MaterialFactoryNew())                    # no prefix -> M_Rock
    make("M_wall-old", ROOT + "/Env", unreal.Material, unreal.MaterialFactoryNew())              # casing + separator -> M_Wall_Old
    blueprint_factory = unreal.BlueprintFactory()
    blueprint_factory.set_editor_property("parent_class", unreal.Actor)
    make("Enemy", ROOT + "/Env", unreal.Blueprint, blueprint_factory)                            # -> BP_Enemy
    make("M_Fine", ROOT + "/Env", unreal.Material, unreal.MaterialFactoryNew())                  # correct, must not be reported
    make("M_Thing", ROOT + "/lowercase", unreal.Material, unreal.MaterialFactoryNew())           # folder casing
    library.make_directory(ROOT + "/Empty")                                                      # empty folder
    library.save_directory(ROOT)

    # --- scan ---
    report, found = scan()
    log("scan: %d assets, %d issues, autoFixable=%s, byRule=%s" % (
        report.get("assets", -1), len(report["issues"]), report.get("autoFixable"), json.dumps(report.get("byRule", {}))))
    expect(report.get("tool") == "AssetDoctorOne", "report has the tool name")
    expect(report.get("assets") == 5, "5 assets were checked (got %s)" % report.get("assets"))
    expect(ROOT + "/Env/rock" in found.get("Naming.Affix", []), "Naming.Affix fires for 'rock'")
    expect(ROOT + "/Env/Enemy" in found.get("Naming.Affix", []), "Naming.Affix fires for the Blueprint 'Enemy'")
    expect(any(ROOT + "/Env/M_wall-old" in assets for assets in found.values()), "'M_wall-old' is reported")
    expect(not any(ROOT + "/Env/M_Fine" in assets for assets in found.values()), "'M_Fine' is not reported")
    expect(ROOT + "/lowercase" in found.get("Folder.Casing", []), "Folder.Casing fires for 'lowercase'")
    expect(ROOT + "/Empty" in found.get("Folder.Empty", []), "Folder.Empty fires for 'Empty'")

    suggestion = unreal.AssetDoctorLibrary.suggest_name(ROOT + "/Env/rock")
    expect(suggestion == "M_Rock", "suggest_name('rock') is 'M_Rock' (got '%s')" % suggestion)

    # --- fix ---
    changed = unreal.AssetDoctorLibrary.fix_all([ROOT])
    expect(changed == 4, "fix_all renamed 3 assets and deleted 1 empty folder (got %s)" % changed)
    expect(not library.does_directory_exist(ROOT + "/Empty"), "the empty folder is gone after the fix")
    for name in ("M_Rock", "M_Wall_Old", "BP_Enemy"):
        expect(library.does_asset_exist(ROOT + "/Env/" + name), "%s exists after the fix" % name)

    report, found = scan()
    naming_left = sum(len(found.get(rule, [])) for rule in ("Naming.Affix", "Naming.Casing", "Naming.Separators"))
    expect(naming_left == 0, "no naming issues left after the fix (got %d)" % naming_left)
    expect(report.get("redirectors", 0) == 0, "no redirectors left behind (got %s)" % report.get("redirectors"))

    if not KEEP:
        library.delete_directory(ROOT)

    log("FAILED: %d check(s), see the lines marked FAIL above" % len(failures) if failures else "PASSED")


run()
