"""Exercise the SMB helper without a network, rclone installation or FUSE device."""
import os
import subprocess
import unittest
from unittest.mock import patch

import smb


class ShareTests(unittest.TestCase):
    def test_share(self):
        self.assertEqual(smb.parse("//nas/Photos/Été 2026", "DOM\\demo"),
                         ("nas", "Photos/Été 2026", "demo", "DOM"))
        for path in ("//host", "//host/../f", "//user:pw@host/foo", "//host/f\npass=x", "//host//x"):
            with self.subTest(path=path), self.assertRaises(ValueError):
                smb.parse(path, "demo")

    def test_rejected_login(self):
        with patch.object(smb.sp, "run", return_value=subprocess.CompletedProcess([], 1)) as probe, \
                patch.object(smb, "create_point") as create, patch("builtins.print") as output:
            smb.session(dict(path="//nas/Photos", user="demo", password=""))
            output.assert_called_once_with("login", flush=True)
            create.assert_not_called()
            fd, = probe.call_args.kwargs["pass_fds"]
            with self.assertRaises(OSError):
                os.fstat(fd)

    def test_mounted_directory_is_preserved(self):
        with patch.object(smb, "mounted", return_value=True), patch.object(smb.sp, "run"), \
                patch.object(smb.os, "rmdir") as remove:
            smb.release(None, "/tmp/test-point")
            remove.assert_not_called()


if __name__ == "__main__":
    unittest.main()
