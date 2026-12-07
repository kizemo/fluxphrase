#!/usr/bin/env python3
"""Upload the FluxPhrase site allowlist over SFTP and verify every remote file.

The existing local SFTP config supplies credentials; this script never prints them.
Only public site files and validated installer names are uploaded.
"""
import argparse
import hashlib
import json
import os
import re
import sys

import paramiko

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOCAL_BASE = os.path.join(REPO_ROOT, "site", "fluxphrase")
SFTP_CONFIG_PATH = r"E:\办公文件\L1网站\.vscode\sftp.json"
REMOTE_BASE = "/var/www/wordpress/fluxphrase"
SITE_FILES = [
    "index.html",
    ".htaccess",
    "version.json",
    "download.php",
    "download-count.php",
    "count-lib.php",
]
INSTALLER_RE = re.compile(r"^FluxPhrase-\d+\.\d+\.\d+-setup\.exe$")


def md5_file(path):
    digest = hashlib.md5()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_config():
    with open(SFTP_CONFIG_PATH, "r", encoding="utf-8") as handle:
        cfg = json.load(handle)
    required = ["host", "port", "username", "password", "protocol"]
    missing = [key for key in required if key not in cfg]
    if missing:
        raise RuntimeError("SFTP config is missing fields: " + ",".join(missing))
    if cfg["password"] in ("", "PLACEHOLDER", "TODO"):
        raise RuntimeError("SFTP password is not configured")
    return cfg


def collect_files(files_only, only):
    if only:
        names = list(only)
    else:
        names = list(SITE_FILES)
        if not files_only:
            names.extend(sorted(
                name for name in os.listdir(LOCAL_BASE)
                if INSTALLER_RE.fullmatch(name)
            ))
    for name in names:
        if name not in SITE_FILES and not INSTALLER_RE.fullmatch(name):
            raise RuntimeError("File is not in the upload allowlist: " + name)
        path = os.path.join(LOCAL_BASE, name)
        if not os.path.isfile(path):
            raise RuntimeError("Local file does not exist: " + name)
    return names


def ensure_remote_dir(sftp):
    current = ""
    for part in (part for part in REMOTE_BASE.split("/") if part):
        current += "/" + part
        try:
            sftp.stat(current)
        except IOError:
            sftp.mkdir(current)
            print("  created " + current)


def known_hosts(client):
    candidates = [
        os.path.expanduser("~/.ssh/known_hosts"),
        os.path.expanduser("~/AppData/Roaming/OpenSSH/known_hosts"),
    ]
    existing = next((path for path in candidates if os.path.exists(path)), None)
    if existing:
        client.load_host_keys(existing)
        client.set_missing_host_key_policy(paramiko.WarningPolicy())
        print("  known_hosts loaded; unknown host keys use WarningPolicy")
    else:
        client.set_missing_host_key_policy(paramiko.RejectPolicy())
        print("  known_hosts absent; unknown host keys are rejected")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--files-only", action="store_true")
    parser.add_argument("--only", action="append", default=[])
    args = parser.parse_args()
    names = collect_files(args.files_only, args.only)
    if not names:
        raise RuntimeError("No files selected")
    cfg = load_config()
    local_md5 = {}
    print("=== Local preflight ===")
    for name in names:
        path = os.path.join(LOCAL_BASE, name)
        local_md5[name] = md5_file(path)
        print("  {:42s} {:10d} B".format(name, os.path.getsize(path)))
    client = paramiko.SSHClient()
    known_hosts(client)
    client.connect(
        cfg["host"], cfg["port"], cfg["username"], cfg["password"], timeout=30
    )
    print("=== SFTP connected; password was read but not displayed ===")
    try:
        sftp = client.open_sftp()
        ensure_remote_dir(sftp)
        for name in names:
            print("  uploading " + name, flush=True)
            sftp.put(
                os.path.join(LOCAL_BASE, name), REMOTE_BASE + "/" + name
            )
        sftp.close()
        print("=== Remote md5 + size verification ===")
        mismatches = []
        for name in names:
            remote = REMOTE_BASE + "/" + name
            command = "md5sum '{}' && stat -c %s '{}'".format(remote, remote)
            _stdin, stdout, stderr = client.exec_command(command)
            lines = stdout.read().decode("utf-8", errors="replace").strip().splitlines()
            if len(lines) < 2:
                error = stderr.read().decode("utf-8", errors="replace").strip()
                raise RuntimeError("Remote verification failed for " + name + ": " + error)
            remote_md5 = lines[0].split()[0].lower()
            remote_size = int(lines[1].strip())
            local_size = os.path.getsize(os.path.join(LOCAL_BASE, name))
            ok = remote_md5 == local_md5[name] and remote_size == local_size
            print("  {:42s} {}".format(name, "OK" if ok else "MISMATCH"))
            if not ok:
                mismatches.append(name)
        if mismatches:
            raise RuntimeError("Remote mismatches: " + ",".join(mismatches))
    finally:
        client.close()
    print("[DONE] https://www.aiec.fun/fluxphrase/")
    print("[DONE] https://www.aiec.fun/fluxphrase/version.json")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print("[FAIL] " + str(exc), file=sys.stderr)
        sys.exit(1)
