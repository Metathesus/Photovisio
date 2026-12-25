"""Photovisio's private, unprivileged SMB mount process, tied to the GUI pipe."""
import json
import os
import re
import select
import signal
import stat
import subprocess as sp
import sys
import tempfile
import time

BASE = "/mnt/photovisio"
RCLONE = "/usr/bin/rclone"
FUSER = "/usr/bin/fusermount3"
ENV = {"PATH": "/usr/bin:/bin", "HOME": os.path.expanduser("~"), "LANG": "C.UTF-8"}


def parse(remote, user):
    parts = remote[2:].split("/")
    if not remote.startswith("//") or len(parts) < 2 or not user:
        raise ValueError()
    if not re.fullmatch(r"[a-zA-Z0-9_][a-zA-Z0-9._-]*", parts[0]):
        raise ValueError()
    if any(p in ("", ".", "..") or "\\" in p for p in parts[1:]):
        raise ValueError()
    if any(ord(c) < 32 for c in remote + user):
        raise ValueError()
    domain, _, account = user.rpartition("\\")
    if not account or "\\" in domain:
        raise ValueError()
    return parts[0], "/".join(parts[1:]), account, domain


def credentials(host, user, domain, password):
    if any(c in password for c in "\x00\r\n"):
        raise ValueError()
    # Obscuring is only rclone's input format. The result is a secret too.
    encoded = b""
    if password:
        encoded = sp.run([RCLONE, "obscure", "-", "--config", "/dev/null"],
                         input=password.encode() + b"\n", capture_output=True,
                         check=True, timeout=5, env=ENV).stdout.strip()
    fd = os.memfd_create("photovisio-session")
    config = f"[album]\ntype = smb\nhost = {host}\nuser = {user}\n"
    if domain:
        config += "domain = " + domain + "\n"
    os.write(fd, config.encode() + b"pass = " + encoded + b"\n")
    os.lseek(fd, 0, os.SEEK_SET)
    return fd


def mounted(path):
    with open("/proc/self/mountinfo", encoding="utf-8", errors="replace") as data:
        return any(line.split()[4] == path for line in data)


def create_point():
    meta = os.lstat(BASE)
    if not stat.S_ISDIR(meta.st_mode) or meta.st_uid != 0 or not meta.st_mode & stat.S_ISVTX:
        raise PermissionError()
    return tempfile.mkdtemp(prefix="smb-", dir=BASE)


def release(child, point):
    if mounted(point):
        for flag in ("-u", "-uz"):
            try:
                sp.run([FUSER, flag, point], capture_output=True, timeout=3, env=ENV)
            except (OSError, sp.TimeoutExpired):
                continue
            if not mounted(point):
                break
    if child and child.poll() is None:
        child.terminate()
        try:
            child.wait(timeout=3)
        except sp.TimeoutExpired:
            child.kill()
            child.wait()
    # Never remove anything inside a mount, even on a failed connection.
    if not mounted(point):
        os.rmdir(point)


def session(data):
    host, path, user, domain = parse(data["path"], data["user"])
    fd = credentials(host, user, domain, data.pop("password"))
    remote = "album:" + path
    options = ["--config", f"/proc/self/fd/{fd}", "--retries", "1",
               "--low-level-retries", "1", "--contimeout", "8s", "--timeout", "20s"]
    point = None
    child = None
    try:
        # A FUSE mount can succeed even if the server rejects the first listing.
        probe = sp.run([RCLONE, "lsf", remote, "--dirs-only", *options],
                       pass_fds=(fd,), env=ENV, stdout=sp.DEVNULL, stderr=sp.PIPE, timeout=22)
        if probe.returncode:
            print("login", flush=True)
            return
        point = create_point()
        flags = ["--read-only"] if data.get("readonly", True) else []
        child = sp.Popen([RCLONE, "mount", remote, point, *options, *flags, "--dir-cache-time", "10s",
                          "--umask", "077", "--vfs-cache-mode", "off", "--option", "nosuid",
                          "--option", "nodev", "--option", "noexec"],
                         stdin=sp.DEVNULL, stdout=sp.DEVNULL, stderr=sp.DEVNULL,
                         pass_fds=(fd,), env=ENV)
        os.close(fd)
        fd = None
        deadline = time.monotonic() + 12
        ready = False
        while child.poll() is None:
            if select.select([sys.stdin], [], [], 0.5 if ready else 0.1)[0]:
                return  # the GUI disconnected or exited
            if not ready and mounted(point):
                print(point, flush=True)
                ready = True
            if not ready and time.monotonic() > deadline:
                break
        if not ready:
            print("mount", flush=True)
    finally:
        if fd is not None:
            os.close(fd)
        if point:
            release(child, point)


if __name__ == "__main__":
    def stop(*_):
        raise SystemExit()
    signal.signal(signal.SIGTERM, stop)
    try:
        session(json.loads(sys.stdin.buffer.readline()))
    except (ValueError, KeyError):
        print("invalid", flush=True)
    except sp.TimeoutExpired:
        print("timeout", flush=True)
    except (OSError, sp.SubprocessError):
        print("mount", flush=True)
