"""Готовит новую версию AirMouse к выкладке.

    python3 tools/publish.py ПАПКА ВЕРСИЯ [--forbid СЛОВО ...] [--allow ФАЙЛ ...] [--check]

В ПАПКЕ лежат program/ (что получает человек), src/ (исходники) и
notes.json: {"ru": "...", "en": "..."}.

Делает два коммита в текущей ветке. Первый кладёт файлы версии, второй
меняет latest.json, где записан номер первого. Поэтому кнопка «Обновить»
никогда не смешает файлы разных версий. Ветку надо вливать обычным
слиянием: squash и rebase меняют номер коммита.
"""
import argparse
import concurrent.futures
import datetime
import gzip
import hashlib
import io
import json
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 95 * 1024 * 1024  # GitHub не принимает файлы от 100 МБ

# Личное: калибровки, отметки ошибок, записи, журналы, наборы для проверок.
BAD_DIRS = {"dannye", "oshibki", "zapisi", "zapisi-zadaniy", "razbor", "podschet",
            "__pycache__", ".git"}
BAD_NAMES = re.compile(
    r"(^nabor.*\.zip|^nastroyk.*\.(json|txt|ini)|^settings\.json|^\.env.*|^\.git.*"
    r"|\.(mp4|m4v|mkv|avi|mov|webm|wav|mp3|npz|npy|log|pdb|dmp|pem|key|bak))$", re.I)
# В таких файлах могут лежать записи руки или снимки: каждый надо посмотреть
# глазами и назвать в --allow.
LOOK = re.compile(r"\.(csv|tsv|json|gz|zip|tar|tgz|xz|bz2|7z|rar|zst|jpe?g|png|webp|bmp|gif|bin|dat|txt)$", re.I)
PACKED = (b"\xfd7zXZ\x00", b"7z\xbc\xaf\x27\x1c", b"Rar!", b"BZh", b"\x28\xb5\x2f\xfd")

# Папка пользователя Windows, почта, ключи.
USER_DIR = re.compile(r"(?:\b[a-z]:|/[a-z]|/mnt/[a-z])[\\/]{1,2}users[\\/]{1,2}"
                      r"(?!(?:public|default|all users|runneradmin)[\\/])[^\\/\x00-\x1f\"'<>|:*?]{2,40}[\\/]", re.I)
MAIL = re.compile(r"[\w.+-]+@(?:gmail|icloud|outlook|hotmail|yahoo|mail|yandex|ukr|proton\w*"
                  r"|privaterelay\.appleid)\.[a-z]{2,4}\b", re.I | re.A)
TOKEN = re.compile(r"gh[pousr]_[A-Za-z0-9]{36}|github_pat_\w{40,}|-----BEGIN [A-Z ]*PRIVATE KEY")


def number(version):
    if not re.fullmatch(r"\d+(\.\d+)*", version):
        sys.exit(f"Версия должна быть числом, например 17.0, а не {version}")
    return tuple(int(x) for x in version.split("."))


def views(data):
    for code in ("utf-8", "cp1251", "cp866"):
        yield data.decode(code, "ignore")
    for shift in (0, 1):
        for code in ("utf-16-le", "utf-16-be"):
            yield data[shift:].decode(code, "ignore")


def look_in_text(name, text, words, found):
    for rule, what in ((USER_DIR, "папка пользователя"), (MAIL, "почта"), (TOKEN, "ключ")):
        hit = rule.search(text)
        if hit:
            found.add(f"{name}: {what}: {hit.group()[:60]!r}")
    folded = text.casefold()
    for word in words:
        if word.casefold() in folded:
            found.add(f"{name}: запрещённое слово")


def scan(name, data, words, found, depth=0):
    """Ищет личное внутри файла, в том числе в архивах."""
    if data[257:262] != b"ustar":  # в tar каждый файл смотрим отдельно
        for text in views(data):
            look_in_text(name, text, words, found)
    packed = data[:2] == b"\x1f\x8b"
    archive = zipfile.is_zipfile(io.BytesIO(data))
    if data.startswith(PACKED):
        found.add(f"{name}: такой архив не умею проверять")
    elif data[257:262] == b"ustar":
        try:
            with tarfile.open(fileobj=io.BytesIO(data)) as t:
                for item in t:
                    names(name + "!" + item.name, item.name, words, found)
                    if item.isfile() and depth < 3:
                        scan(name + "!" + item.name, t.extractfile(item).read(), words, found, depth + 1)
        except (OSError, tarfile.TarError) as e:
            found.add(f"{name}: архив не открылся: {e}")
    elif depth >= 3 and (packed or archive):
        found.add(f"{name}: слишком много архивов друг в друге")
    elif packed:
        try:
            scan(name + "!gz", gzip.decompress(data), words, found, depth + 1)
        except (OSError, EOFError, zlib.error) as e:
            found.add(f"{name}: архив не открылся: {e}")
    elif archive:
        try:
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                for item in z.infolist():
                    if not item.is_dir():
                        names(name + "!" + item.filename, item.filename, words, found)
                        scan(name + "!" + item.filename, z.read(item), words, found, depth + 1)
        except (OSError, RuntimeError, NotImplementedError, zipfile.BadZipFile, zlib.error) as e:
            found.add(f"{name}: архив не открылся: {e}")


def names(shown, path, words, found):
    parts = Path(path).parts
    if any(p.lower() in BAD_DIRS for p in parts[:-1]) or BAD_NAMES.search(parts[-1]):
        found.add(f"{shown}: такой файл не выкладываем")
    look_in_text(shown + " (имя)", path, words, found)


def look(folder, path, words):
    found = set()
    rel = path.relative_to(folder).as_posix()
    names(rel, rel, words, found)
    scan(rel, path.read_bytes(), words, found)
    return found


def check(folder, words, allowed):
    """allowed: файлы, которые человек или Claude уже посмотрел сам.

    Для них не считаются ошибкой вид файла, почта и папка пользователя,
    но запрещённые слова и ключи ищутся всё равно.
    """
    bad = set()
    seen = set()
    files = [p for part in ("program", "src") for p in sorted((folder / part).rglob("*"))
             if p.is_file() and not p.is_symlink()]
    files.sort(key=lambda p: -p.stat().st_size)
    with concurrent.futures.ProcessPoolExecutor() as pool:
        done = dict(zip(files, pool.map(look, [folder] * len(files), files, [words] * len(files))))
    for part in ("program", "src"):
        for path in sorted((folder / part).rglob("*")):
            rel = path.relative_to(folder).as_posix()
            if path.is_symlink():
                bad.add(f"{rel}: ссылка")
            elif path.is_file():
                found = done[path]
                if LOOK.search(rel):
                    found.add(f"{rel}: посмотрите сами и добавьте --allow")
                if rel in allowed:
                    seen.add(rel)
                    found = {f for f in found if f.endswith(": запрещённое слово") or ": ключ: " in f
                             or "архив" in f}
                if path.stat().st_size > LIMIT:
                    found.add(f"{rel}: больше 95 МБ")
                bad |= found
    bad |= {f"--allow {x}: такого файла нет" for x in set(allowed) - seen}
    return sorted(bad)


def git(*args, raw=False):
    done = subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True)
    if done.returncode:
        raise RuntimeError(f"git {args[0]}: {done.stderr.decode('utf-8', 'replace').strip()}")
    return done.stdout if raw else done.stdout.decode("utf-8").strip()


def contents(folder):
    return {p.relative_to(folder).as_posix(): p.read_bytes()
            for p in sorted(folder.rglob("*")) if p.is_file()}


def publish(args, notes):
    for part in ("program", "src"):
        shutil.rmtree(ROOT / part, ignore_errors=True)
        shutil.copytree(args.folder / part, ROOT / part)
    today = datetime.date.today().isoformat()
    log = ROOT / "CHANGELOG.md"
    head, _, rest = log.read_text("utf-8").partition("\n## ")
    entry = f"\n## {args.version} ({today})\n\n{notes['ru'].strip()}\n\n**English**\n\n{notes['en'].strip()}\n"
    log.write_text(head.rstrip() + "\n" + entry + ("\n## " + rest if rest else ""), "utf-8", newline="\n")

    end = "\n\n" + args.trailer if args.trailer else ""
    git("add", "-A", "-f", "program", "src", "CHANGELOG.md")
    git("commit", "-m", f"AirMouse {args.version}{end}")

    # Суммы считаем по тому, что действительно попало в коммит.
    ref = git("rev-parse", "HEAD")
    files = []
    for path, data in contents(args.folder / "program").items():
        if git("show", f"{ref}:program/{path}", raw=True) != data:
            raise RuntimeError(f"program/{path}: в git попали другие байты")
        files.append({"path": path, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    (ROOT / "latest.json").write_text(
        json.dumps({"version": args.version, "date": today, "ref": ref, "notes": notes, "files": files},
                   ensure_ascii=False, indent=1) + "\n", "utf-8", newline="\n")
    git("add", "latest.json")
    git("commit", "-m", f"Кнопка обновления видит {args.version}{end}")
    print(f"Готово: {args.version}, файлов {len(files)}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder", type=Path)
    ap.add_argument("version")
    ap.add_argument("--forbid", action="append", default=[], help="слово, которого не должно быть в файлах")
    ap.add_argument("--allow", action="append", default=[], help="файл, который уже посмотрели, например program/a.json")
    ap.add_argument("--check", action="store_true", help="только проверить")
    ap.add_argument("--trailer", default="", help="строки в конец описания коммита")
    args = ap.parse_args()

    number(args.version)
    for part in ("program", "src"):
        if not (args.folder / part).is_dir() or not contents(args.folder / part):
            sys.exit(f"Папки {part} нет или она пустая")
    notes = json.loads((args.folder / "notes.json").read_text("utf-8-sig"))
    if set(notes) != {"ru", "en"} or not all(isinstance(x, str) and x.strip() for x in notes.values()):
        sys.exit("В notes.json нужны только описания ru и en")
    found = set(check(args.folder, args.forbid, args.allow))
    for text in notes.values():
        look_in_text("notes.json", text, args.forbid, found)
    look_in_text("--trailer", args.trailer, args.forbid, found)
    if found:
        sys.exit("Не выкладываю:\n" + "\n".join(sorted(found)))
    print("Личного не нашлось")

    latest = ROOT / "latest.json"
    if latest.exists():
        old = json.loads(latest.read_text("utf-8"))["version"]
        if number(args.version) <= number(old):
            sys.exit(f"Версия {args.version} не новее {old}")
    if args.check:
        return
    if git("status", "--porcelain"):
        sys.exit("Сначала сохраните другие изменения в git")
    start = git("rev-parse", "HEAD")
    try:
        publish(args, notes)
    except BaseException:
        # Рабочая папка была чистой, поэтому возврат ничего чужого не сотрёт.
        git("reset", "--hard", start)
        git("clean", "-fdx", "program", "src")
        raise


if __name__ == "__main__":
    main()
