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
import stat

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


ALL_STANDARDS = ["Naming", "Folder", "Location", "Texture", "StaticMesh", "Usage", "Blueprint", "Sound"]


def profile_write_checks(expect):
    """'Ignore' writes into the profile file, 'restore default' deletes it. Runs between the scan and the fix of run()."""
    path = profile_path()
    saved = None
    if os.path.exists(path):  # the project's own profile: put it back afterwards
        os.chmod(path, stat.S_IREAD | stat.S_IWRITE)
        with open(path, "rb") as handle:
            saved = handle.read()
        os.remove(path)
    ignore = unreal.AssetDoctorLibrary

    def write(text):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as handle:
            handle.write(text)

    def read():
        with open(path, encoding="utf-8") as handle:
            return json.load(handle)

    def raw():
        with open(path, "rb") as handle:
            return handle.read()

    rock = ROOT + "/Env/rock"
    old = ROOT + "/Env/M_wall-old"
    lower = ROOT + "/lowercase"
    try:
        ignore.restore_default_profile()
        report, found = scan()
        base = len(report["issues"])
        expect(not os.path.exists(path), "ignore: a project that changed nothing has no profile file")
        expect(rock in found.get("Naming.Affix", []) and old in found.get("Naming.Separators", []) and lower in found.get("Folder.Casing", []),
               "ignore: the three findings are there before they are ignored")

        # the first Ignore writes the whole profile
        expect(ignore.ignore_issue("Naming.Affix", rock) is True, "ignore: ignore_issue reports it is saved")
        expect(os.path.exists(path), "ignore: the first Ignore creates the profile file")
        data = read()
        expect(sorted(entry["standard"] for entry in data["entries"]) == sorted(ALL_STANDARDS), "ignore: the new file has an entry for every standard (got %s)" % [e["standard"] for e in data["entries"]])
        expect(data["ignoredIssues"] == ["Naming.Affix|" + rock], "ignore: the file holds the ignored issue (got %s)" % data["ignoredIssues"])
        expect(data["excludedFolders"] == ["/Game/Developers", "/Game/L10N"], "ignore: the built-in excluded folders are written out (got %s)" % data["excludedFolders"])
        expect(data["version"] == 1 and data["ignoredAssets"] == [], "ignore: version and the empty lists are written")
        report, found = scan()
        expect(rock not in found.get("Naming.Affix", []), "ignore: the ignored finding is gone")
        expect(len(report["issues"]) == base - 1, "ignore: only that finding is gone (%d -> %d)" % (base, len(report["issues"])))
        expect(report.get("profile", {}).get("problems") == [] and not report["profile"].get("unreadable"), "ignore: the written file reads back without a problem (got %s)" % report.get("profile"))
        expect(severity_of(report, "Naming.Affix", ROOT + "/Env/Enemy") == "warning", "ignore: the written default entries scan like the built-in ones")
        before = raw()
        expect(ignore.ignore_issue("Naming.Affix", rock) is True and raw() == before, "ignore: ignoring the same finding again changes nothing")

        # the second one adds one line to the file as it is
        expect(ignore.ignore_asset(old) is True, "ignore: ignore_asset reports it is saved")
        expect(ignore.exclude_folder(lower) is True, "ignore: exclude_folder reports it is saved")
        data = read()
        expect(data["ignoredAssets"] == [old], "ignore: the ignored asset is in the file (got %s)" % data["ignoredAssets"])
        expect(data["excludedFolders"] == ["/Game/Developers", "/Game/L10N", lower], "ignore: the excluded folder is appended (got %s)" % data["excludedFolders"])
        expect(data["ignoredIssues"] == ["Naming.Affix|" + rock], "ignore: earlier lines stay")
        report, found = scan()
        expect(not any(old in assets for assets in found.values()), "ignore: the ignored asset has no findings")
        expect(lower not in found.get("Folder.Casing", []), "ignore: the excluded folder has no findings")
        expect(len(report["issues"]) < base - 1, "ignore: the three ignores remove findings")

        # restore default
        expect(ignore.restore_default_profile() is True, "restore: restore_default_profile reports success")
        expect(not os.path.exists(path), "restore: the profile file is deleted")
        expect(not os.path.exists(os.path.dirname(path)), "restore: the empty Config/AssetDoctorOne folder is gone too")
        report, found = scan()
        expect(len(report["issues"]) == base and "profile" not in report, "restore: back to the defaults (%d findings, expected %d)" % (len(report["issues"]), base))
        expect(rock in found.get("Naming.Affix", []) and lower in found.get("Folder.Casing", []), "restore: the findings are back")
        expect(ignore.restore_default_profile() is True, "restore: restoring twice is fine")

        # a file the user wrote by hand: what the plugin does not know stays, the built-in excluded folders do not vanish
        write(json.dumps({"version": 1, "colour": "red",
                          "entries": [{"standard": "Naming", "flavour": 3, "rules": {"Naming.Affix": "error"}}]}, indent=2))
        expect(ignore.ignore_issue("Naming.Affix", rock) is True and ignore.exclude_folder(lower) is True, "hand-written: the changes are saved")
        data = read()
        expect(data.get("colour") == "red" and data["entries"] == [{"standard": "Naming", "flavour": 3, "rules": {"Naming.Affix": "error"}}],
               "hand-written: unknown fields and the entries are untouched (got %s)" % data.get("entries"))
        expect(list(data.keys())[:3] == ["version", "colour", "entries"], "hand-written: members keep their order (got %s)" % list(data.keys()))
        expect(data["excludedFolders"] == ["/Game/Developers", "/Game/L10N", lower], "hand-written: the built-in excluded folders are kept (got %s)" % data["excludedFolders"])
        report, found = scan()
        expect(rock not in found.get("Naming.Affix", []) and severity_of(report, "Naming.Affix", ROOT + "/Env/Enemy") == "error", "hand-written: the entry and the ignore both apply")
        ignore.restore_default_profile()

        # a file that cannot be written: the change holds for this session, and says so
        write(json.dumps({"version": 1}))
        os.chmod(path, stat.S_IREAD)
        before = raw()
        expect(ignore.ignore_issue("Naming.Affix", rock) is False, "read-only: ignore_issue reports it is not saved")
        expect(raw() == before, "read-only: the file is untouched")
        report, found = scan()
        expect(rock not in found.get("Naming.Affix", []), "read-only: the finding is ignored for this session")
        expect(ignore.restore_default_profile() is True and not os.path.exists(path), "read-only: restore deletes the file anyway")
        report, found = scan()
        expect(rock in found.get("Naming.Affix", []), "read-only: restore also drops the session's ignore")

        # a file that is not JSON is left alone
        write('{ "version": 1, ')
        before = raw()
        expect(ignore.ignore_asset(old) is False and raw() == before, "broken file: not saved, not touched")
        report, found = scan()
        expect(not any(old in assets for assets in found.values()), "broken file: ignored for this session")
        expect(ignore.restore_default_profile() is True, "broken file: restore deletes it")
        report, found = scan()
        expect(len(report["issues"]) == base, "broken file: back to the defaults (%d findings, expected %d)" % (len(report["issues"]), base))

        # a bad argument is refused
        expect(ignore.ignore_issue("No.Such.Rule", rock) is False and not os.path.exists(path), "arguments: an unknown rule id is refused")
    finally:
        if os.path.exists(path):
            os.chmod(path, stat.S_IREAD | stat.S_IWRITE)
        ignore.restore_default_profile()
        if saved is not None:
            write_back = open(path, "wb")
            write_back.write(saved)
            write_back.close()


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

    # --- "Ignore" writes the profile file, "restore default" deletes it ---
    profile_write_checks(expect)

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
