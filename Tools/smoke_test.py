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
import os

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


def profile_path():
    config = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_config_dir())
    return os.path.join(config, "AssetDoctorOne", "Profile.json")


def issues_of(report, rule):
    return [issue for issue in report["issues"] if issue["rule"] == rule]


def severity_of(report, rule, asset):
    for issue in issues_of(report, rule):
        if (issue.get("asset") or issue.get("folder")) == asset:
            return issue["severity"]
    return None


def profile_checks(expect, library):
    """The profile file in Config/AssetDoctorOne decides what the scan runs. Runs between the scan and the fix of run()."""
    path = profile_path()
    saved = None
    if os.path.exists(path):  # the project's own profile: put it back afterwards
        with open(path, "rb") as handle:
            saved = handle.read()
        os.remove(path)

    def write(text):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(text)

    third = ROOT + "/Third"
    make("thing", third, unreal.Material, unreal.MaterialFactoryNew())  # no prefix, in the folder the profile switches Naming off for
    library.save_directory(third)
    try:
        # no file: the defaults, and the report does not mention a profile
        report, found = scan()
        expect("profile" not in report, "no profile file: the report has no profile section")
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/rock") == "warning", "no profile file: Naming.Affix is a warning")
        expect(third + "/thing" in found.get("Naming.Affix", []), "no profile file: Naming.Affix fires in the Third folder")
        expect(ROOT + "/lowercase" in found.get("Folder.Casing", []), "no profile file: Folder.Casing fires")
        expect(severity_of(report, "Folder.Empty", ROOT + "/Empty") == "info", "no profile file: Folder.Empty is an info")

        # a folder override (deeper wins), a rule switched off, severities changed
        write(json.dumps({
            "version": 1,
            "entries": [
                {"standard": "Naming", "rules": {"Naming.Affix": "error"}},
                {"standard": "Naming", "folders": [third], "enabled": False},
                {"standard": "Folder", "rules": {"Folder.Casing": "off", "Folder.Empty": "error"}},
            ],
            "excludedFolders": ["/Game/Developers", "/Game/L10N"],
        }, indent=2))
        report, found = scan()
        profile = report.get("profile", {})
        expect(profile.get("file", "").replace("\\", "/").endswith("AssetDoctorOne/Profile.json"), "profile file: the report names the file")
        expect(profile.get("problems") == [] and not profile.get("unreadable"), "profile file: a valid file has no problems (got %s)" % profile.get("problems"))
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/rock") == "error", "profile file: Naming.Affix is raised to error")
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/Enemy") == "error", "profile file: ... for the Blueprint too")
        expect(not any(third + "/thing" in assets for assets in found.values()), "profile file: Naming is off in the Third folder (deeper entry wins)")
        expect(severity_of(report, "Naming.Separators", ROOT + "/Env/M_wall-old") == "warning", "profile file: rules the entry does not mention keep their level")
        expect(ROOT + "/lowercase" not in found.get("Folder.Casing", []), "profile file: Folder.Casing is switched off")
        expect(severity_of(report, "Folder.Empty", ROOT + "/Empty") == "error", "profile file: Folder.Empty is raised to error")
        by_severity = {"error": 0, "warning": 0, "info": 0}
        for issue in report["issues"]:
            by_severity[issue["severity"]] += 1
        expect(report.get("errors") == by_severity["error"] and report.get("warnings") == by_severity["warning"],
               "profile file: the summary counts use the profile's levels (errors %s, warnings %s, expected %s)" % (report.get("errors"), report.get("warnings"), by_severity))

        # something the plugin does not understand is reported, the rest of the file still applies
        write(json.dumps({
            "version": 1,
            "colour": "red",
            "entries": [
                {"standard": "Naming", "rules": {"Naming.Affix": "error"}},
                {"standard": "Texture", "params": {"maxSzie": 4096}},
                {"standard": "Folder", "rules": {"Folder.Casing": "fatal"}},
            ],
        }))
        report, found = scan()
        profile = report.get("profile", {})
        problems = " | ".join(profile.get("problems", []))
        expect(len(profile.get("problems", [])) == 3, "unknown fields: 3 problems are reported (got %s)" % problems)
        expect("colour" in problems and "maxSzie" in problems and "Folder.Casing" in problems, "unknown fields: each problem names its field (got %s)" % problems)
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/rock") == "error", "unknown fields: the valid part of the file still applies")
        expect(ROOT + "/lowercase" in found.get("Folder.Casing", []), "unknown fields: an invalid level is the default, not a silent off")

        # a file that is not JSON: reported, and the scan runs as if there was none
        write('{ "version": 1, "entries": [ ')
        report, found = scan()
        profile = report.get("profile", {})
        expect(profile.get("unreadable") is True and len(profile.get("problems", [])) == 1, "broken file: reported as unreadable")
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/rock") == "warning", "broken file: the scan runs on the defaults")

        # the file is gone: back to the defaults
        os.remove(path)
        report, found = scan()
        expect("profile" not in report, "file deleted: the report has no profile section")
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/rock") == "warning", "file deleted: back to the default severity")
        expect(third + "/thing" in found.get("Naming.Affix", []), "file deleted: Naming fires in the Third folder again")
        expect(ROOT + "/lowercase" in found.get("Folder.Casing", []), "file deleted: Folder.Casing fires again")
    finally:
        if os.path.exists(path):
            os.remove(path)
        if saved is not None:
            write_back = open(path, "wb")
            write_back.write(saved)
            write_back.close()
        library.delete_directory(third)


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

    # --- profile file: scoped overrides, rule off, severity, unknown fields, back to the default ---
    profile_checks(expect, library)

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
