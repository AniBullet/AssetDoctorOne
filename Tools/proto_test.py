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

    def nav(std):
        page.click(f'#nav [data-nav="{std}"]')

    def nav_text(std):
        return page.locator(f'#nav [data-nav="{std}"]').inner_text().replace("\n", " ")

    def json_text():
        return page.evaluate("JSON.stringify(profileJson(), null, 2)")

    def tab_texts():
        return page.eval_on_selector_all("#pane .tabs button", "els => els.map(e => e.innerText.trim())")

    # ---- page switch --------------------------------------------------------------------------
    check("rules page hidden at start", not vis("#rulesPage"))
    page.click("#rulesBtn")
    check("rules button opens the rules page", vis("#rulesPage") and not vis("#checkPage"))
    page.click("#tabCheck")
    check("check tab returns to results", vis("#checkPage") and not vis("#rulesPage"))
    page.click("#tabRules")
    check("rules tab opens the rules page", vis("#rulesPage"))

    # ---- the list of standards ----------------------------------------------------------------
    check("list has the 8 built-in standards plus excluded folders and more", n("#nav [data-nav]") == 10, n("#nav [data-nav]"))
    check("the first standard is selected at start", n("#nav .on") == 1 and "on" in (page.get_attribute('#nav [data-nav="Naming"]', "class") or "").split())
    check("the right pane starts with the standard's title and its enable box", vis("#pane h3") and n('#pane input[data-f="enabled"]') == 1)
    check("no custom input is shown at start", n("input[data-custom]") == 0)
    check("file state starts as default", page.get_attribute("#fileState", "data-state") == "default")
    check("the removed overview table, add-row button and collapse button are gone", n("#profileTable") == 0 and n("#addRowBtn") == 0 and n('[data-act="collapse"]') == 0)
    nav("Texture")
    check("selecting a standard shows only that standard", page.locator("#pane h3").inner_text() == "贴图" and n("#pane [data-rule]") == 5, page.locator("#pane h3").inner_text())
    check("texture row shows its rule count (suffix rule is off by default)", nav_text("Texture").replace(" ", "").endswith("4/5"), nav_text("Texture"))
    check("unreferenced rule is off by default so Usage shows 1/2", nav_text("Usage").replace(" ", "").endswith("1/2"), nav_text("Usage"))
    check("deep standards are marked in the list", "深度" in nav_text("Blueprint") and "深度" in nav_text("Sound") and "深度" not in nav_text("Texture"))
    check("exactly one standard is highlighted", n("#nav .on") == 1)
    check("the default scope tab is selected and a single-override link follows", tab_texts() == ["全部资产", "+ 单独设置"], tab_texts())
    check("parameters are a label column plus controls", n("#pane .grid .pl") == 2 and n("#pane .grid select") == 2)
    check("a rule row has a tick, a title and one severity dropdown", n("#pane .rule") == 5 and n("#pane .rule select") == 5)
    check("auto-fix and deep tags sit on the rule rows", n("#pane .rule .tag.fix") == 3 and n("#pane .rule .tag.deep") == 0)
    nav("Blueprint")
    check("deep rules carry a deep tag", n("#pane .rule .tag.deep") == 5, n("#pane .rule .tag.deep"))
    widths = page.eval_on_selector_all("#pane .rule select", "els => els.map(e => Math.round(e.getBoundingClientRect().width))")
    check("severity dropdowns share one width", len(set(widths)) == 1 and len(widths) == 5, widths)
    nav("Texture")
    widths = page.eval_on_selector_all("#pane .rule select", "els => els.map(e => Math.round(e.getBoundingClientRect().width))")
    check("an off rule's dropdown has the same width", len(set(widths)) == 1, widths)
    check("an off rule shows 关 and its dropdown is disabled", page.locator('select[data-sev="Texture.Suffix"]').is_disabled() and page.locator('select[data-sev="Texture.Suffix"]').evaluate("e => e.options[e.selectedIndex].text") == "关")
    check("the default severity is marked in the menu", "（默认）" in page.locator('select[data-sev="Texture.TooBig"]').evaluate("e => e.options[e.selectedIndex].text"))

    # ---- edit parameters and rules --------------------------------------------------------------
    page.select_option('select[data-param="maxSize"]', "4096")
    check("param dropdown changes the file", '"maxSize": 4096' in json_text(), json_text())
    check("editing marks the file as modified", page.get_attribute("#fileState", "data-state") == "custom")
    page.select_option('select[data-param="maxSize"]', "custom")
    check("custom option reveals an input", n('input[data-custom="maxSize"]') == 1)
    page.fill('input[data-custom="maxSize"]', "3000")
    check("custom value reaches the json", '"maxSize": 3000' in json_text())
    page.fill('input[data-custom="maxSize"]', "abc")
    check("a wrong custom value turns the box red", page.locator('input[data-custom="maxSize"]').evaluate("e => e.classList.contains('bad')"))
    page.select_option('select[data-param="maxSize"]', "2048")
    check("leaving custom hides the input", n('input[data-custom="maxSize"]') == 0)

    page.uncheck('input[data-rule="Texture.PowerOfTwo"]')
    check("unchecking a rule lowers the count in the list", nav_text("Texture").replace(" ", "").endswith("3/5"), nav_text("Texture"))
    check("off rule is written as off", '"Texture.PowerOfTwo": "off"' in json_text())
    check("severity of an off rule is disabled and says 关", page.locator('select[data-sev="Texture.PowerOfTwo"]').is_disabled() and page.locator('select[data-sev="Texture.PowerOfTwo"]').evaluate("e => e.options[e.selectedIndex].text") == "关")
    page.check('input[data-rule="Texture.PowerOfTwo"]')
    check("ticking it again brings its severity back", not page.locator('select[data-sev="Texture.PowerOfTwo"]').is_disabled())
    page.select_option('select[data-sev="Texture.TooBig"]', "error")
    check("severity dropdown writes an override", '"Texture.TooBig": "error"' in json_text())
    check("the level is coloured by its name", page.locator('select[data-sev="Texture.TooBig"]').evaluate("e => e.classList.contains('error')"))
    page.select_option('select[data-sev="Texture.TooBig"]', "warning")
    check("choosing the default severity drops the override", "Texture.TooBig" not in json_text())

    # ---- the enable box: params and rules stay, disabled -----------------------------------------
    page.uncheck('input[data-f="enabled"]')
    check("switching a standard off shows 关 in the list", nav_text("Texture").endswith("关"), nav_text("Texture"))
    check("params and rules stay visible but cannot be edited", n("#pane .rule") == 5 and page.locator("#pane fieldset.body").evaluate("e => e.disabled"))
    page.check('input[data-f="enabled"]')
    check("switching it on again enables them", not page.locator("#pane fieldset.body").evaluate("e => e.disabled") and nav_text("Texture").replace(" ", "").endswith("4/5"), nav_text("Texture"))

    # ---- an override: scope tabs ------------------------------------------------------------------
    check("the add strip is closed at start", not vis("#addPanel"))
    page.click("#addScopeBtn")
    check("the single-override link opens an inline strip", vis("#addPanel") and vis("#addScope") and page.locator("#addConfirm").is_disabled())
    page.click('#addPanel button[data-act="pickFolders"]')
    check("folder picker opens", vis("#picker") and n("#picker [data-pick]") >= 5)
    page.click('#picker [data-pick="/Game/UI"]')
    page.click("#pickerDone")
    page.click('#addPanel button[data-act="pickTypes"]')
    check("type picker opens", vis("#picker") and n("#picker [data-pick]") >= 5)
    page.click('#picker [data-pick="Texture2D"]')
    page.click("#pickerDone")
    check("the strip shows the chosen scope", n("#addScope .chip") == 2 and not page.locator("#addConfirm").is_disabled())
    check("nothing is added before the button", len(tab_texts()) == 2 and '"folders"' not in json_text())
    page.click("#addCancel")
    check("cancel closes the strip and adds nothing", not vis("#addPanel") and len(tab_texts()) == 2)
    page.click("#addScopeBtn")
    page.click('#addPanel button[data-act="pickFolders"]')
    page.click('#picker [data-pick="/Game/UI"]')
    page.click("#pickerDone")
    page.click('#addPanel button[data-act="pickTypes"]')
    page.click('#picker [data-pick="Texture2D"]')
    page.click("#pickerDone")
    page.click("#addConfirm")
    check("add makes a second tab and selects it", tab_texts() == ["全部资产", "/Game/UI · Texture2D", "+ 单独设置"] and page.locator("#pane .tabs button.on").inner_text() == "/Game/UI · Texture2D", tab_texts())
    check("the strip closes after adding", not vis("#addPanel"))
    check("the scope line shows the chips and the pickers", n("#pane .scope .chip") == 2 and n('#pane .scope [data-act="pickFolders"]') == 1)
    check("the new tab has a remove button at the bottom", n('#pane [data-act="removeEntry"]') == 1)
    page.uncheck('input[data-rule="Texture.PowerOfTwo"]')
    check("json now has a scoped texture entry", '"folders": [' in json_text() and '"/Game/UI"' in json_text() and '"Texture2D"' in json_text())
    page.select_option('select[data-param="maxSize"]', "2048")
    page.click('#pane .tabs button[data-tab=""]') if n('#pane .tabs button[data-tab=""]') else page.click("#pane .tabs button.tab >> nth=0")
    check("back on the first tab the base entry keeps its own settings", "Texture.PowerOfTwo" in json_text() and page.locator('input[data-rule="Texture.PowerOfTwo"]').is_checked(), json_text())
    check("the first tab has no scope line and no remove button", n("#pane .scope") == 0 and n('#pane [data-act="removeEntry"]') == 0)
    page.click("#pane .tabs button.tab >> nth=1")
    page.click('#pane [data-act="rmType"]')
    check("a chip can be removed from the scope line", n("#pane .scope .chip") == 1)
    page.click('#pane [data-act="removeEntry"]')
    check("an override can be removed", tab_texts() == ["全部资产", "+ 单独设置"] and page.locator("#pane .tabs button.on").inner_text() == "全部资产", tab_texts())
    nav("Naming")
    check("another standard starts on its own first tab", tab_texts() == ["全部资产", "+ 单独设置"])

    # ---- a standard without its base entry -------------------------------------------------------
    page.evaluate("profile.entries = profile.entries.filter(e => e.std !== 'Location'); renderRules()")
    nav("Location")
    check("a standard with no entry says it uses the built-in defaults", vis("#pane .nodef") and n("#pane .rule") == 0 and n('#pane input[data-f="enabled"]') == 0)
    check("it offers one button to add the entry", n("#addBase") == 1)
    page.click("#addBase")
    check("the button adds the base entry and shows its editor", n("#pane .rule") == 3 and n("#addBase") == 0)
    check("the list shows its rule count again", nav_text("Location").replace(" ", "").endswith("3/3"), nav_text("Location"))

    # ---- naming: custom scheme with project asset type ---------------------------------------
    nav("Naming")
    check("naming scheme has the two schemes plus custom",
          set(page.eval_on_selector_all('select[data-param="scheme"] option', "els => els.map(e => e.value)")) == {"epicAllar", "epic", "custom"})
    check("prefix table hidden until custom", n("#prefixTable") == 0)
    page.select_option('select[data-param="scheme"]', "custom")
    check("custom scheme starts as one summary line, the rules stay close", vis("#tableSummary") and n("#prefixTable") == 0 and n("#pane .rule") > 0, page.inner_text("#tableSummary"))
    page.click("#tableToggle")
    check("opening shows the prefix table under the scheme row", n("#prefixTable span[data-type]") >= 3 and n("#prefixTable input[data-suffix]") >= 3, n("#prefixTable span[data-type]"))
    total = n("#prefixTable .nrow")
    page.fill("#tableFilter", "texture")
    shown = page.eval_on_selector_all("#prefixTable .nrow", "els => els.filter(e => e.style.display !== 'none').length")
    check("the filter keeps only matching types and says how many", 0 < shown < total and str(shown) in page.inner_text("#tableCount"), (shown, total))
    check("the filter box keeps its focus while typing", page.evaluate("document.activeElement && document.activeElement.id") == "tableFilter")
    page.fill("#tableFilter", "zzzz")
    check("no match says so", vis("#tableNone"))
    page.fill("#tableFilter", "")
    check("clearing the filter shows every row again", page.eval_on_selector_all("#prefixTable .nrow", "els => els.filter(e => e.style.display !== 'none').length") == total)
    page.select_option("#newPrefixType", "MyGameDataAsset")
    page.fill("#newPrefixValue", "DA_")
    page.click("#addPrefixBtn")
    check("project data asset type gets a prefix row", n('#prefixTable span[data-type="MyGameDataAsset"]') == 1)
    check("prefix lands in json", '"MyGameDataAsset": "DA_"' in json_text())
    page.fill('input[data-suffix="MyGameDataAsset"]', "_Data")
    check("a suffix lands in json", '"suffix": "_Data"' in json_text())
    page.select_option('select[data-param="scheme"]', "epic")
    check("choosing a ready scheme hides the table again", n("#prefixTable") == 0)

    # ---- excluded folders ---------------------------------------------------------------------
    nav("_excluded")
    check("the excluded pane has a title, a hint and an add button", vis("#pane h3") and vis("#pane p") and vis("#pickExcludedBtn"))
    page.click("#pickExcludedBtn")
    page.click('#picker [data-pick="/Game/ThirdParty"]')
    page.click("#pickerDone")
    check("excluded folder chip appears and the list counts it", n('#excludedList [data-chip="/Game/ThirdParty"]') == 1 and nav_text("_excluded").endswith("1"), nav_text("_excluded"))
    check("excluded folder reaches json", '"excludedFolders"' in json_text() and "/Game/ThirdParty" in json_text())
    page.click('#excludedList [data-act="rmExcluded"]')
    check("an excluded folder can be removed", n("#excludedList [data-chip]") == 0)

    # ---- more ---------------------------------------------------------------------------------
    nav("_more")
    check("the more pane has the ignored counts and the priority text", vis("#ignoredNote") and vis("#priorityHint"))
    check("the json preview is folded until asked for", not vis("#jsonPreview"))
    page.click("#jsonTitle")
    check("the preview shows what would be saved", '"version": 1' in page.locator("#jsonPreview").inner_text() and '"maxSize"' in page.locator("#jsonPreview").inner_text())

    # ---- reset --------------------------------------------------------------------------------
    check("reset asks first", not vis("#resetConfirm"))
    page.click("#resetBtn")
    check("reset shows a confirmation", vis("#resetConfirm"))
    page.click("#resetNo")
    check("cancel keeps the changes", not vis("#resetConfirm") and page.get_attribute("#fileState", "data-state") == "custom")
    page.click("#resetBtn")
    page.click("#resetYes")
    check("reset restores the defaults", n("#nav [data-nav]") == 10 and page.get_attribute("#fileState", "data-state") == "default" and page.evaluate("profile.entries.length") == 8)
    check("reset goes back to the first standard", n('#nav .on[data-nav="Naming"]') == 1)
    nav("_excluded")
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
        """Every kind of control that has text: a custom table, the add strip, a picker."""
        nav("Naming")
        page.select_option('select[data-param="scheme"]', "custom")
        page.click("#addScopeBtn")
        page.click('#addPanel button[data-act="pickFolders"]')

    page.click("#langBtn")
    check("language switch sets the html lang", page.evaluate("document.documentElement.lang") == "en")
    texts = ""
    for std in [s["id"] for s in data] + ["_excluded", "_more"]:
        nav(std)
        texts += page.locator("#nav").inner_text() + page.locator("#pane").inner_text()
    open_everything()
    texts += page.locator("#rulesPage").inner_text() + page.locator("#picker").inner_text()
    check("english mode has no Chinese text on the rules page", not CJK.search(texts), CJK.findall(texts)[:10])
    check("english mode labels the tabs", "Rules" in page.locator("#tabRules").inner_text())
    page.click("#pickerCancel")
    page.click("#langBtn")
    check("switching back gives zh-CN", page.evaluate("document.documentElement.lang") == "zh-CN")
    page.reload()
    page.click("#rulesBtn")
    open_everything()
    bare = [t for t in page.eval_on_selector_all("#rulesPage button, #rulesPage h3, #rulesPage h4, #rulesPage summary",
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
