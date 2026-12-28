"""Обновление целиком на этом же компьютере: свой «GitHub», старая версия качает новую, проверяет и переходит в неё, потом возврат. И все беды по очереди.
python obnovlenie.py папка_программы(с AirMouse.exe для Linux) фильм.mjpeg куда"""
import functools, hashlib, http.server, json, os, pathlib, shutil, subprocess, sys, threading, time, urllib.request
src, film, O = map(pathlib.Path, sys.argv[1:4]); shutil.rmtree(O, ignore_errors=True); up = O / "programmy"; A = up / "AirMouse-17.0"; web = O / "github"; home = O / "home"; (home / "Ruka").mkdir(parents=True)
(home / "Ruka/nastroyki.json").write_text(json.dumps({"mysh.ready": True, "vz.mode": "hand", "camera8": "proba"}))
shutil.copytree(src, A, ignore=shutil.ignore_patterns("dannye", "oshibki")); (A / "dannye").mkdir(); (A / "dannye/moya.gz").write_text("калибровка"); (A / "adb").mkdir(exist_ok=True); (A / "adb/adb.exe").write_text("свой adb"); (A / "adb/AdbWinApi.dll").write_text("свой")
new = web / "abc123/program"; shutil.copytree(A, new, ignore=shutil.ignore_patterns("dannye", "adb.exe", "AdbWin*")); exe = (new / "AirMouse.exe").read_bytes(); print("мест с номером версии", exe.count(b"17.0\0")); (new / "AirMouse.exe").write_bytes(exe.replace(b"17.0\0", b"17.1\0")); (new / "web/Новая надпись.txt").write_text("да")
files = [{"path": str(f.relative_to(new)), "size": f.stat().st_size, "sha256": hashlib.sha256(f.read_bytes()).hexdigest()} for f in sorted(new.rglob("*")) if f.is_file()]
good = {"version": "17.1", "date": "2026-12-28", "ref": "abc123", "notes": {"ru": "Проба", "en": "Test"}, "files": files}; (web / "main").mkdir(); latest = web / "main/latest.json"; asked = []
class H(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *a): asked.append(self.path)
S = http.server.ThreadingHTTPServer(("127.0.0.1", 9017), functools.partial(H, directory=web)); threading.Thread(target=S.serve_forever, daemon=True).start()
env = {**os.environ, "LOCALAPPDATA": str(home), "RUKA_PROBA": str(film), "RUKA_BEZ_OKNA": "1", "RUKA_KURSOR": str(O / "kur.txt"), "RUKA_OBNOVLENIE": "http://127.0.0.1:9017", "no_proxy": "127.0.0.1"}
def ask(p, d=None): return json.load(urllib.request.urlopen(urllib.request.Request("http://127.0.0.1:8761" + p, None if d is None else json.dumps(d).encode()), timeout=3))
def wait(f, sec=20):
    for _ in range(int(sec * 10)):
        try:
            r = f()
            if r: return r
        except Exception: pass
        time.sleep(.1)
def do(w): ask("/update", {"do": w}); return wait(lambda: (lambda u: u if u["st"] not in ("check", "load", "prove") else None)(ask("/update")))
def rel(): return wait(lambda: ask("/ping")["rel"])
def ok(name, v): print("да " if v else "НЕТ", name, flush=True)
P = subprocess.Popen([A / "AirMouse.exe"], cwd=A, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    ok("запущена 17.0", rel() == "17.0"); r = do("check"); ok("описания нет: обновлений пока нет", r["st"] == "none")
    def bad(name, why, **k): latest.write_text(json.dumps({**good, **k})); r = do("get"); ok(f"{name}: {r['st']} {r['why']}", r["st"] == "fail" and r["why"] == why and [q.name for q in up.iterdir()] == ["AirMouse-17.0"])
    latest.write_text("<html>"); r = do("check"); ok("описание испорчено", r["why"] == "text")
    ch = lambda **k: [{**files[0], **k}] + files[1:]
    for p in ("../x.txt", "/x.txt", "C:/x.txt", "web/../../x", "web\\x", "dannye/x", "con.txt", "a//b", "Novaya.txt"): bad("путь " + p, "text", files=ch(path=p))
    bad("не та сумма", "spoiled", files=[{**f, "sha256": "0" * 64} if f["path"].startswith("web/Нов") else f for f in files]); bad("не тот размер", "spoiled", files=[{**f, "size": 1} if f["path"].startswith("web/Нов") else f for f in files]); bad("нет файла", "none", files=files + [{"path": "web/net.txt", "size": 3, "sha256": "0" * 64}]) if 0 else None
    bad("нет программы в списке", "text", files=[f for f in files if f["path"] != "AirMouse.exe"]); bad("странная версия", "text", version="../17.1")
    latest.write_text(json.dumps({**good, "version": "16.9"})); ok("старее нашей", do("check")["st"] == "latest"); latest.write_text(json.dumps({**good, "version": "17.0"})); ok("такая же", do("get")["st"] == "latest")
    latest.write_text(json.dumps(good)); r = do("check"); ok("есть 17.1", r["st"] == "found" and r["new"] == "17.1"); asked.clear(); ask("/update", {"do": "get"}); ok("перешла в 17.1", wait(lambda: ask("/ping")["rel"] == "17.1", 30)); print("   скачано файлов", len([a for a in asked if "/program/" in a]), "из", len(files)); ok("старая закрылась, код 0", P.wait(10) == 0)
    B = up / "AirMouse-17.1"; ok("adb, который человек положил сам, переехал", (B / "adb/adb.exe").read_text() == "свой adb"); ok("калибровка переехала", (B / "dannye/moya.gz").read_text() == "калибровка"); ok("файлы те же", all(hashlib.sha256((B / f["path"]).read_bytes()).hexdigest() == f["sha256"] for f in files)); ok("лишних папок нет", sorted(q.name for q in up.iterdir()) == ["AirMouse-17.0", "AirMouse-17.1"])
    q = urllib.request.urlopen("http://127.0.0.1:8761/hands"); q.readline(); ok("отметилась, что работает", wait(lambda: (B / "rabotaet.txt").exists())); u = ask("/update"); ok("можно вернуться", u["past"])
    ask("/update", {"do": "back"}); q.close(); ok("вернулась в 17.0", wait(lambda: ask("/ping")["rel"] == "17.0", 30)); ok("ярлык больше не ведёт в новую", not (A / "novaya.txt").exists())
    ask("/update", {"do": "get"}); ok("второй раз: в соседнюю папку", wait(lambda: ask("/ping")["rel"] == "17.1", 30) and (up / "AirMouse-17.1-2").exists())
    subprocess.run(["pkill", "-f", str(up)]); time.sleep(1); (up / "AirMouse-17.1-2/rabotaet.txt").unlink(missing_ok=True); P = subprocess.Popen([A / "AirMouse.exe"], cwd=A, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); ok("новая не запустилась в прошлый раз: работает старая", rel() == "17.0")
    P.terminate(); P.wait(); (up / "AirMouse-17.1-2/rabotaet.txt").write_text("да"); P = subprocess.Popen([A / "AirMouse.exe"], cwd=A, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); ok("старый ярлык открывает новую", rel() == "17.1")
finally: subprocess.run(["pkill", "-f", str(up)]); S.shutdown()
