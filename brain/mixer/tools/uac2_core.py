# PlatformIO pre-script: the Teensy core with multichannel USB audio (../../scripture/brain/mixer/usbaudio.md).
#
# The framework's cores/teensy4 is copied into the build directory with the files in
# usbaudio/core laid over it, and the core is compiled from the copy: every source of the
# FrameworkArduino library is swapped for the copy's (a build middleware), and the copy comes
# first on the include path, so the core's own quoted includes ("usb_desc.h") and everyone
# else's find the changed headers. The installed framework is not touched.
import filecmp
import os
import shutil

Import("env")  # noqa: F821  (PlatformIO's SCons environment)

platform = env.PioPlatform()  # noqa: F821
core = env.BoardConfig().get("build.core")  # noqa: F821
original = os.path.join(platform.get_package_dir("framework-arduinoteensy"), "cores", core)
overlay = os.path.join(env.subst("$PROJECT_DIR"), "usbaudio", "core")  # noqa: F821
copy = os.path.join(env.subst("$BUILD_DIR"), "uac2-core")  # noqa: F821


def files(root):
    for base, _, names in os.walk(root):
        for n in names:
            path = os.path.join(base, n)
            yield os.path.relpath(path, root), path


def sync():
    """The copy: the framework's core, then the overlay; only files that differ are written."""
    wanted = dict(files(original))
    wanted.update(dict(files(overlay)))
    for rel, src in wanted.items():
        dst = os.path.join(copy, rel)
        if not os.path.exists(dst) or not filecmp.cmp(src, dst, shallow=False):
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(src, dst)
    for rel, path in list(files(copy)):
        if rel not in wanted:
            os.remove(path)


sync()
env.Prepend(CPPPATH=[copy])  # noqa: F821

framework_build = os.path.join(env.subst("$BUILD_DIR"), "FrameworkArduino")  # noqa: F821


def from_copy(env, node):
    path = node.get_path()
    if not path.startswith(framework_build + os.sep):
        return node
    rel = os.path.relpath(path, framework_build)
    source = os.path.join(copy, rel)
    if not os.path.exists(source):
        return node
    return env.Object(os.path.join(framework_build, "uac2", os.path.splitext(rel)[0] + ".o"), source)


env.AddBuildMiddleware(from_copy)  # noqa: F821
