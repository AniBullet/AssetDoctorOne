#!/usr/bin/env python3
"""Click-through test for the UI prototype docs/design/ui-v2.html (Rules page).

Needs Python Playwright (`pip install playwright`) and an installed Edge or Chrome; it does not
download a browser. The browser is started with a debugging port and driven over CDP, so it also works
when Playwright's own bundled Chromium is missing.

    python Tools/proto_test.py            # exit 0 and "[proto] PASSED" when every check holds
    python Tools/proto_test.py --browser "C:/path/to/msedge.exe"

If no browser or no Playwright is found it prints "[proto] SKIPPED ..." and exits 0, so CI without a
browser is not blocked; use --require to turn that into a failure.
"""
import argparse
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PROTO = ROOT / "docs" / "design" / "ui-v2.html"
CJK = re.compile(r"[\u3400-\u9fff\uff00-\uffef]")

BROWSERS = [
    r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Microsoft\Edge\Application\msedge.exe",
    r"C:\Program Files\Google\Chrome\Application\chrome.exe",
    r"C:\Program Files (x86)\Google\Chrome\Application\chrome.exe",
    "/usr/bin/google-chrome", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/microsoft-edge",
    "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    "/Applications/Microsoft Edge.app/Contents/MacOS/Microsoft Edge",
]

failures = []


def check(name, ok, detail=""):
    print(("[proto] ok   " if ok else "[proto] FAIL ") + name + ("" if ok else (" :: " + str(detail))))
    if not ok:
        failures.append(name)


def find_browser(explicit):
    if explicit:
        return explicit if os.path.exists(explicit) else None
    for p in BROWSERS:
        if os.path.exists(p):
            return p
    for n in ("msedge", "chrome", "google-chrome", "chromium"):
        p = shutil.which(n)
        if p:
            return p
    return None


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def run(page):
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
    page.goto(PROTO.as_uri())
    page.wait_for_selector("#app")

    def vis(sel):
        return page.locator(sel).first.is_visible() if page.locator(sel).count() else False

    def n(sel):
        return page.locator(sel).count()

    def row_text(std):
        return page.locator(f'#profileTable tr[data-std="{std}"]').first.inner_text()

    def json_text():
        return page.locator("#jsonPreview").inner_text()

    # ---- page switch --------------------------------------------------------------------------
    check("rules page hidden at start", not vis("#rulesPage"))
    page.click("#rulesBtn")
    check("rules button opens the rules page", vis("#rulesPage") and not vis("#checkPage"))
    page.click("#tabCheck")
    check("check tab returns to results", vis("#checkPage") and not vis("#rulesPage"))
    page.click("#tabRules")
    check("rules tab opens the rules page", vis("#rulesPage"))

    # ---- overview -----------------------------------------------------------------------------
    check("overview has 4 columns (scope, standard, scheme/params, rules on)", n("#profileTable thead th") == 4, n("#profileTable thead th"))
    check("overview lists the 8 built-in standards", n("#profileTable tbody tr[data-std]") == 8, n("#profileTable tbody tr[data-std]"))
    check("no editor is open at start", n("#profileTable .editor") == 0)
    check("no custom input is shown at start", n("input[data-custom]") == 0)
    check("file state starts as default", page.get_attribute("#fileState", "data-state") == "default")
    check("texture row shows default max size and rule count (suffix rule is off by default)", "8192" in row_text("Texture") and "4/5" in row_text("Texture").replace(" ", ""), row_text("Texture"))
    check("unreferenced rule is off by default so Usage shows 1/2", "1/2" in row_text("Usage").replace(" ", ""), row_text("Usage"))
    check("priority hint is on the page", vis("#priorityHint"))

    # ---- expand and edit ----------------------------------------------------------------------
    page.click('#profileTable tr[data-std="Texture"]')
    check("click a row expands its editor", n("#profileTable .editor") == 1)
    page.click('#profileTable tr[data-std="Naming"]')
    check("only one editor open at a time", n("#profileTable .editor") == 1 and n('.editor select[data-param="scheme"]') == 1)
    page.click('#profileTable tr[data-std="Texture"]')

    page.select_option('select[data-param="maxSize"]', "4096")
    check("param dropdown changes the overview", "4096" in row_text("Texture"), row_text("Texture"))
    check("editing marks the file as modified", page.get_attribute("#fileState", "data-state") == "custom")
    check("json preview carries the param", '"maxSize": 4096' in json_text(), json_text())

    page.select_option('select[data-param="maxSize"]', "custom")
    check("custom option reveals an input", n('input[data-custom="maxSize"]') == 1)
    page.fill('input[data-custom="maxSize"]', "3000")
    check("custom value reaches overview and json", "3000" in row_text("Texture") and '"maxSize": 3000' in json_text())
    page.select_option('select[data-param="maxSize"]', "2048")
    check("leaving custom hides the input", n('input[data-custom="maxSize"]') == 0)

    page.uncheck('input[data-rule="Texture.PowerOfTwo"]')
    check("unchecking a rule lowers the on-count", "3/5" in row_text("Texture").replace(" ", ""), row_text("Texture"))
    check("off rule is written as off", '"Texture.PowerOfTwo": "off"' in json_text())
    check("severity of an off rule is disabled", page.locator('select[data-sev="Texture.PowerOfTwo"]').is_disabled())
    page.select_option('select[data-sev="Texture.TooBig"]', "error")
    check("severity dropdown writes an override", '"Texture.TooBig": "error"' in json_text())
    page.select_option('select[data-sev="Texture.TooBig"]', "warning")
    check("choosing the default severity drops the override", "Texture.TooBig" not in json_text())

    # ---- folder and type pickers --------------------------------------------------------------
    check("picker closed before use", not vis("#picker"))
    page.click('button[data-act="pickFolders"]')
    check("folder picker opens", vis("#picker") and n("#picker [data-pick]") >= 5)
    page.click('#picker [data-pick="/Game/Env"]')
    page.click("#pickerDone")
    check("picked folder shows in the scope column", "/Game/Env" in row_text("Texture"), row_text("Texture"))
    check("picker closes on done", not vis("#picker"))
    page.click('button[data-act="pickTypes"]')
    check("type picker opens", vis("#picker") and n("#picker [data-pick]") >= 5)
    page.click('#picker [data-pick="Texture2D"]')
    page.click("#pickerDone")
    check("json has folders and types", '"/Game/Env"' in json_text() and '"Texture2D"' in json_text())
    page.click('button[data-act="pickFolders"]')
    page.click('#picker [data-pick="/Game/Env"]')
    page.click("#pickerDone")
    page.click('button[data-act="pickTypes"]')
    page.click('#picker [data-pick="Texture2D"]')
    page.click("#pickerDone")
    check("empty selection means everything again", "/Game/Env" not in row_text("Texture"), row_text("Texture"))

    # ---- naming: custom scheme with project asset type ---------------------------------------
    page.click('#profileTable tr[data-std="Naming"]')
    check("naming scheme has the two schemes plus custom",
          set(page.eval_on_selector_all('select[data-param="scheme"] option', "els => els.map(e => e.value)")) == {"epicAllar", "epic", "custom"})
    check("prefix table hidden until custom", n("#prefixTable") == 0)
    page.select_option('select[data-param="scheme"]', "custom")
    check("custom scheme shows the prefix table", n("#prefixTable tbody tr[data-type]") >= 3, n("#prefixTable tbody tr[data-type]"))
    page.select_option("#newPrefixType", "MyGameDataAsset")
    page.fill("#newPrefixValue", "DA_")
    page.click("#addPrefixBtn")
    check("project data asset type gets a prefix row", n('#prefixTable tr[data-type="MyGameDataAsset"]') == 1)
    check("prefix lands in json", '"MyGameDataAsset": "DA_"' in json_text())
    page.select_option('select[data-param="scheme"]', "epic")
    check("choosing a ready scheme hides the table again", n("#prefixTable") == 0)
    check("scheme shows in the overview", "Epic" in row_text("Naming") and "Allar" not in row_text("Naming"), row_text("Naming"))

    # ---- add a row: standard first, then scope ------------------------------------------------
    page.click('#profileTable tr[data-std="Naming"]')  # collapse
    check("add panel closed at start", not vis("#addPanel"))
    page.click("#addRowBtn")
    check("add row opens step 1", vis("#addPanel") and vis("#addStandard") and not vis("#addScope"))
    check("next is disabled until a standard is chosen", page.locator("#addNext").is_disabled())
    page.select_option("#addStandard", "Texture")
    check("next enables after choosing", not page.locator("#addNext").is_disabled())
    page.click("#addNext")
    check("step 2 asks for the scope", vis("#addScope") and not vis("#addStandard"))
    page.click('#addScope button[data-act="pickFolders"]')
    page.click('#picker [data-pick="/Game/UI"]')
    page.click("#pickerDone")
    page.click("#addConfirm")
    check("new row appears", n("#profileTable tbody tr[data-std]") == 9, n("#profileTable tbody tr[data-std]"))
    check("new row carries the scope", "/Game/UI" in page.locator('#profileTable tr[data-std="Texture"]').nth(1).inner_text())
    check("new row opens in the editor", n("#profileTable .editor") == 1)
    check("add panel closes after adding", not vis("#addPanel"))
    page.uncheck('input[data-rule="Texture.PowerOfTwo"]')
    check("json now has a scoped texture entry", '"folders": [' in json_text() and '"/Game/UI"' in json_text())
    page.click('.editor button[data-act="removeEntry"]')
    check("an added row can be removed", n("#profileTable tbody tr[data-std]") == 8)

    # ---- excluded folders ---------------------------------------------------------------------
    page.click('button[data-act="pickExcluded"]')
    page.click('#picker [data-pick="/Game/ThirdParty"]')
    page.click("#pickerDone")
    check("excluded folder chip appears", n('#excludedList [data-chip="/Game/ThirdParty"]') == 1)
    check("excluded folder reaches json", '"excludedFolders"' in json_text() and "/Game/ThirdParty" in json_text())

    # ---- reset --------------------------------------------------------------------------------
    check("reset asks first", not vis("#resetConfirm"))
    page.click("#resetBtn")
    check("reset shows a confirmation", vis("#resetConfirm"))
    page.click("#resetNo")
    check("cancel keeps the changes", not vis("#resetConfirm") and "2048" in row_text("Texture"))
    page.click("#resetBtn")
    page.click("#resetYes")
    check("reset restores the default overview", "8192" in row_text("Texture") and n("#profileTable tbody tr[data-std]") == 8)
    check("reset returns the file state to default", page.get_attribute("#fileState", "data-state") == "default")
    check("reset clears the excluded folders", n("#excludedList [data-chip]") == 0)

    # ---- language -----------------------------------------------------------------------------
    data = page.evaluate("""() => STANDARDS.map(s => ({id: s.id, t: s.title, rules: s.rules.map(r => r.title), params: (s.params || []).map(p => [p.title].concat(p.options.map(o => o.label)))}))""")
    missing = []
    for s in data:
        for pair in [s["t"]] + s["rules"] + [x for p in s["params"] for x in p]:
            if not (isinstance(pair, list) and len(pair) == 2 and pair[0] and pair[1] and (CJK.search(pair[1]) or pair[0] == pair[1])):
                missing.append((s["id"], pair))
    check("every standard, rule, param and option has English text and Chinese text (or is a literal)", not missing, missing[:3])

    def open_everything():
        page.click('#profileTable tr[data-std="Naming"]')
        page.select_option('select[data-param="scheme"]', "custom")
        page.click("#addRowBtn")
        page.click('button[data-act="pickExcluded"]')

    page.click("#langBtn")
    check("language switch sets the html lang", page.evaluate("document.documentElement.lang") == "en")
    open_everything()
    text = page.locator("#rulesPage").inner_text() + page.locator("#picker").inner_text()
    check("english mode has no Chinese text on the rules page", not CJK.search(text), CJK.findall(text)[:10])
    check("english mode labels the tabs", "Rules" in page.locator("#tabRules").inner_text())
    page.click("#pickerDone")
    page.click("#langBtn")
    check("switching back gives zh-CN", page.evaluate("document.documentElement.lang") == "zh-CN")
    page.reload()
    page.click("#rulesBtn")
    open_everything()
    bare = [t for t in page.eval_on_selector_all("#rulesPage button, #rulesPage th, #rulesPage h3",
                                                  "els => els.map(e => e.innerText.trim())")
            if t and not CJK.search(t) and not re.fullmatch(r"[×✕▾▸▴✓+\-–… /0-9]+", t)]
    check("chinese mode has no untranslated buttons or headings", not bare, bare[:10])

    # ---- the results page still works ----------------------------------------------------------
    page.click("#pickerCancel")
    page.click("#tabCheck")
    page.click("#scanBtn")
    page.click('#scanMenu button[data-scope="/Game"]')
    check("results page still scans", n("#list .row") > 10)

    check("no script errors", not errors, errors[:3])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--browser")
    ap.add_argument("--require", action="store_true")
    args = ap.parse_args()

    def skip(why):
        print(f"[proto] SKIPPED: {why}")
        return 1 if args.require else 0

    try:
        from playwright.sync_api import sync_playwright
    except ImportError:
        return skip("python playwright is not installed (pip install playwright)")
    exe = find_browser(args.browser)
    if not exe:
        return skip("no Edge or Chrome found (use --browser)")

    port = free_port()
    profile = tempfile.mkdtemp(prefix="adproto")
    proc = subprocess.Popen([exe, "--headless=new", f"--remote-debugging-port={port}", f"--user-data-dir={profile}",
                             "--no-first-run", "--window-size=1280,1600", "about:blank"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with sync_playwright() as p:
            browser = None
            for _ in range(40):
                try:
                    browser = p.chromium.connect_over_cdp(f"http://127.0.0.1:{port}")
                    break
                except Exception:
                    time.sleep(0.5)
            if browser is None:
                return skip("could not connect to the browser")
            ctx = browser.contexts[0] if browser.contexts else browser.new_context()
            page = ctx.new_page()
            try:
                run(page)
            except Exception as e:  # a missing element is a failure of the prototype, not of the harness
                check("script ran to the end", False, repr(e)[:400])
            browser.close()
    finally:
        proc.kill()
        shutil.rmtree(profile, ignore_errors=True)

    if failures:
        print(f"[proto] FAILED: {len(failures)} check(s): " + "; ".join(failures))
        return 1
    print("[proto] PASSED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
