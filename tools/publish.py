"""Готовит новую версию AirMouse к выкладке.

    python3 tools/publish.py ПАПКА ВЕРСИЯ [--forbid СЛОВО ...] [--check]

В ПАПКЕ лежат program/ (что получает человек), src/ (исходники) и
notes.json: {"ru": "...", "en": "..."}.

Делает два коммита в текущей ветке. Первый кладёт файлы версии, второй
меняет latest.json, где записан номер первого. Поэтому кнопка «Обновить»
никогда не смешает файлы разных версий. Ветку надо вливать обычным
слиянием: squash и rebase меняют номер коммита.
"""
import argparse
import datetime
import gzip
import hashlib
import io
import json
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIMIT = 95 * 1024 * 1024  # GitHub не принимает файлы от 100 МБ

# Личное: калибровки, отметки ошибок, записи, журналы, наборы для проверок.
BAD_DIRS = {"dannye", "oshibki", "zapisi", "zapisi-zadaniy", "razbor", "podschet",
            "__pycache__", ".git"}
BAD_NAMES = re.compile(
    r"(^nabor.*\.zip|^nastroyk\w*\.(json|txt|ini)|^settings\.json|^\.env.*"
    r"|\.(mp4|mkv|avi|mov|webm|wav|mp3|npz|npy|log|pdb|dmp|pem|key))$", re.I)
# Папка пользователя Windows, почта, ключи.
USER_DIR = re.compile(rb"[A-Za-z]:[\\/]{1,2}Users[\\/]{1,2}(?!Public|Default|All Users)[\w.-]+", re.I)
MAIL = re.compile(rb"[\w.+-]+@(?:gmail|icloud|outlook|hotmail|yahoo|privaterelay\.appleid)\.\w+", re.I)
TOKEN = re.compile(rb"gh[pousr]_[A-Za-z0-9]{36}|github_pat_\w{40,}|-----BEGIN [A-Z ]*PRIVATE KEY")


def number(version):
    return tuple(int(x) for x in version.split("."))


def scan(name, data, words, found, depth=0):
    """Ищет личное внутри файла, в том числе в архивах и в UTF-16."""
    views = [data, data[::2], data[1::2]]
    for rule, what in ((USER_DIR, "папка пользователя"), (MAIL, "почта"), (TOKEN, "ключ")):
        for view in views:
            hit = rule.search(view)
            if hit:
                found.append(f"{name}: {what}: {hit.group()[:60]!r}")
                break
    for word in words:
        forms = {word.lower().encode("utf-8"), word.lower().encode("utf-16-le")}
        text = data.lower()
        # bytes.lower() меняет только латиницу, кириллицу сверяем и с заглавной.
        forms |= {word.capitalize().encode("utf-8"), word.capitalize().encode("utf-16-le")}
        if any(f in text or f in data for f in forms):
            found.append(f"{name}: запрещённое слово")
    if depth > 2:
        return
    if data[:2] == b"\x1f\x8b":
        scan(name + "!gz", gzip.decompress(data), words, found, depth + 1)
    elif data[:4] == b"PK\x03\x04":
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            for item in z.infolist():
                if not item.is_dir():
                    names(name + "!" + item.filename, item.filename, found)
                    scan(name + "!" + item.filename, z.read(item), words, found, depth + 1)


def names(shown, path, found):
    parts = Path(path).parts
    if any(p.lower() in BAD_DIRS for p in parts[:-1]) or BAD_NAMES.search(parts[-1]):
        found.append(f"{shown}: такой файл не выкладываем")


def check(folder, words):
    found = []
    for path in sorted(folder.rglob("*")):
        rel = path.relative_to(folder).as_posix()
        if path.is_symlink():
            found.append(f"{rel}: ссылка")
        elif path.is_file():
            names(rel, rel, found)
            if path.stat().st_size > LIMIT:
                found.append(f"{rel}: больше 95 МБ")
            scan(rel, path.read_bytes(), words, found)
    return found


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], check=True,
                          capture_output=True, text=True).stdout.strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder", type=Path)
    ap.add_argument("version")
    ap.add_argument("--forbid", action="append", default=[], help="слово, которого не должно быть в файлах")
    ap.add_argument("--check", action="store_true", help="только проверить")
    ap.add_argument("--trailer", default="", help="строки в конец описания коммита")
    args = ap.parse_args()

    for part in ("program", "src"):
        if not (args.folder / part).is_dir():
            sys.exit(f"Нет папки {part}")
    notes = json.loads((args.folder / "notes.json").read_text("utf-8"))
    if not (notes.get("ru") and notes.get("en")):
        sys.exit("В notes.json нужны описания ru и en")
    found = check(args.folder, args.forbid)
    if found:
        sys.exit("Не выкладываю:\n" + "\n".join(found))
    print("Личного не нашлось")

    latest = ROOT / "latest.json"
    if latest.exists():
        old = json.loads(latest.read_text("utf-8"))["version"]
        if number(args.version) <= number(old):
            sys.exit(f"Версия {args.version} не новее {old}")
    else:
        number(args.version)
    if args.check:
        return
    if git("status", "--porcelain"):
        sys.exit("Сначала сохраните другие изменения в git")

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

    files = []
    for path in sorted((ROOT / "program").rglob("*")):
        if path.is_file():
            data = path.read_bytes()
            files.append({"path": path.relative_to(ROOT / "program").as_posix(),
                          "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    latest.write_text(json.dumps({"version": args.version, "date": today, "ref": git("rev-parse", "HEAD"),
                                  "notes": notes, "files": files}, ensure_ascii=False, indent=1) + "\n",
                      "utf-8", newline="\n")
    git("add", "latest.json")
    git("commit", "-m", f"Кнопка обновления видит {args.version}{end}")
    print(f"Готово: {args.version}, файлов {len(files)}")


if __name__ == "__main__":
    main()
