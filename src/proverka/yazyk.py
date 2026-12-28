"""Язык и страницы: открыть окно по-английски, снять каждую страницу и найти надписи без перевода. Ещё прогнать через словарь все надписи из исходников.
python yazyk.py программа фильм.mjpeg куда_снимки [ru|en]"""
import json, os, pathlib, re, subprocess, sys, time
from playwright.sync_api import sync_playwright
exe, film, O = map(pathlib.Path, sys.argv[1:4]); lang = (sys.argv + ["en"])[4] if len(sys.argv) > 4 else "en"; O.mkdir(exist_ok=True); home = O / "home"; subprocess.run(["rm", "-rf", home]); (home / "Ruka").mkdir(parents=True)
(home / "Ruka/nastroyki.json").write_text(json.dumps({"lang": lang, "camera8": "proba"}))
P = subprocess.Popen([exe], cwd=exe.parent, env={**os.environ, "LOCALAPPDATA": str(home), "RUKA_PROBA": str(film), "RUKA_BEZ_OKNA": "1", "RUKA_KURSOR": str(O / "kur.txt"), "RUKA_OKOSHKO": str(O / "okoshko.txt")}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
# надписи, которые программа складывает из нескольких: каждая часть в словаре есть, а вместе раньше оставались русскими
JOINED = ["Настройки подобраны под твою руку и уже работают. Хуже всего: правый щелчок, держать правую. Покажи эти жесты чётче и ближе к камере или пройди ещё раз.", "Обычные настройки подошли, менять ничего не пришлось. Хуже всего: прокрутка. Покажи эти жесты чётче и ближе к камере или пройди ещё раз.", "Взгляд пока не будет трогать курсор. Сядь ближе, добавь света спереди и попробуй ещё раз. Голова почти не двигалась, поэтому при поворотах взгляд будет ошибаться."]
root = pathlib.Path(__file__).resolve().parent.parent
def words():                                                       # все русские надписи из окна и программы
    for s in JOINED: yield "вместе", s
    for f in ("app", "mesto", "scena", "kalibr"):
        for l in (root / f"web/{f}.js").read_text().splitlines():
            l = re.sub(r"(^|\s)//.*", "", l)
            for m in re.finditer(r"'([^'\n]*[а-яё][^'\n]*)'", l, re.I): yield f, m[1]
            for m in re.finditer(r"`([^`]*[а-яё][^`]*)`", l, re.I): yield f, re.sub(r"\$\{[^{}]*(\{[^{}]*\}[^{}]*)*\}", "7", m[1])
    for f in (root / "kod").glob("*.cpp"):
        for l in f.read_text().splitlines():
            if "say(" in l and "app.say(" not in l and "tell(" not in l: continue
            for m in re.finditer(r'"([^"]*[а-яё][^"]*)"', re.sub(r"\s//.*", "", l), re.I): yield f.stem, m[1]
SEE = """() => { const o = []; const w = document.createTreeWalker(document.body, 4); while (w.nextNode()) if (/[а-яё]/i.test(w.currentNode.data) && w.currentNode.parentNode.localName !== 'script') o.push(w.currentNode.data.trim()); for (const e of document.querySelectorAll('[aria-label]')) if (/[а-яё]/i.test(e.ariaLabel)) o.push(e.ariaLabel); return [...new Set(o)] }"""
try:
    with sync_playwright() as w:
        b = w.chromium.launch(executable_path="/usr/bin/google-chrome"); g = b.new_page(viewport=dict(width=1240, height=790))
        g.on("pageerror", lambda e: print("ОШИБКА", e)); left = set()
        for _ in range(40):
            try: g.goto("http://localhost:8761/"); break
            except Exception: time.sleep(.3)
        def snap(k): g.wait_for_timeout(700); g.screenshot(path=O / f"{lang}_{k}.png"); left.update(g.evaluate(SEE)); wide = g.evaluate("() => [...document.querySelectorAll('button,h1,h2,b,label')].filter(e => e.offsetParent && e.scrollWidth > e.clientWidth + 2 && getComputedStyle(e).display !== 'inline').map(e => e.textContent.trim())"); print(k, "не влезло:" if wide else "", *wide[:5])
        g.wait_for_timeout(1500); snap("rezhim"); g.click("#mode [data-mode=gaze]"); snap("kamera"); g.click("#cam-any:visible, #cam-go:enabled", timeout=20000); snap("ruka"); g.click("#r-skip"); snap("vzglyad"); g.click("#v-skip"); snap("obzor"); g.click("#modes [data-mode=gaze]"); snap("obzor2"); g.click("#switch"); snap("vedet")
        for i, k in (("n-gest", "zhesty"), ("n-gaze", "glaz"), ("n-set", "nastroyki")): g.click("#" + i); snap(k)
        g.evaluate("""() => {}"""); g.click("#n-gest"); g.click("#n-test"); snap("proverka"); g.click("#t-stop")
        if lang == "en":
            miss = [q for q in dict.fromkeys(words()) if g.evaluate("async s => { const m = await import('/yazyk.js'); return /[а-яё]/i.test(m.tr(s)) }", q[1])]
            print("остались русскими на страницах:", left); print("нет в словаре:"); [print("  ", *q) for q in miss]
        print("окошко:", (O / "okoshko.txt").read_text().strip()); b.close()
finally: P.terminate(); P.wait(5)
