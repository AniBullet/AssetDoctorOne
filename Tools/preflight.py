#!/usr/bin/env python3
"""Release pre-flight for an Unreal Engine code plugin headed to Fab. No engine needed.

    python Tools/preflight.py                      check the plugin source tree
    python Tools/preflight.py --zips Packages/Release   also check the packaged zips
    python Tools/preflight.py --strict             conventions (copyright notice on every source file) fail instead of being noted

Checks what Fab's upload scan and review look at (see docs/RELEASING.md for the source of each rule),
plus the mistakes that are easy to make when cutting a release. Exit code 1 when anything fails.
"""
import argparse
import json
import re
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE_EXTENSIONS = {".h", ".cpp", ".cs", ".inl"}
BUILD_OUTPUT = {"Binaries", "Intermediate", "Saved", "DerivedDataCache", ".vs"}
MAX_PATH_IN_PLUGIN = 170  # leaves room for the user's project path under the Windows 260 limit

problems = []
notes = []
strict = False


def fail(message):
    problems.append(message)


def convention(message):
    """Not in Fab's published requirements, but reviewers have asked for it: a failure only with --strict."""
    (problems if strict else notes).append(message)


def find_plugin():
    found = sorted(ROOT.glob("*/*.uplugin"))
    if len(found) != 1:
        sys.exit(f"expected exactly one <Plugin>/<Plugin>.uplugin under {ROOT}, found {len(found)}")
    return found[0]


def check_descriptor(descriptor, where, packaged):
    for key in ("FileVersion", "Version", "VersionName", "FriendlyName", "Description", "Category", "CreatedBy", "Modules"):
        if key not in descriptor or descriptor[key] in ("", None, []):
            fail(f"{where}: missing \"{key}\"")
    if not isinstance(descriptor.get("Version"), int):
        fail(f"{where}: \"Version\" must be an integer")
    if not re.fullmatch(r"\d+(\.\d+){1,2}", str(descriptor.get("VersionName", ""))):
        fail(f"{where}: \"VersionName\" should look like 1.2 or 1.2.3")
    for module in descriptor.get("Modules", []):
        name = module.get("Name", "?")
        # Without an allow list the plugin claims every platform, and Fab's build fails on the ones it cannot compile for.
        if not module.get("PlatformAllowList") and not module.get("WhitelistPlatforms"):
            fail(f"{where}: module {name} has no PlatformAllowList")
        if module.get("Type") not in ("Editor", "Runtime", "Developer", "UncookedOnly", "EditorNoCommandlet", "RuntimeNoCommandlet", "RuntimeAndProgram", "DeveloperTool"):
            fail(f"{where}: module {name} has an unusual Type \"{module.get('Type')}\"")
    if packaged:
        if "EngineVersion" in descriptor and not re.fullmatch(r"\d+\.\d+\.\d+", str(descriptor["EngineVersion"])):
            fail(f"{where}: \"EngineVersion\" should look like 5.7.0")
    elif "EngineVersion" in descriptor:
        fail(f"{where}: \"EngineVersion\" belongs in the packaged zips only; the packaging script adds it")
    if not descriptor.get("MarketplaceURL") and not descriptor.get("FabURL"):
        notes.append(f"{where}: no MarketplaceURL / FabURL yet (fill it in after the first Fab listing)")


SKILL_NAME = "asset-doctor"
SKILL_MAX_LINES = 60     # the entry file is read in full by every agent that picks the skill up
SKILL_MAX_RULE_IDS = 6   # the standards catalog comes from the tool; a few ids as examples are fine, a list is a copy


def check_skill(plugin_dir):
    """The agent skill shipped in <Plugin>/Skills: a short entry file, references it links, and nothing in it that the code does not have."""
    folder = plugin_dir / "Skills" / SKILL_NAME
    entry = folder / "SKILL.md"
    if not entry.is_file():
        fail(f"skill: {entry.relative_to(plugin_dir.parent).as_posix()} is missing")
        return
    text = entry.read_text(encoding="utf-8")
    front = re.match(r"---\r?\n(.*?)\r?\n---\r?\n", text, re.S)
    fields = dict(re.findall(r"(?m)^(\w+):\s*(.+?)\s*$", front.group(1))) if front else {}
    if fields.get("name") != SKILL_NAME:
        fail(f"skill: SKILL.md front matter needs name: {SKILL_NAME}")
    if not fields.get("description"):
        fail("skill: SKILL.md front matter needs a description (when to use the skill)")
    lines = len(text.splitlines())
    if lines > SKILL_MAX_LINES:
        fail(f"skill: SKILL.md has {lines} lines, keep it under {SKILL_MAX_LINES} and move detail into references/")

    # Every link points at a file, every reference is linked from the entry file.
    linked = set(re.findall(r"\]\((references/[A-Za-z0-9_./\-]+)\)", text))
    for target in sorted(linked):
        if not (folder / target).is_file():
            fail(f"skill: SKILL.md links {target}, which does not exist")
    references = sorted((folder / "references").glob("*")) if (folder / "references").is_dir() else []
    for reference in references:
        if f"references/{reference.name}" not in linked:
            fail(f"skill: references/{reference.name} is not linked from SKILL.md, so no agent would find it")

    # The catalog is the tool's output: no list of rules in the documents.
    combined = "\n".join(path.read_text(encoding="utf-8") for path in sorted(folder.rglob("*")) if path.is_file())
    module = plugin_dir / "Source" / plugin_dir.name
    standards = module / "Private" / "Core" / "Standards.h"
    if standards.is_file():
        rule_ids = set(re.findall(r'\{ "([A-Z][A-Za-z]+\.[A-Za-z]+)", \d+,', standards.read_text(encoding="utf-8")))
        mentioned = sorted(rule_id for rule_id in rule_ids if re.search(rf"\b{re.escape(rule_id)}\b", combined))
        if len(mentioned) > SKILL_MAX_RULE_IDS:
            fail(f"skill: the documents name {len(mentioned)} rule ids ({', '.join(mentioned)}); the catalog comes from -ListStandards, do not copy it here")

    # Every command the documents name exists in the code.
    commandlet = (module / "Private" / "AssetDoctorCommandlet.cpp").read_text(encoding="utf-8")
    library = (module / "Public" / "AssetDoctorLibrary.h").read_text(encoding="utf-8")
    mcp = (module / "Private" / "AssetDoctorMcp.cpp").read_text(encoding="utf-8")
    for flag in sorted(set(re.findall(r"(?<![\w-])-([A-Z][A-Za-z]+)(?=[=\s`,.)\[]|$)", combined))):  # engine flags are lower case
        if f'"{flag}"' not in commandlet:
            fail(f"skill: the documents name the command line option -{flag}, which AssetDoctorCommandlet.cpp does not read")
    for name in sorted(set(re.findall(r"AssetDoctorLibrary\.(\w+)", combined))):
        pascal = "".join(part.capitalize() for part in name.split("_"))
        if not re.search(rf"\bstatic\b[^;(]*\b{pascal}\(", library):
            fail(f"skill: the documents call AssetDoctorLibrary.{name}, which AssetDoctorLibrary.h does not have")
    for tool in sorted(set(re.findall(r"\basset_doctor_\w+", combined))):
        if f'TEXT("{tool}")' not in mcp:
            fail(f"skill: the documents name the MCP tool {tool}, which AssetDoctorMcp.cpp does not register")


def check_source_tree(uplugin):
    plugin_dir = uplugin.parent
    name = uplugin.stem
    try:
        descriptor = json.loads(uplugin.read_text(encoding="utf-8-sig"))
    except (ValueError, UnicodeDecodeError) as error:
        fail(f"{uplugin.name}: not valid UTF-8 JSON ({error})")
        return None
    check_descriptor(descriptor, uplugin.name, packaged=False)

    for module in descriptor.get("Modules", []):
        module_name = module.get("Name", "")
        if not (plugin_dir / "Source" / module_name / f"{module_name}.Build.cs").is_file():
            fail(f"module {module_name}: Source/{module_name}/{module_name}.Build.cs not found")

    for required in ("Source", "Config", "Resources/Icon128.png"):
        if not (plugin_dir / required).exists():
            fail(f"{name}/{required} is missing")
    if not (plugin_dir / "Config" / "FilterPlugin.ini").is_file():
        notes.append("no Config/FilterPlugin.ini: extra folders (Config, docs) will not ship in engine-packaged builds")

    check_skill(plugin_dir)

    copyright_line = None
    for path in sorted(plugin_dir.rglob("*")):
        relative = path.relative_to(plugin_dir.parent).as_posix()
        if any(part in BUILD_OUTPUT for part in path.parts):
            fail(f"build output in the source tree: {relative}")
            continue
        if not path.is_file():
            continue
        if len(relative) > MAX_PATH_IN_PLUGIN:
            fail(f"path longer than {MAX_PATH_IN_PLUGIN} characters: {relative}")
        if not re.fullmatch(r"[A-Za-z0-9_./\-]+", relative):
            fail(f"file and folder names must be English letters, digits, _ . - only: {relative}")
        if path.suffix not in SOURCE_EXTENSIONS:
            continue
        try:
            text = path.read_text(encoding="utf-8-sig")
        except UnicodeDecodeError:
            fail(f"not valid UTF-8: {relative}")
            continue
        first = text.lstrip().splitlines()[0] if text.strip() else ""
        # Every source file must open with the copyright notice; shared test tables (.inl) are included into one that does.
        if path.suffix != ".inl":
            if not re.match(r"//\s*Copyright", first):
                convention(f"no copyright notice on the first line: {relative}")
            elif copyright_line is None:
                copyright_line = first
            elif first != copyright_line:
                convention(f"copyright notice differs from the other files: {relative}")
        # Mistakes a compiler would catch, found here without one. FString::Printf and UE_LOG only take a literal
        # format: "Printf(bChinese ? TEXT(...) : TEXT(...), ...)" does not compile.
        for match in re.finditer(r"\bPrintf\((?!\s*TEXT\()|\bUE_LOG\([^,()]+,[^,()]+,(?!\s*TEXT\()", text):
            fail(f"Printf / UE_LOG need a TEXT(\"...\") literal as their format: {relative}:{text.count(chr(10), 0, match.start()) + 1}")
        # Tr(English, Chinese): both languages must use the same {0} {1} placeholders, or one of them shows a hole.
        literal = r'TEXT\("((?:[^"\\]|\\.)*)"\)'
        for match in re.finditer(r"\bTr\(\s*" + literal + r"\s*,\s*" + literal + r"\s*\)", text):
            if sorted(re.findall(r"\{\d\}", match.group(1))) != sorted(re.findall(r"\{\d\}", match.group(2))):
                fail(f"Tr(): the two languages use different placeholders: {relative}:{text.count(chr(10), 0, match.start()) + 1}")
        if "\t" not in text and path.suffix in (".h", ".cpp") and re.search(r"(?m)^ {4}\S", text):
            notes.append(f"indented with spaces, the rest uses tabs: {relative}")

    # Release notes live in CHANGELOG.md, or (older layout) in every docs/*.md that keeps a "### vX.Y" history.
    version = str(descriptor.get("VersionName", ""))
    heading = re.compile(rf"(?m)^### v{re.escape(version)}\b")
    changelog = ROOT / "CHANGELOG.md"
    histories = [changelog] if changelog.is_file() else [
        path for path in sorted((ROOT / "docs").glob("*.md")) if re.search(r"(?m)^### v\d", path.read_text(encoding="utf-8"))]
    if not histories:
        fail("no release notes found: expected CHANGELOG.md or a \"### vX.Y\" history under docs/")
    for path in histories:
        if not heading.search(path.read_text(encoding="utf-8")):
            fail(f"{path.relative_to(ROOT).as_posix()} has no \"### v{version}\" section")
    return descriptor


def check_zip(path, name, version_name):
    with zipfile.ZipFile(path) as archive:
        if archive.testzip() is not None:
            fail(f"{path.name}: corrupt")
            return
        entries = [entry.replace("\\", "/") for entry in archive.namelist()]
        tops = {entry.split("/")[0] for entry in entries}
        if tops != {name}:
            fail(f"{path.name}: must contain exactly one top folder named {name}, found {sorted(tops)}")
            return
        # Fab: "All Code Plugin products must contain: .uplugin file, Source, Content and Config directories."
        for required in (f"{name}/{name}.uplugin", f"{name}/Source/", f"{name}/Config/", f"{name}/Content/", f"{name}/Skills/{SKILL_NAME}/SKILL.md"):
            if not any(entry == required or entry.startswith(required) for entry in entries):
                fail(f"{path.name}: {required} is missing")
        for entry in entries:
            if any(part in BUILD_OUTPUT for part in entry.split("/")):
                fail(f"{path.name}: build output inside the zip: {entry}")
                break
        try:
            descriptor = json.loads(archive.read(f"{name}/{name}.uplugin").decode("utf-8-sig"))
        except (KeyError, ValueError, UnicodeDecodeError) as error:
            fail(f"{path.name}: cannot read the .uplugin ({error})")
            return
        check_descriptor(descriptor, path.name, packaged=True)
        if str(descriptor.get("VersionName")) != version_name:
            fail(f"{path.name}: VersionName {descriptor.get('VersionName')} differs from the source tree ({version_name})")
        match = re.search(r"UE(\d+\.\d+)\.zip$", path.name)
        if match and not str(descriptor.get("EngineVersion", "")).startswith(match.group(1) + "."):
            fail(f"{path.name}: EngineVersion is {descriptor.get('EngineVersion')}, the file name says {match.group(1)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--zips", help="folder with the packaged zips to check as well")
    parser.add_argument("--strict", action="store_true", help="treat convention notes as failures")
    arguments = parser.parse_args()
    global strict
    strict = arguments.strict

    uplugin = find_plugin()
    descriptor = check_source_tree(uplugin)

    if arguments.zips and descriptor:
        zips = sorted(Path(arguments.zips).glob("*.zip"))
        if not zips:
            fail(f"no zips in {arguments.zips}")
        for path in zips:
            check_zip(path, uplugin.stem, str(descriptor.get("VersionName")))
        print(f"checked {len(zips)} zip(s)")

    for note in notes:
        print(f"note  {note}")
    for problem in problems:
        print(f"FAIL  {problem}")
    print("Pre-flight passed" if not problems else f"{len(problems)} problem(s)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
