#!/usr/bin/env python3
"""A client joining a room that asks for a password, over the loopback.

Two real RetroArch processes run samples/network/netplay_e2e's core with
no window and no sound. Passes when:

  - a join asked to answer with the password set here, which is the
    room's, gets in with no question
  - the same with another password is refused once, joins again and then
    asks the user (with no menu here, the question is all there is)
  - a join not asked to never sends the password set here, the room's or
    not: it asks the user
  - a room with no password is joined as ever

Usage: netplay_own_password_e2e.py /path/to/retroarch
                                   /path/to/netplay_e2e_libretro.so
"""

import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time

START_S  = 20.0
SETTLE_S = 3.0

ASKS     = "[Netplay] The host asks for a password."
ANSWERS  = "[Netplay] Answering with the password set here"
REJOINS  = "[Netplay] Joining again to ask for the room's"
JOINED   = "[Netplay] Connected to:"
WRONG    = "tried to connect with the wrong password"
GOT      = "[Netplay] Got connection from"
# The host: listening, or its port went to another process meanwhile
HOSTING  = "[Netplay] You have joined as player"
NO_PORT  = "[Netplay] Failed to bind port"
PORTS    = 5


def free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def write_config(d, name, password):
    path = os.path.join(d, name + ".cfg")
    rows = {
        "video_driver": "null", "audio_driver": "null",
        "input_driver": "null", "input_joypad_driver": "null",
        "menu_driver": "null", "pause_nonactive": "false",
        "config_save_on_exit": "false", "netplay_nickname": name,
        "netplay_public_announce": "false", "netplay_use_mitm_server": "false",
        "netplay_nat_traversal": "false",
        "core_info_savestate_bypass": "true",
        "savestate_directory": d, "savefile_directory": d,
        "system_directory": d, "netplay_password": password,
    }
    with open(path, "w") as f:
        for k, v in rows.items():
            f.write('%s = "%s"\n' % (k, v))
    return path


def read(path):
    if not os.path.exists(path):
        return ""
    with open(path, errors="replace") as f:
        return f.read()


def run(retroarch, core, label, room, own, asked, want):
    """@want: the client's and the host's lines, each with its count"""
    for _ in range(PORTS):
        fails = attempt(retroarch, core, label, room, own, asked, want)
        if fails is not None:
            return fails
        print("[info] %s: the port was taken, another one" % label)
    return ["%s: no port for the host in %d tries" % (label, PORTS)]


def attempt(retroarch, core, label, room, own, asked, want):
    """None when the host lost its port to another process: try again"""
    d     = tempfile.mkdtemp(prefix="netplay_own_password_")
    port  = free_port()
    fails = []
    procs = []
    try:
        env = dict(os.environ, NETPLAY_E2E_PAD="0", NETPLAY_E2E_JUNK="0")
        env.pop("RETROARCH_NETPLAY_OWN_PASSWORD", None)
        host_txt, client_txt = (os.path.join(d, n + ".txt")
                                for n in ("host", "client"))
        host_log = os.path.join(d, "host.log")

        procs.append(subprocess.Popen(
            [retroarch, "-v", "-c", write_config(d, "host", room), "-L", core,
             "--host", "--port", str(port)],
            env=dict(env, NETPLAY_E2E_LOG=host_log),
            stdout=open(host_txt, "w"), stderr=subprocess.STDOUT))
        # A client that comes before the host listens is turned away
        deadline = time.time() + START_S
        while time.time() < deadline and procs[0].poll() is None:
            text = read(host_txt)
            if NO_PORT in text:
                return None
            if HOSTING in text:
                break
            time.sleep(0.1)
        else:
            if NO_PORT in read(host_txt):
                return None
            print("[info] %s: failed" % label)
            return ["%s: the host did not start" % label]

        client_env = dict(env, NETPLAY_E2E_LOG=os.path.join(d, "client.log"))
        if asked:
            client_env["RETROARCH_NETPLAY_OWN_PASSWORD"] = "1"
        procs.append(subprocess.Popen(
            [retroarch, "-v", "-c", write_config(d, "client", own), "-L", core,
             "--connect", "127.0.0.1", "--port", str(port)],
            env=client_env,
            stdout=open(client_txt, "w"), stderr=subprocess.STDOUT))

        # until every line wanted is there, then a while more for any
        # that should not follow
        met      = None
        deadline = time.time() + START_S
        while time.time() < deadline:
            texts = (read(client_txt), read(host_txt))
            if met is None and all(
                    texts[i].count(line) >= n
                    for i in (0, 1) for line, n in want[i].items()):
                met = time.time()
            if met is not None and time.time() - met > SETTLE_S:
                break
            if any(p.poll() is not None for p in procs):
                break
            time.sleep(0.1)

        for p in procs:
            if p.poll() is not None:
                fails.append("%s: a retroarch quit early (%d)" % (label, p.returncode))
        for p in procs:
            if p.poll() is None:
                p.terminate()
        for p in procs:
            try:
                p.wait(timeout=10)
            except subprocess.TimeoutExpired:
                p.kill()

        texts = (read(client_txt), read(host_txt))
        for i, who in ((0, "client"), (1, "host")):
            for line, n in want[i].items():
                got = texts[i].count(line)
                if got != n:
                    fails.append('%s: the %s logged "%s" %d times, not %d'
                                 % (label, who, line, got, n))
        if own and own in texts[0] + texts[1]:
            fails.append("%s: the password is in a log" % label)
        print("[info] %s: %s" % (label, "failed" if fails else "ok"))
        if fails:
            for i, n in ((1, "host.txt"), (0, "client.txt")):
                print("  %s:" % n)
                for l in texts[i].splitlines():
                    if "[Netplay]" in l or "rror" in l:
                        print("    " + l.rstrip())
    finally:
        for p in procs:
            if p.poll() is None:
                p.kill()
        shutil.rmtree(d, ignore_errors=True)
    return fails


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    retroarch, core = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    fails  = run(retroarch, core, "asked, the room's password",
                 "open-sesame", "open-sesame", True,
                 ({ASKS: 1, ANSWERS: 1, REJOINS: 0, JOINED: 1},
                  {WRONG: 0, GOT: 1}))
    fails += run(retroarch, core, "asked, another password",
                 "open-sesame", "not-the-rooms", True,
                 ({ASKS: 2, ANSWERS: 1, REJOINS: 1, JOINED: 0},
                  {WRONG: 1, GOT: 0}))
    fails += run(retroarch, core, "not asked, the room's password",
                 "open-sesame", "open-sesame", False,
                 ({ASKS: 1, ANSWERS: 0, REJOINS: 0, JOINED: 0},
                  {WRONG: 0, GOT: 0}))
    fails += run(retroarch, core, "not asked, another password",
                 "open-sesame", "not-the-rooms", False,
                 ({ASKS: 1, ANSWERS: 0, REJOINS: 0, JOINED: 0},
                  {WRONG: 0, GOT: 0}))
    fails += run(retroarch, core, "asked, a room with no password",
                 "", "open-sesame", True,
                 ({ASKS: 0, ANSWERS: 0, REJOINS: 0, JOINED: 1},
                  {WRONG: 0, GOT: 1}))
    for f in fails:
        print("[FAIL] " + f)
    print("%s netplay_own_password_e2e" % ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
