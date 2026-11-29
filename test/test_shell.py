#!/usr/bin/env python3
"""End-to-end tests: runs ./myshell on a pseudo terminal and types commands."""
import os, pty, re, select, signal, sys, tempfile, time

SHELL = os.path.abspath("myshell")
PROMPT = "myshell: "


class Shell:
    def __init__(self, cwd):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.chdir(cwd)
            os.execv(SHELL, [SHELL])
        self.read_until(PROMPT)

    def read_until(self, text, timeout=5):
        out, end = "", time.time() + timeout
        # error messages start with "myshell: " too, the real prompt is at the end
        while not (out.endswith(text) if text == PROMPT else text in out):
            if not select.select([self.fd], [], [], max(0, end - time.time()))[0]:
                raise AssertionError("timeout, waited for %r, got %r" % (text, out))
            try:
                data = os.read(self.fd, 4096)
            except OSError:          # the shell has exited
                raise AssertionError("shell exited, got %r" % out)
            out += data.decode(errors="replace")
        return out

    def send(self, text):
        os.write(self.fd, text.encode())

    def run(self, command):
        """Types a command and returns what is printed until the next prompt."""
        self.send(command + "\n")
        out = self.read_until(PROMPT).replace("\r", "")
        return out.split("\n", 1)[1].rsplit(PROMPT, 1)[0]

    def exit_status(self, timeout=5):
        end = time.time() + timeout
        while time.time() < end:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                return status
            time.sleep(0.05)
        raise AssertionError("the shell did not exit")

    def close(self):
        try:
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
        except (ProcessLookupError, ChildProcessError):
            pass
        os.close(self.fd)


def alive(pid):
    try:
        with open("/proc/%d/stat" % pid) as f:
            return f.read().rsplit(")", 1)[1].split()[0] != "Z"
    except (FileNotFoundError, ProcessLookupError):  # it may end while we read
        return False


def wait_dead(pid, timeout=3):
    end = time.time() + timeout
    while time.time() < end:
        if not alive(pid):
            return True
        time.sleep(0.05)
    return False


def read(path):
    with open(path) as f:
        return f.read()


def check(condition, info="check failed"):
    if not condition:
        raise AssertionError(info)


def bg_pid(output):
    return int(re.search(r"\[(\d+)\]", output).group(1))


def test_commands(sh, d):
    check(sh.run("echo hello") == "hello\n")
    check(sh.run("/bin/echo hi") == "hi\n")
    check("No such file" in sh.run("nosuchcommand"))
    check(sh.run("") == "")


def test_redirect_out(sh, d):
    sh.run("echo one > f")
    check(read(d + "/f") == "one\n")
    sh.run("echo two > f")
    check(read(d + "/f") == "two\n", "> must truncate")
    sh.run("echo three >> f")
    check(read(d + "/f") == "two\nthree\n", ">> must append")
    sh.run("echo x >> new")
    check(read(d + "/new") == "x\n", ">> must create")


def test_redirect_in_err(sh, d):
    with open(d + "/in", "w") as f:
        f.write("b\na\n")
    check(sh.run("sort < in") == "a\nb\n")
    sh.run("sort -r < in > out")
    check(read(d + "/out") == "b\na\n")
    check(sh.run("ls /nosuchdir 2> err") == "")
    check("nosuchdir" in read(d + "/err"))
    check("No such file" in sh.run("cat < missing"))
    check("syntax error" in sh.run("ls >"))
    check(sh.run('echo ">" x') == "> x\n")
    check(not os.path.exists(d + "/x"))
    check("not supported" in sh.run("alias -l > f"))


def test_alias(sh, d):
    sh.run('alias "echo hello" hi')
    check(sh.run("hi") == "hello\n")
    check(sh.run("hi world") == "hello world\n")
    check(sh.run("alias -l") == '\thi "echo hello"\n')
    sh.run('alias "echo to file > af" tofile')
    sh.run("tofile")
    check(read(d + "/af") == "to file\n")
    sh.run("unalias hi")
    check("No such file" in sh.run("hi"))
    check("cannot be empty" in sh.run('alias "" x'))
    check("No such file" in sh.run("x"), "the shell must not crash")
    sh.run('alias "sleep 100 &" bg')
    os.kill(bg_pid(sh.run("bg")), signal.SIGKILL)


def test_background_and_exit(sh, d):
    pid = bg_pid(sh.run("sleep 100 &"))
    check(alive(pid))
    check("still running" in sh.run("exit"))
    os.kill(pid, signal.SIGKILL)
    check(wait_dead(pid))
    time.sleep(0.2)
    check(not os.path.exists("/proc/%d" % pid), "zombie left")
    sh.send("exit\n")
    check(sh.exit_status() == 0)


def test_ctrl_z_at_prompt(sh, d):
    sh.send("\x1a")
    time.sleep(0.3)
    check(sh.run("echo alive").endswith("alive\n"))


def test_ctrl_z_nested(sh, d):
    # The kernel never stops the first process of a terminal with ^Z, so the test
    # above cannot fail. A myshell started inside myshell can really be stopped.
    sh.run(SHELL)
    time.sleep(0.2)
    sh.send("\x1a")
    time.sleep(0.3)
    check(sh.run("echo inner").endswith("inner\n"))
    sh.send("exit\n")                # ends the inner shell
    sh.read_until(PROMPT)
    check(sh.run("echo outer") == "outer\n")
    sh.send("exit\n")                # proves that this one is the outer shell
    check(sh.exit_status() == 0)


def test_ctrl_z_signal_to_shell(sh, d):
    # SIGTSTP sent to the shell itself while a foreground process is running
    sh.send("sleep 100\n")
    time.sleep(0.4)
    os.kill(sh.pid, signal.SIGTSTP)
    sh.read_until(PROMPT)
    check(sh.run("echo ok") == "ok\n")


def test_ctrl_z_restores_terminal(sh, d):
    # a program that turned the echo off is killed, the shell turns it on again
    with open(d + "/raw.sh", "w") as f:
        f.write("stty -echo\nsleep 100\n")
    sh.send("sh raw.sh\n")
    time.sleep(0.5)
    sh.send("\x1a")
    sh.read_until(PROMPT)
    sh.send("echo abc\n")
    check("echo abc" in sh.read_until(PROMPT), "echo is still off")


def test_ctrl_z_foreground(sh, d):
    # the script writes the pid of itself and of its child
    with open(d + "/s.sh", "w") as f:
        f.write("sleep 100 &\necho $$ $! > pids\nwait\n")
    background = bg_pid(sh.run("sleep 100 &"))
    sh.send("sh s.sh\n")
    time.sleep(0.5)
    pids = [int(p) for p in read(d + "/pids").split()]
    check(len(pids) == 2 and all(alive(p) for p in pids))
    sh.send("\x1a")
    sh.read_until(PROMPT)
    check(all(wait_dead(p) for p in pids), "descendants must be killed too")
    check(alive(background), "^Z must not touch background processes")
    check(sh.run("echo ok") == "ok\n")
    os.kill(background, signal.SIGKILL)


def test_ctrl_z_background_safe(sh, d):
    pid = bg_pid(sh.run("sleep 100 &"))
    sh.send("\x1a")
    time.sleep(0.3)
    check(alive(pid), "^Z at the prompt must have no effect")
    os.kill(pid, signal.SIGKILL)


def test_fg(sh, d):
    pid = bg_pid(sh.run("sleep 1 &"))
    start = time.time()
    sh.run("fg %%%d" % pid)
    check(time.time() - start > 0.4, "fg must wait")
    check("no such background" in sh.run("fg %%%d" % pid))
    check("Usage" in sh.run("fg"))
    # ^Z works after fg
    pid = bg_pid(sh.run("sleep 100 &"))
    sh.send("fg %%%d\n" % pid)
    time.sleep(0.4)
    check(alive(pid))
    sh.send("\x1a")
    sh.read_until(PROMPT)
    check(wait_dead(pid))
    sh.send("exit\n")
    check(sh.exit_status() == 0)


def test_fg_reads_keyboard(sh, d):
    # cat in the background is stopped when it reads, fg must wake it up
    pid = bg_pid(sh.run("cat &"))
    time.sleep(0.3)
    sh.send("fg %%%d\n" % pid)
    time.sleep(0.3)
    sh.send("typed\n")
    sh.read_until("typed\r\ntyped")
    sh.send("\x04")
    sh.read_until(PROMPT)


def test_foreground_keyboard(sh, d):
    sh.send("cat\n")
    time.sleep(0.3)
    sh.send("abc\n")
    sh.read_until("abc\r\nabc")
    sh.send("\x04")
    sh.read_until(PROMPT)


def test_long_line(sh, d):
    text = "a" * 123               # "echo " + 123 = 128 characters
    check(sh.run("echo " + text) == text + "\n")
    check("cannot be longer" in sh.run("echo " + text + "a"))
    check(sh.run("echo ok") == "ok\n")


def test_ctrl_d(sh, d):
    sh.send("\x04")
    check(sh.exit_status() == 0)


def test_syntax_errors(sh, d):
    check("end of the line" in sh.run("sleep 5 & ls"))
    check("quote" in sh.run('echo "abc'))


failed = 0
for name, test in [(n, f) for n, f in list(globals().items()) if n.startswith("test_")]:
    with tempfile.TemporaryDirectory() as directory:
        shell = Shell(directory)
        try:
            test(shell, directory)
            print("[PASS]", name)
        except Exception as e:
            failed += 1
            tb = e.__traceback__.tb_next or e.__traceback__
            print("[FAIL] %s (line %d): %s" % (name, tb.tb_lineno, e))
        finally:
            shell.close()
sys.exit(1 if failed else 0)
