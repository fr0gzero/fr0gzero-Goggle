#!/usr/bin/env python3
"""Put single fr0gOS features into a checkout of the HDZero goggle firmware.

    python3 -I agent-kit/apply.py --list
    python3 -I agent-kit/apply.py --target ../my-goggle race              # add one feature
    python3 -I agent-kit/apply.py --target ../my-goggle monsters fix-battery-3s
    python3 -I agent-kit/apply.py --target ../my-goggle race --check      # change nothing, say what would happen
    python3 -I agent-kit/apply.py --target ../my-goggle --remove          # take everything out again

It copies files and applies patches into the target's source tree. It builds nothing, writes nothing to an SD card and
never talks to goggles. Everything it needs to know is in features.json beside it.
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
STATE = "agent-kit-applied.json"
FLAGS = "-mcpu=cortex-a7 -mfpu=neon-vfpv4 -fno-math-errno -Wno-psabi"


def stop(message):
    sys.exit("apply.py: " + message)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def git(where, *args):
    return subprocess.run(["git", "-C", str(where), *args], capture_output=True, text=True)


def patch_files(patch):
    return [line[6:] for line in patch.read_text().splitlines() if line.startswith("+++ b/")]


def resolve(manifest, names):
    """Feature names -> (components, features), dependencies first."""
    components, features = [], []
    for name in names:
        if name not in manifest["features"]:
            stop("no feature called '%s'. See --list." % name)
        feature = manifest["features"][name]
        for need in feature.get("requires", []):
            if need not in components:
                components.append(need)
        features.append(name)
    return components, features


def already_fixed(target, feature):
    mark = feature.get("already_fixed_if")
    if not mark:
        return None
    path = target / mark["file"]
    if path.is_file() and mark["contains"] in path.read_text(errors="replace"):
        return mark.get("since", "this source")
    return None


def plan_patches(target, patches):
    """Try the patches, in order, on a copy of the files they touch. Returns the ones that still need applying."""
    todo = []
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        git(tmp, "init", "-q")
        copied = set()
        for patch in patches:
            for name in patch_files(patch):
                if name not in copied and (target / name).is_file():
                    (tmp / name).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(target / name, tmp / name)
                    copied.add(name)
        for patch in patches:
            if git(tmp, "apply", "--reverse", "--check", str(patch)).returncode == 0:
                print("  already in the source: %s" % patch.name)
                continue
            result = git(tmp, "apply", str(patch))
            if result.returncode != 0:
                stop(
                    "%s does not fit this source:\n%s\n"
                    "Nothing was changed. Make the same edits by hand: open the patch, find the named functions in your\n"
                    "tree (the guide of the feature lists every hook), and keep each edit inside its #if guard."
                    % (patch.relative_to(REPO), result.stderr.strip())
                )
            todo.append(patch)
    return todo


def check_target(target):
    if not (target / "CMakeLists.txt").is_file() or not (target / "src/core/main.c").is_file():
        stop("%s does not look like the HDZero goggle firmware (no CMakeLists.txt and src/core/main.c)." % target)
    top = git(target, "rev-parse", "--show-toplevel")
    if top.returncode != 0 or Path(top.stdout.strip()).resolve() != target:
        stop("the target must be the top of its own git checkout, so that every change can be seen and undone.")
    if (target / "src/core/fr0g_apex.c").is_file():
        stop("this tree already is fr0gOS. Use the kit on HDZero's firmware or on your own fork of it.")


def describe_base(target, manifest):
    base = manifest["upstream"]["base_commit"]
    head = git(target, "rev-parse", "--short", "HEAD").stdout.strip()
    if git(target, "merge-base", "--is-ancestor", base, "HEAD").returncode == 0:
        print("Target at %s, which contains the kit's base %s (%s)." % (head, base, manifest["upstream"]["base_version"]))
    else:
        print("WARNING: target at %s does not contain the kit's base commit %s. It may still fit; nobody has tried." % (head, base))


def write_cmake(target, manifest, components, features):
    defines, app, record, plain, fast = [], [], [], [], []
    for unit in [manifest["components"][c] for c in components] + [manifest["features"][f] for f in features]:
        if unit.get("kind") in ("fix", "widget"):
            continue
        defines += [d for d in unit.get("defines", []) if d not in defines]
        app += [s for s in unit.get("app_sources", []) if s not in app]
        record += [s for s in unit.get("record_sources", []) if s not in record]
        for entry in unit.get("files", []):
            name = entry if isinstance(entry, str) else entry["to"]
            if name.endswith(".c"):
                (fast if name.startswith("src/ar/") else plain).append(name)
    lines = [
        "# Written by fr0gOS agent-kit/apply.py. Features: %s" % " ".join(features),
        "# Delete this file and the lines it feeds in CMakeLists.txt do nothing.",
        "if(EMULATOR_BUILD)",
        '  message(FATAL_ERROR "fr0g kit: there is no emulator build of these features")',
        "endif()",
        "add_definitions(%s)" % " ".join("-D%s=1" % d for d in defines),
        "set(KIT_SRC_APP\n  %s)" % "\n  ".join(app),
        "set(KIT_SRC_RECORD\n  %s)" % "\n  ".join(record),
        'set_source_files_properties(\n  %s\n  PROPERTIES COMPILE_FLAGS "-ffast-math %s")' % ("\n  ".join(sorted(set(fast))), FLAGS),
        'set_source_files_properties(\n  %s\n  PROPERTIES COMPILE_FLAGS "%s")' % ("\n  ".join(sorted(set(plain))), FLAGS),
    ]
    (target / "kit.cmake").write_text("\n".join(lines) + "\n")


def remove(target):
    state_path = target / STATE
    if not state_path.is_file():
        stop("no %s in the target: there is nothing this script put there." % STATE)
    state = json.loads(state_path.read_text())
    for name in reversed(state["patches"]):
        patch = REPO / name
        result = git(target, "apply", "--reverse", str(patch))
        print(("  taken out: %s" if result.returncode == 0 else "  COULD NOT take out %s (was the source edited since?)") % name)
    for name, digest in state["files"].items():
        path = target / name
        if path.is_file() and sha(path) == digest:
            path.unlink()
        elif path.is_file():
            print("  left alone, changed since it was copied: %s" % name)
    for name in ("kit.cmake", STATE):
        (target / name).unlink(missing_ok=True)
    print("Done. Check with: git -C %s status" % target)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("features", nargs="*")
    parser.add_argument("--target")
    parser.add_argument("--list", action="store_true", help="what there is")
    parser.add_argument("--check", action="store_true", help="change nothing")
    parser.add_argument("--remove", action="store_true", help="take out everything this script put in")
    args = parser.parse_args()
    manifest = json.loads((HERE / "features.json").read_text())

    if args.list:
        for name, feature in manifest["features"].items():
            print("%-28s %-7s %s" % (name, feature["kind"], feature["title"]))
        print("\nNot separable yet: %s" % ", ".join(manifest["not_separable_yet"]))
        return
    if not args.target:
        parser.error("--target is needed")
    target = Path(args.target).resolve()
    check_target(target)
    if args.remove:
        remove(target)
        return
    if not args.features:
        parser.error("name at least one feature, or use --list")

    state = {"features": [], "files": {}, "patches": []}
    if (target / STATE).is_file():
        state = json.loads((target / STATE).read_text())
    names = list(dict.fromkeys(state["features"] + args.features))
    components, features = resolve(manifest, names)
    describe_base(target, manifest)

    units = [manifest["components"][c] for c in components] + [manifest["features"][f] for f in features]
    copies = []
    for unit in units:
        for entry in unit.get("files", []):
            source, dest = (entry, entry) if isinstance(entry, str) else (entry["from"], entry["to"])
            have = target / dest
            if have.is_file() and have.read_bytes() == (REPO / source).read_bytes():
                continue
            if have.is_file() and (dest not in state["files"] or sha(have) != state["files"][dest]):
                stop("%s is already in the target and is different. Nothing was changed. Merge it by hand." % dest)
            copies.append((REPO / source, dest))

    patches = []
    if "tracker-core" in components:
        patches.append(HERE / "hooks.patch")
    for name in features:
        feature = manifest["features"][name]
        if feature["kind"] == "fix":
            since = already_fixed(target, feature)
            if since:
                print("  %s: already fixed (%s), skipped" % (name, since))
                continue
            patches.append(REPO / feature["patch"])
    todo = plan_patches(target, patches)

    print("Features: %s" % " ".join(features))
    print("Files to copy: %d. Patches to apply: %s" % (len(copies), ", ".join(p.name for p in todo) or "none"))
    if args.check:
        print("--check: nothing was changed.")
        return

    for patch in todo:
        result = git(target, "apply", str(patch))
        if result.returncode != 0:
            stop("%s failed after it had passed the trial: %s" % (patch.name, result.stderr.strip()))
        state["patches"].append(str(patch.relative_to(REPO)))
    for source, dest in copies:
        (target / dest).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target / dest)
        state["files"][dest] = sha(target / dest)
    if "tracker-core" in components:
        write_cmake(target, manifest, components, features)
    state["features"] = features
    (target / STATE).write_text(json.dumps(state, indent=1) + "\n")

    print("\nDone. Now:")
    if "tracker-core" in components:
        print("  build and pack the card folder:  %s/build.sh %s <empty folder>" % (HERE, target))
    else:
        print("  build:  cd %s && bash setup.sh automated_build && make -C build_goggle2 -j4 HDZGOGGLE record" % target)
    for guide in dict.fromkeys(manifest["features"][name]["guide"] for name in features):
        print("  read:   %s" % guide)


if __name__ == "__main__":
    main()
