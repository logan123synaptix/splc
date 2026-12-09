#!/usr/bin/env python3
"""Build and run the PC test of services/plc_secure. Needs gcc (or set CC)."""
import os, subprocess, sys, tempfile

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
src = os.path.join(root, "simple_plc", "services", "plc_secure")
hkdf = os.path.join(root, "simple_plc", "libs", "hkdf")
poly = os.path.join(root, "simple_plc", "libs", "poly1305_donna")
chacha = os.path.join(root, "simple_plc", "libs", "chacha20")
cc = os.environ.get("CC", "gcc")
hashdir = os.path.join(root, "simple_plc", "components", "hash")
ours = [os.path.join(root, "test", "secure_host.c"), os.path.join(root, "test", "sx_hash_host.c")] + [
    os.path.join(src, f) for f in ("plc_secure_block.c", "plc_secure_kdf.c", "plc_secure_aead.c",
                                  "plc_secure_frame.c")]
third = [os.path.join(hkdf, f) for f in
         ("hkdf.c", "hmac.c", "usha.c", "sha1.c", "sha224-256.c", "sha384-512.c")] + [os.path.join(poly, "poly1305-donna.c")]
with tempfile.TemporaryDirectory() as tmp:
    objs = []
    # Our code builds with -Werror; third-party code keeps its own warnings quiet.
    for files, flags in ((ours, ["-Wall", "-Wextra", "-Werror"]), (third, ["-w"])):
        for f in files:
            objs.append(os.path.join(tmp, os.path.basename(f) + ".o"))
            subprocess.check_call([cc, "-std=c11", *flags, "-I", src, "-I", hashdir, "-I", hkdf, "-I", poly, "-I", chacha,
                                   "-c", f, "-o", objs[-1]])
    exe = os.path.join(tmp, "secure_host.exe")
    subprocess.check_call([cc, *objs, "-o", exe])
    sys.exit(subprocess.call([exe]))