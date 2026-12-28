"""Isolated test for config handling and the FUSE lifecycle, without accessing a server."""
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
import smb

smb.RCLONE = os.path.abspath(sys.argv[1])
smb.BASE = "/tmp"
assert smb.parse("//nas/Photos/Été 2026", "DOM\\demo") == ("nas", "Photos/Été 2026", "demo", "DOM")
for bad in ["//host", "//host/../f", "//user:pw@host/foo", "//host/f\npass=x"]:
    try:
        smb.parse(bad, "demo")
        raise AssertionError(bad)
    except ValueError:
        pass
secret = "dummy value, spécial"
fd = smb.credentials("localhost", "demo", "", secret)
cfg = ["--config", f"/proc/self/fd/{fd}"]
assert secret.encode() not in os.pread(fd, 1000, 0)
assert sp.check_output([smb.RCLONE, "listremotes", *cfg], pass_fds=(fd,)).strip() == b"album:"
assert b"smb" in sp.check_output([smb.RCLONE, "help", "backends"])
os.close(fd)
print("OK SMB parser and in-memory configuration", flush=True)
if sys.argv[2:] == ["--config-only"]:
    sys.exit(0)

# Replace the SMB backend with a local directory, keeping the real mount command.
with tempfile.TemporaryDirectory() as source:
    Path(source, "Album").mkdir()
    Path(source, "Album", "photo.txt").write_text("test")
    def local_config(*_):
        fd = os.memfd_create("test")
        os.write(fd, f"[album]\ntype = alias\nremote = {source}\n".encode())
        return fd
    smb.credentials = local_config
    found = []
    def verify(path, **_):
        if not path.startswith("/tmp/"):
            raise RuntimeError(path)
        assert Path(path, "photo.txt").read_text() == "test"
        found.append(path)
    read, write = os.pipe()
    sys.stdin = os.fdopen(read)
    def disconnect(path, **kwargs):
        verify(path, **kwargs)
        os.close(write)
    smb.print = disconnect
    smb.session(dict(path="//localhost/Album", user="demo", password="dummy"))
    assert found and not Path(found[0]).exists()
    print("OK FUSE read, disconnect and cleanup")
