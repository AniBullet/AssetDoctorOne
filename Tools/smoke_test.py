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

import glob
import json
import os
import re
import shutil
import tempfile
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


def issue_set(report):
    """What a scan found, as comparable text: rule, asset or folder, severity."""
    return sorted("%s|%s|%s" % (issue["rule"], issue.get("asset") or issue.get("folder"), issue["severity"]) for issue in report["issues"])


def automation_checks(expect, library):
    """The automation entry points of the profile: the standards catalog, checking a profile file, scanning with another file."""
    api = unreal.AssetDoctorLibrary
    path = profile_path()
    saved = None
    if os.path.exists(path):  # the project's own profile: put it back afterwards
        with open(path, "rb") as handle:
            saved = handle.read()
        os.remove(path)
    folder = tempfile.mkdtemp(prefix="adoprofile")

    def write(name, text):
        target = os.path.join(folder, name)
        with open(target, "w", encoding="utf-8") as handle:
            handle.write(text)
        return target

    try:
        # --- the catalog comes from the standard descriptions ---
        catalog = json.loads(api.list_standards())
        standards = {item["id"]: item for item in catalog["standards"]}
        rules = {rule["id"]: rule for item in catalog["standards"] for rule in item["rules"]}
        expect(catalog.get("tool") == "AssetDoctorOne", "catalog: has the tool name")
        expect(sorted(standards) == sorted(["Naming", "Folder", "Location", "Texture", "StaticMesh", "Usage", "Blueprint", "Sound"]),
               "catalog: the eight standards (got %s)" % sorted(standards))
        expect(len(rules) == 26, "catalog: 26 rules (got %d)" % len(rules))
        expect(all(rule["title"]["en"] and rule["title"]["zh"] and rule["why"]["en"] and rule["why"]["zh"] for rule in rules.values()),
               "catalog: every rule has title and why in both languages")
        expect(all(param["title"]["en"] and param["title"]["zh"] and param["options"] and param["default"] is not None
                   for item in standards.values() for param in item["params"]),
               "catalog: every parameter has both titles, options and a default")
        max_size = [param for param in standards["Texture"]["params"] if param["id"] == "maxSize"][0]
        expect([option["value"] for option in max_size["options"]] == [2048, 4096, 8192] and max_size["default"] == 8192,
               "catalog: Texture.maxSize options and default (got %s)" % max_size["options"])
        expect(rules["Texture.Suffix"]["defaultLevel"] == "off" and rules["Naming.Affix"]["defaultLevel"] == "warning",
               "catalog: default levels")
        expect(catalog["profile"]["file"] == "Config/AssetDoctorOne/Profile.json", "catalog: names the profile file")

        # what the scan says (no profile file) is what the catalog says
        report, found = scan()
        expect(all(issue["severity"] == rules[issue["rule"]]["severity"] for issue in report["issues"]),
               "catalog: the severities of a scan without a profile file are the catalog's defaults")
        expect(set(report["byRule"]) <= set(rules), "catalog: every rule the scan reports is in the catalog")

        # --- checking a profile file ---
        result = json.loads(api.validate_profile(""))
        expect(result["valid"] is True and result["file"] == "" and result["problems"] == [], "validate: the project has no file, nothing to be wrong")
        good = write("good.json", json.dumps({
            "version": 1,
            "entries": [{"standard": "Texture", "params": {"maxSize": 4096}, "rules": {"Texture.PowerOfTwo": "off"}}],
        }))
        result = json.loads(api.validate_profile(good))
        expect(result["valid"] is True and result["entries"] == 1 and result["problems"] == [], "validate: a good file is valid (got %s)" % result)
        expect(os.path.normcase(os.path.normpath(result["file"])) == os.path.normcase(os.path.normpath(good)), "validate: names the file (got %s)" % result["file"])
        bad = write("bad.json", json.dumps({
            "version": 1,
            "colour": "red",
            "entries": [{"standard": "Texture", "params": {"maxSzie": 4096}}, {"standard": "Naming", "rules": {"Naming.Affix": "fatal"}}],
        }))
        result = json.loads(api.validate_profile(bad))
        paths = sorted(problem["path"] for problem in result["problems"])
        expect(result["valid"] is False and result["unreadable"] is False, "validate: a file with mistakes is not valid but readable")
        expect(paths == ["colour", "entries[0].params.maxSzie", "entries[1].rules.Naming.Affix"], "validate: every mistake is listed with its place (got %s)" % paths)
        expect(all(problem["message"]["en"] and problem["message"]["zh"] for problem in result["problems"]), "validate: every problem is explained in both languages")
        expect({problem["kind"] for problem in result["problems"]} == {"unknownField", "invalidValue"}, "validate: unknown names and bad values are told apart")
        result = json.loads(api.validate_profile(write("broken.json", '{ "version": 1, "entries": [ ')))
        expect(result["valid"] is False and result["unreadable"] is True and len(result["problems"]) == 1, "validate: a file that is not JSON is unreadable")
        missing = os.path.join(folder, "missing.json")
        result = json.loads(api.validate_profile(missing))
        expect(result["valid"] is False and result["unreadable"] is True, "validate: a missing file is unreadable")

        # --- scanning with another profile file gives what that file says; the project's own profile stays ---
        trial = write("trial.json", json.dumps({
            "version": 1,
            "entries": [
                {"standard": "Naming", "rules": {"Naming.Affix": "error"}},
                {"standard": "Folder", "rules": {"Folder.Casing": "off", "Folder.Empty": "error"}},
            ],
        }))
        normal = issue_set(scan()[0])
        trial_report = json.loads(api.scan_to_json_with_profile([ROOT], False, trial))
        expect(trial_report.get("profile", {}).get("problems") == [] and os.path.normcase(os.path.normpath(trial_report["profile"]["file"])) == os.path.normcase(os.path.normpath(trial)),
               "profile file argument: the report names the file it was scanned with")
        expect(issue_set(trial_report) != normal, "profile file argument: the result differs from the default scan")
        expect(not os.path.exists(path) and issue_set(scan()[0]) == normal, "profile file argument: the project is untouched, the next plain scan is as before")
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(trial, "rb") as source, open(path, "wb") as target:
            target.write(source.read())
        in_project = scan()[0]
        os.remove(path)
        expect(issue_set(trial_report) == issue_set(in_project),
               "profile file argument: the result is the same as with that file as the project's profile (%d vs %d issues)" % (len(trial_report["issues"]), len(in_project["issues"])))
        affix = [issue["severity"] for issue in trial_report["issues"] if issue["rule"] == "Naming.Affix"]
        expect(len(affix) > 0 and set(affix) == {"error"}, "profile file argument: its severities are in the report (got %s)" % affix)
        refused = json.loads(api.scan_to_json_with_profile([ROOT], False, missing))
        expect("error" in refused and "issues" not in refused and refused["profile"]["unreadable"] is True, "profile file argument: a missing file scans nothing and says why")
        same = json.loads(api.scan_to_json_with_profile([ROOT], False, ""))
        expect(issue_set(same) == normal, "profile file argument: an empty path is the project's own profile")

        # HTML report for people: written where asked, from the same scan
        html_target = os.path.join(folder, "sub", "report.html")
        html_path = api.scan_to_html([ROOT], False, html_target, trial)
        with open(html_path, encoding="utf-8-sig") as handle:
            html = handle.read()
        expect(os.path.normcase(os.path.normpath(html_path)) == os.path.normcase(os.path.normpath(html_target)) and html.startswith("<!DOCTYPE html>"),
               "html: scan_to_html writes the report where asked, folders created (got %s)" % html_path)
        default_html = api.scan_to_html([ROOT], False, "", "")
        expect(default_html.endswith(".html") and "AssetDoctorOne" in default_html and os.path.exists(default_html), "html: an empty path writes under Saved/AssetDoctorOne (got %s)" % default_html)
        expect(api.scan_to_html([ROOT], False, html_target, missing) == "", "html: an unusable profile file writes nothing")
        os.remove(default_html)

        # "Ignore" writes the project's own profile file, never the file a scan was given
        with open(trial, "rb") as handle:
            trial_bytes = handle.read()
        json.loads(api.scan_to_json_with_profile([ROOT], False, trial))
        rock = ROOT + "/Env/rock"
        expect(api.ignore_issue("Naming.Affix", rock) is True and os.path.exists(path), "profile file argument: ignore after it writes the project's profile file")
        with open(path, encoding="utf-8") as handle:
            written = json.load(handle)
        with open(trial, "rb") as handle:
            expect(handle.read() == trial_bytes, "profile file argument: the file the scan was given is untouched by ignore")
        expect(sorted(entry["standard"] for entry in written["entries"]) == sorted(ALL_STANDARDS)
               and not any(entry.get("rules") for entry in written["entries"] if entry["standard"] in ("Naming", "Folder")),
               "profile file argument: the project's new file holds the project's defaults, not the other file's rules (got %s)" % written["entries"])
        expect(written["ignoredIssues"] == ["Naming.Affix|" + rock], "profile file argument: and the ignored finding (got %s)" % written["ignoredIssues"])
        api.restore_default_profile()
    finally:
        if os.path.exists(path):
            os.remove(path)
        if saved is not None:
            with open(path, "wb") as handle:
                handle.write(saved)
        shutil.rmtree(folder, ignore_errors=True)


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


def legacy_ini_path():
    config = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_config_dir())
    return os.path.join(config, "DefaultAssetDoctorOne.ini")


def preferences_files():
    """The user's own editor settings of this project: where the two personal preferences live now."""
    saved = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
    return glob.glob(os.path.join(saved, "Config", "*", "EditorPerProjectUserSettings.ini"))


OLD_SECTION = "[/Script/AssetDoctorOne.AssetDoctorOneSettings]\n"


def migration_checks(expect, library):
    """A project with the old settings file and no profile file: scanned on the old values, migrated once, the old file only goes when asked. Runs between the scan and the fix of run()."""
    api = unreal.AssetDoctorLibrary
    profile = profile_path()
    ini = legacy_ini_path()
    kept = {}
    for name, file in (("profile", profile), ("ini", ini)):
        if os.path.exists(file):  # the project's own files: put them back afterwards
            os.chmod(file, stat.S_IREAD | stat.S_IWRITE)
            with open(file, "rb") as handle:
                kept[name] = handle.read()
            os.remove(file)
    preferences = {file: open(file, "rb").read() for file in preferences_files()}

    def write(file, text):
        os.makedirs(os.path.dirname(file), exist_ok=True)
        with open(file, "w", encoding="utf-8") as handle:
            handle.write(text)

    def read_profile():
        with open(profile, encoding="utf-8") as handle:
            return json.load(handle)

    rock = ROOT + "/Env/rock"
    lower = ROOT + "/lowercase"
    empty = ROOT + "/Empty"
    try:
        api.restore_default_profile()
        report, found = scan()
        base = issue_set(report)
        expect("legacyIni" not in report, "migration: no old file, no mention of one in the report")
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is False and result["failed"] is False and not os.path.exists(profile), "migration: nothing to migrate without an old file")

        # an old file that holds only what the defaults say: nothing to migrate, and it does not change the scan
        write(ini, OLD_SECTION + "MaxPathLength=140\nbCheckEmptyFolders=True\nMapsFolderName=Maps\n+DisallowedFolderNames=Assets\n+DisallowedFolderNames=Asset\n")
        report, found = scan()
        expect(issue_set(report) == base and "legacyIni" not in report, "migration: an old file that holds the defaults changes nothing")
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is False and not os.path.exists(profile), "migration: and writes no profile file")

        # the old file the way the editor writes it, with values that change the result
        old = (OLD_SECTION + "bFixRedirectorsAfterRename=False\nbNotifyOnNewAssets=False\n" + "MaxPathLength=30\nbCheckEmptyFolders=False\n"
               "+ExcludedFolders=(Path=\"/Game/Developers\")\n+ExcludedFolders=(Path=\"" + lower + "\")\n"
               "+IgnoredIssues=Naming.Affix|" + rock + "\n")
        write(ini, old)
        before, found = scan()
        expect(before.get("legacyIni", "").replace("\\", "/").endswith("Config/DefaultAssetDoctorOne.ini"), "migration: the report names the old file it ran on (got %s)" % before.get("legacyIni"))
        expect("profile" not in before and not os.path.exists(profile), "migration: nothing is written by a scan")
        expect(len(found.get("Location.PathTooLong", [])) > 0, "migration: before, the old path length limit is applied")
        expect(lower not in found.get("Folder.Casing", []) and empty not in found.get("Folder.Empty", []), "migration: before, the old excluded folder and the empty-folder switch are applied")
        expect(rock not in found.get("Naming.Affix", []), "migration: before, the old ignored issue is applied")

        # migrate
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is True and result["failed"] is False, "migration: the profile file is written (got %s)" % result)
        expect(os.path.exists(profile) and os.path.exists(ini), "migration: the old file is kept")
        after, found = scan()
        expect("legacyIni" not in after and after.get("profile", {}).get("problems") == [], "migration: after, the scan runs on the profile file with no problems")
        expect(issue_set(after) == issue_set(before), "migration: the same findings before and after (%d and %d)" % (len(issue_set(before)), len(issue_set(after))))
        expect(after["errors"] == before["errors"] and after["warnings"] == before["warnings"] and after["infos"] == before["infos"], "migration: and the same counts")
        data = read_profile()
        location = [entry for entry in data["entries"] if entry["standard"] == "Location"][0]
        expect(location["params"]["maxPathLength"] == 30, "migration: the path length is a parameter of the Location entry (got %s)" % location["params"])
        expect(data["excludedFolders"] == ["/Game/Developers", lower] and data["ignoredIssues"] == ["Naming.Affix|" + rock],
               "migration: excluded folders and ignored issues came across (got %s, %s)" % (data["excludedFolders"], data["ignoredIssues"]))
        with open(profile, encoding="utf-8") as handle:
            text = handle.read()
        expect("Redirector" not in text and "Notify" not in text, "migration: personal preferences are not in the shared file")
        files = preferences_files()
        mine = "".join(open(file, encoding="utf-8").read() for file in files)
        expect("bFixRedirectorsAfterRename=False" in mine and "bNotifyOnNewAssets=False" in mine, "migration: the personal preferences went to this user's editor settings (%s)" % files)
        with open(ini, encoding="utf-8") as handle:
            marked = handle.read()
        expect("MigratedToProfile=True" in marked and "MaxPathLength=30" in marked and "IgnoredIssues=Naming.Affix|" + rock in marked,
               "migration: the old file is marked as migrated and keeps its settings")

        # restoring the default with the old file kept: the built-in defaults, and the old file is not migrated again
        with open(profile, "rb") as handle:
            migrated_bytes = handle.read()
        expect(api.restore_default_profile() is True and not os.path.exists(profile) and os.path.exists(ini), "migration: restore default with the old file kept deletes only the profile file")
        report, found = scan()
        expect(issue_set(report) == base and "legacyIni" not in report, "migration: restore with the old file kept gives the built-in defaults (%d findings, expected %d)" % (len(issue_set(report)), len(base)))
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is False and result["failed"] is False and not os.path.exists(profile), "migration: a marked old file is not migrated again (got %s)" % result)
        write(profile, migrated_bytes.decode("utf-8"))

        # once: neither the file nor a changed old file migrates again
        before_bytes = open(profile, "rb").read()
        write(ini, old.replace("MaxPathLength=30", "MaxPathLength=20"))
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is False and open(profile, "rb").read() == before_bytes, "migration: it happens once, the profile file is not touched again")
        report, found = scan()
        expect(issue_set(report) == issue_set(after), "migration: and the old file no longer matters to the scan")

        # the old file goes only when asked
        expect(api.delete_legacy_settings() is True and not os.path.exists(ini), "migration: delete_legacy_settings deletes the old file")
        report, found = scan()
        expect(issue_set(report) == issue_set(after), "migration: the scan is the same without the old file")
        expect(api.delete_legacy_settings() is True, "migration: deleting twice is fine")

        # restoring the default does not bring the old values back
        api.restore_default_profile()
        report, found = scan()
        expect(issue_set(report) == base and "legacyIni" not in report, "migration: restore default goes to the built-in default (%d findings, expected %d)" % (len(issue_set(report)), len(base)))

        # a profile that cannot be written: the old values keep applying, and the report says so
        write(ini, old)
        blocker = os.path.dirname(profile)
        with open(blocker, "w") as handle:  # a file where the profile's folder should be
            handle.write("not a folder")
        result = json.loads(api.migrate_legacy_settings())
        expect(result["migrated"] is False and result["failed"] is True and os.path.exists(ini), "migration: a profile that cannot be written is reported as failed")
        report, found = scan()
        expect(issue_set(report) == issue_set(before) and "legacyIni" in report, "migration: the old values still apply then")
        os.remove(blocker)

        # a profile file that is not JSON: reported, and the built-in defaults apply, never the old file
        write(profile, '{ "version": 1, "entries": [ ')
        report, found = scan()
        expect(report.get("profile", {}).get("unreadable") is True and "legacyIni" not in report, "migration: a broken profile file is reported and the old file is not used instead")
        expect(issue_set(report) == base, "migration: the scan runs on the built-in defaults (%d findings, expected %d)" % (len(issue_set(report)), len(base)))
        expect(json.loads(api.migrate_legacy_settings())["migrated"] is False, "migration: a broken profile file is not overwritten by a migration")
        os.remove(profile)

        # a profile file wins over the old file, whatever the old file says
        write(profile, json.dumps({"version": 1}))
        report, found = scan()
        expect("legacyIni" not in report and rock in found.get("Naming.Affix", []), "migration: with a profile file, the old file is not read")
        expect(json.loads(api.migrate_legacy_settings())["migrated"] is False, "migration: and not migrated")

        # restore default while the old file was never marked: refused when it cannot be marked, else marked first
        os.chmod(ini, stat.S_IREAD)
        expect(api.restore_default_profile() is False and os.path.exists(profile), "restore: an old file that cannot be marked keeps the profile file (no silent comeback of old settings)")
        os.chmod(ini, stat.S_IREAD | stat.S_IWRITE)
        expect(api.restore_default_profile() is True and not os.path.exists(profile), "restore: then the profile file is deleted")
        with open(ini, encoding="utf-8") as handle:
            expect("MigratedToProfile=True" in handle.read(), "restore: the old file was marked before the profile file went")
        report, found = scan()
        expect(issue_set(report) == base and "legacyIni" not in report, "restore: the built-in defaults apply, not the old file (%d findings, expected %d)" % (len(issue_set(report)), len(base)))
    finally:
        blocker = os.path.dirname(profile)
        if os.path.isfile(blocker):
            os.remove(blocker)
        api.restore_default_profile()
        for file in (ini,):
            if os.path.exists(file):
                os.chmod(file, stat.S_IREAD | stat.S_IWRITE)
                os.remove(file)
        for name, file in (("profile", profile), ("ini", ini)):
            if name in kept:
                os.makedirs(os.path.dirname(file), exist_ok=True)
                with open(file, "wb") as handle:
                    handle.write(kept[name])
        # the preferences file as it was; the values in memory go back by console, they are all this test changed
        for file in preferences_files():
            if file not in preferences:
                os.remove(file)
        for file, content in preferences.items():
            with open(file, "wb") as handle:
                handle.write(content)
        world = unreal.EditorLevelLibrary.get_editor_world()
        for name in ("bFixRedirectorsAfterRename", "bNotifyOnNewAssets"):
            was_off = any((name + "=False") in content.decode("utf-8", "replace") for content in preferences.values())
            unreal.SystemLibrary.execute_console_command(world, "Set AssetDoctorOneSettings %s %s" % (name, "False" if was_off else "True"))


SKILL_ROOT = "/Game/_AssetDoctorSmokeSkill"


def skill_reference(name):
    """The text of references/<name> of the agent skill shipped with the plugin, or None when the plugin folder cannot be found."""
    bases = []
    if "__file__" in globals():
        bases.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "AssetDoctorOne"))
    for plugins in (unreal.Paths.project_plugins_dir(), unreal.Paths.engine_plugins_dir()):
        bases.append(os.path.join(unreal.Paths.convert_relative_path_to_full(plugins), "AssetDoctorOne"))
    for base in bases:
        path = os.path.join(base, "Skills", "asset-doctor", "references", name)
        if os.path.isfile(path):
            with open(path, encoding="utf-8") as handle:
                return handle.read().replace("\r\n", "\n")
    return None


def skill_checks(expect, library):
    """Follow references/profile.md of the agent skill on a sample project: its snippet and its example profile must work as written."""
    api = unreal.AssetDoctorLibrary
    text = skill_reference("profile.md")
    expect(text is not None, "skill: references/profile.md is shipped with the plugin")
    if text is None:
        return
    fences = re.findall(r"```(\w+)\n(.*?)```", text, re.S)
    snippets = [code for language, code in fences if language == "python" and "get_assets_by_path" in code]
    examples = [code for language, code in fences if language == "json" and "MAT_" in code]
    expect(len(snippets) == 1 and len(examples) == 1, "skill: profile.md has the prefix-count snippet and the MAT_ example (got %d, %d)" % (len(snippets), len(examples)))
    if len(snippets) != 1 or len(examples) != 1:
        return

    path = profile_path()
    saved = None
    if os.path.exists(path):
        with open(path, "rb") as handle:
            saved = handle.read()
        os.remove(path)
    if library.does_directory_exist(SKILL_ROOT):
        library.delete_directory(SKILL_ROOT)
    folder = tempfile.mkdtemp(prefix="adoskill")
    try:
        # a project that names its materials MAT_, plus a third-party folder it does not care about
        for name in ("MAT_Brick", "MAT_Wood", "MAT_Metal", "M_Stone"):
            make(name, SKILL_ROOT + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        make("rock", SKILL_ROOT + "/ThirdParty", unreal.Material, unreal.MaterialFactoryNew())
        blueprint_factory = unreal.BlueprintFactory()
        blueprint_factory.set_editor_property("parent_class", unreal.Actor)
        make("BP_Door", SKILL_ROOT + "/Materials", unreal.Blueprint, blueprint_factory)
        library.save_directory(SKILL_ROOT)

        def scan_with(profile_file):
            return json.loads(api.scan_to_json_with_profile([SKILL_ROOT], False, profile_file))

        def affix(report):
            return sorted(issue["asset"] for issue in report["issues"] if issue["rule"] == "Naming.Affix")

        # step 1: scan with the defaults and look at the prefixes (the document's own snippet)
        before = scan_with("")
        expect(affix(before) == [SKILL_ROOT + "/Materials/MAT_Brick", SKILL_ROOT + "/Materials/MAT_Metal", SKILL_ROOT + "/Materials/MAT_Wood",
                                 SKILL_ROOT + "/ThirdParty/rock"],
               "skill step 1: the default profile reports the MAT_ materials and the third-party one (got %s)" % affix(before))
        namespace = {}
        code = snippets[0].replace('"/Game"', '"%s"' % SKILL_ROOT)
        exec(code, namespace)
        counts = {key: number for key, number in namespace["count"].items()}
        material = "/Script/Engine.Material"
        expect(counts.get((material, "MAT_")) == 3 and counts.get((material, "M_")) == 1 and counts.get((material, "")) == 1,
               "skill step 1: the snippet counts the prefixes per class (got %s)" % counts)

        # step 2: the schemes come from the catalog
        scheme = [param for item in json.loads(api.list_standards())["standards"] if item["id"] == "Naming" for param in item["params"] if param["id"] == "scheme"][0]
        expect([option["value"] for option in scheme["options"]] == ["Epic", "EpicAllar"], "skill step 2: the catalog lists the naming schemes (got %s)" % scheme["options"])

        # step 3 and 4: the example of the document, as written (its folder pointed at the sample), is valid
        profile = os.path.join(folder, "Profile.json")
        with open(profile, "w", encoding="utf-8") as handle:
            handle.write(examples[0].replace("/Game/ThirdParty", SKILL_ROOT + "/ThirdParty"))
        check = json.loads(api.validate_profile(profile))
        expect(check["valid"] is True and check["entries"] == 2 and check["problems"] == [], "skill step 4: the example profile passes validation (got %s)" % check)

        # step 5: scan again and compare
        after = scan_with(profile)
        expect(affix(after) == [SKILL_ROOT + "/Materials/M_Stone"], "skill step 5: only the minority material is left (got %s)" % affix(after))
        stone = [issue for issue in after["issues"] if issue["rule"] == "Naming.Affix"]
        expect(stone and stone[0].get("suggestedName") == "MAT_Stone", "skill step 5: the minority material is told to follow the project's prefix (got %s)" % stone)
        others = lambda report: {rule: number for rule, number in report["byRule"].items() if rule != "Naming.Affix"}
        expect(others(before) == others(after), "skill step 5: no other rule changed (%s vs %s)" % (others(before), others(after)))

        # step 6: the file in the project is what the trial scan used
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(profile, "rb") as source, open(path, "wb") as target:
            target.write(source.read())
        in_project = json.loads(api.scan_to_json([SKILL_ROOT], False))
        expect(issue_set(in_project) == issue_set(after), "skill step 6: the project's own scan gives the trial result")
    finally:
        if os.path.exists(path):
            os.remove(path)
        if saved is not None:
            with open(path, "wb") as handle:
                handle.write(saved)
        shutil.rmtree(folder, ignore_errors=True)
        if library.does_directory_exist(SKILL_ROOT):
            library.delete_directory(SKILL_ROOT)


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

    # --- automation entry points: standards catalog, profile check, scan with another file ---
    automation_checks(expect, library)
    # --- the agent skill: follow its steps on a sample project ---
    skill_checks(expect, library)
    # --- "Ignore" writes the profile file, "restore default" deletes it ---
    profile_write_checks(expect)
    # --- the old project settings file: scanned on, migrated once, deleted only when asked ---
    migration_checks(expect, library)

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
