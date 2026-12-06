#!/usr/bin/env python3
"""Build and run the ckb-next unit tests in several build variants.

Usage (from anywhere):
    python3 -B tests/run_variants.py [--variants default,m32,san,clang,cov] [--jobs N]

Every variant is configured and built outside the checkout, in
<build root>/<variant> (default build root: ../ckb-next-test-build next to the
checkout, or $CKB_TEST_BUILD_ROOT). Only the test targets are built.

Variants:
    default  GCC, debug build (-O0), all tests
    m32      GCC with -m32 (32-bit size_t / long / pointers), daemon tests only
             (the GUI needs a 32-bit Qt); skipped if the compiler cannot build -m32
    san      GCC with AddressSanitizer and UndefinedBehaviorSanitizer, all tests;
             any sanitizer report fails the test (-fno-sanitize-recover=all)
    clang    clang / clang++, all tests
    cov      GCC with --coverage, all tests, then a function coverage summary of the
             code under test (gcov)

Exit code: 0 when no variant failed and at least one passed (a skipped variant is
reported and does not fail on its own), 1 otherwise. Logs: <build root>/<variant>/*.log. Standard library only.
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DAEMON_TESTS = ["test_device_bragi", "test_keymap_darkstar", "test_command"]
GUI_TESTS = ["test_darkstar_gui", "test_gesturewidget"]

SAN_FLAGS = "-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
# C++: the vptr check needs the type information of every class keyaction.cpp calls into,
# and test_darkstar_gui links that file without those classes (tests/gui/keyaction_stubs.cpp)
SAN_CXX_FLAGS = SAN_FLAGS + " -fno-sanitize=vptr"
VARIANTS = {
    "default": {"cc": "gcc", "cxx": "g++", "flags": "", "gui": True},
    "m32": {"cc": "gcc", "cxx": "g++", "flags": "-m32", "gui": False},
    "san": {"cc": "gcc", "cxx": "g++", "flags": SAN_FLAGS, "cxxflags": SAN_CXX_FLAGS, "gui": True},
    "clang": {"cc": "clang", "cxx": "clang++", "flags": "", "gui": True},
    "cov": {"cc": "gcc", "cxx": "g++", "flags": "--coverage", "gui": True},
}

# Functions reported by the cov variant (start of gcov's demangled function name)
COVERED_FUNCTIONS = [
    "cmd_gesture_bragi", "log_darkstar_gestures", "setactive_bragi", "readcmd",
    "notify_darkstar_activity",
    "process_input_urb", "corsair_bragi_mousecopy", "patchkeys",
    "macroKeyFromEvdev", "MacroKeyDelegate::eventFilter",
    "KeyAction::defaultAction", "GestureWidget::",
]


def run(cmd, log, cwd=None, env=None):
    with open(log, "w") as out:
        out.write("$ " + " ".join(cmd) + "\n")
        out.flush()
        return subprocess.call(cmd, stdout=out, stderr=subprocess.STDOUT, cwd=cwd, env=env)


def compiler_supports(cc, flags):
    """True if the C compiler can build and link a program with these flags."""
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, "probe.c")
        with open(src, "w") as f:
            f.write("#include <pthread.h>\nint main(void){ return 0; }\n")
        cmd = [cc] + flags.split() + [src, "-o", os.path.join(tmp, "probe"), "-lpthread"]
        return subprocess.call(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) == 0


def coverage_summary(build_dir):
    """Function coverage of the code under test from the cov build's .gcda files."""
    lines = []
    gcda = []
    for root, _dirs, files in os.walk(os.path.join(build_dir, "tests")):
        gcda += [os.path.join(root, f) for f in files if f.endswith(".gcda")]
    if not gcda:
        return ["no coverage data found"]
    best = {}
    for data in gcda:
        out = subprocess.run(["gcov", "-f", "-m", "-n", "-o", os.path.dirname(data), data],
                             capture_output=True, text=True, cwd=build_dir).stdout
        for m in re.finditer(r"Function '([^']+)'\nLines executed:([\d.]+)% of (\d+)", out):
            name, pct, total = m.group(1), float(m.group(2)), int(m.group(3))
            # Only the functions under test: not Qt's template code, the tests or lambdas
            if any(name.startswith(key) for key in COVERED_FUNCTIONS) and "lambda" not in name:
                # The same name can be a test fake in another program (cmd_gesture_bragi in
                # test_command): keep the largest function, i.e. the real one
                if name not in best or (total, pct) > (best[name][1], best[name][0]):
                    best[name] = (pct, total)
    for name in sorted(best):
        pct, total = best[name]
        lines.append("  %6.1f %% of %4d lines  %s" % (pct, total, name))
    return lines


def run_variant(name, build_root, jobs):
    cfg = VARIANTS[name]
    build_dir = os.path.join(build_root, name)
    if not shutil.which(cfg["cc"]) or not shutil.which(cfg["cxx"]):
        return "SKIPPED", ["%s / %s not found" % (cfg["cc"], cfg["cxx"])]
    if not compiler_supports(cfg["cc"], cfg["flags"]):
        return "SKIPPED", ["%s cannot build with '%s'" % (cfg["cc"], cfg["flags"])]
    if name == "cov" and not shutil.which("gcov"):
        return "SKIPPED", ["gcov not found"]
    os.makedirs(build_dir, exist_ok=True)
    configure = [
        "cmake", "-S", REPO, "-B", build_dir,
        "-DCMAKE_BUILD_TYPE=Debug", "-DWITH_TESTS=ON",
        "-DSAFE_INSTALL=OFF", "-DSAFE_UNINSTALL=OFF",
        "-DWITH_GUI=" + ("ON" if cfg["gui"] else "OFF"),
        "-DCMAKE_C_COMPILER=" + cfg["cc"], "-DCMAKE_CXX_COMPILER=" + cfg["cxx"],
        "-DCMAKE_C_FLAGS=" + cfg["flags"], "-DCMAKE_CXX_FLAGS=" + cfg.get("cxxflags", cfg["flags"]),
        "-DCMAKE_EXE_LINKER_FLAGS=" + cfg["flags"],
    ]
    if run(configure, os.path.join(build_dir, "configure.log")):
        return "FAILED", ["configure failed: see configure.log"]
    targets = DAEMON_TESTS + (GUI_TESTS if cfg["gui"] else [])
    build = ["cmake", "--build", build_dir, "--parallel", str(jobs), "--target"] + targets
    if run(build, os.path.join(build_dir, "build.log")):
        return "FAILED", ["build failed: see build.log"]
    if name == "cov":
        for root, _dirs, files in os.walk(build_dir):
            for f in files:
                if f.endswith(".gcda"):
                    os.remove(os.path.join(root, f))
    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=1:abort_on_error=0"
    env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=1"
    test_log = os.path.join(build_dir, "ctest.log")
    code = run(["ctest", "--test-dir", build_dir, "--output-on-failure"], test_log, env=env)
    with open(test_log) as f:
        text = f.read()
    # ctest prints "100% tests passed out of 4" or "75% tests passed, 1 tests failed out of 4"
    m = re.search(r"(\d+)% tests passed(?:, (\d+) tests failed)? out of (\d+)", text)
    detail = [m.group(0)] if m else ["no ctest summary: see ctest.log"]
    if code or not m or int(m.group(2) or 0):
        return "FAILED", detail
    if name == "cov":
        detail.append("function coverage of the code under test:")
        detail += coverage_summary(build_dir)
    return "PASSED", detail


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--variants", default=",".join(VARIANTS))
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--build-root", default=os.environ.get(
        "CKB_TEST_BUILD_ROOT", os.path.join(os.path.dirname(REPO), "ckb-next-test-build")))
    args = parser.parse_args()
    names = [v.strip() for v in args.variants.split(",") if v.strip()]
    unknown = [v for v in names if v not in VARIANTS]
    if unknown:
        parser.error("unknown variant(s): " + ", ".join(unknown))
    build_root = os.path.abspath(args.build_root)
    if os.path.commonpath([build_root, REPO]) == REPO:
        parser.error("the build root must be outside the checkout")
    failed = False
    passed = 0
    for name in names:
        result, detail = run_variant(name, build_root, args.jobs)
        print("%-8s %s" % (name, result))
        for line in detail:
            print("         " + line)
        failed |= result == "FAILED"
        passed += result == "PASSED"
    print("logs: " + build_root)
    if not passed:
        print("no variant passed")
    return 1 if failed or not passed else 0


if __name__ == "__main__":
    sys.exit(main())
