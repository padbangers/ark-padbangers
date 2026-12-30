Import("env")

import io
import shutil
import urllib.request
import zipfile
from pathlib import Path

# The Teensy Audio engine here needs the same framework the author builds
# the official firmware with (see README):
#   1. Teensyduino 1.59 (platform teensy@5.0.0, pinned in platformio.ini)
#   2. its teensy4 core swapped for h4yn0nnym0u5e's "dynamic-updates" fork,
#      at the last commit before it was synced to Teensyduino 1.62 (the
#      author's 1.01 hex still carries the pre-1.62 boot config block)
#   3. the hand-modified core/USBHost files from
#      "framework-patches/" copied on top
# The Audio library (h4yn0nnym0u5e's dynamic-updates fork with the author's
# changes) lives in lib/Audio, which takes priority over the framework copy.
# PlatformIO always installs the stock framework, so we do all of this before
# every build. Step 2 is skipped once the pinned fork is in place.

FORKS = [
    # (GitHub repo, commit, folder inside the repo, framework folder it replaces)
    ("h4yn0nnym0u5e/cores", "b253dd5f24f486b0de066b421ee6e86f5480ced9", "teensy4", "cores/teensy4"),
]
MARKER = ".tukra_fork_commit"

project_dir = Path(env.subst("$PROJECT_DIR"))
patch_dir = project_dir / "framework-patches"

framework_dir = Path(env.PioPlatform().get_package_dir("framework-arduinoteensy"))
core_dir = framework_dir / "cores" / "teensy4"


def install_fork(repo, commit, subdir, target):
    dest = framework_dir / target
    marker = dest / MARKER
    if marker.is_file() and marker.read_text().strip() == commit:
        return
    url = f"https://codeload.github.com/{repo}/zip/{commit}"
    print(f"[patch_framework] downloading {repo}@{commit[:7]}")
    with urllib.request.urlopen(url, timeout=120) as resp:
        archive = zipfile.ZipFile(io.BytesIO(resp.read()))
    prefix = f"{repo.split('/')[1]}-{commit}/" + (f"{subdir}/" if subdir else "")
    if dest.exists():
        shutil.rmtree(dest)
    for info in archive.infolist():
        if info.is_dir() or not info.filename.startswith(prefix):
            continue
        out = dest / info.filename[len(prefix):]
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes(archive.read(info))
    if not dest.is_dir():
        raise RuntimeError(f"[patch_framework] '{subdir}' not found in {repo}@{commit}")
    marker.write_text(commit + "\n")
    print(f"[patch_framework] installed {repo}@{commit[:7]} into {dest}")


for fork in FORKS:
    install_fork(*fork)

PATCHES = {
    "AudioStream.h": core_dir / "AudioStream.h",
    "AudioStream.cpp": core_dir / "AudioStream.cpp",
    "MassStorageDriver.cpp": framework_dir / "libraries" / "USBHost_t36" / "MassStorageDriver.cpp",
    # lectura FIFO por SDIO: sin esto el loop se cuelga 1 s de vez en cuando con muchos SAMPLE_PLAYER (READ_FIFO)
    "SdioTeensy.cpp": framework_dir / "libraries" / "SdFat" / "src" / "SdCard" / "SdioTeensy.cpp",
}

for name, dest in PATCHES.items():
    src = patch_dir / name
    if not src.is_file():
        print(f"[patch_framework] WARNING: missing patch source {src}")
        continue
    if not dest.parent.is_dir():
        print(f"[patch_framework] WARNING: target dir missing {dest.parent}, skipping {name}")
        continue
    shutil.copyfile(src, dest)
    print(f"[patch_framework] patched {dest}")


# Lines added to framework headers, for the functions of the patched files above. Each one is added once, after its anchor.
LINES_MARK = "// Padbangers: "
ADDED_LINES = [
    # Session REC: write without waiting (MassStorageDriver.cpp)
    (framework_dir / "libraries" / "USBHost_t36" / "USBHost_t36.h",
     "    bool writeSectors(uint32_t sector, const uint8_t* src, size_t ns);\n",
     "    " + LINES_MARK + "write without waiting, see framework-patches/MassStorageDriver.cpp\n"
     "    enum : uint8_t {WRITE_IDLE, WRITE_BUSY, WRITE_DONE, WRITE_FAILED};\n"
     "    bool writeStart(uint32_t sector, const uint8_t* src, uint16_t count);\n"
     "    uint8_t writePoll();\n"
     "    bool writeActive() const { return _asyncStage != 0; }\n"
     "    volatile uint8_t unplugs = 0;   // times that a drive has been unplugged\n"
     "private:\n"
     "    volatile uint8_t _asyncStage = 0;\n"
     "    const uint8_t* _asyncSrc = nullptr;\n"
     "    msCommandBlockWrapper_t _asyncCBW __attribute__ ((aligned(32)));\n"
     "    msCommandStatusWrapper_t _asyncCSW __attribute__ ((aligned(32)));\n"
     "public:\n"),
    # Session REC writes the sectors itself: an exFAT file also stores up to where its content counts
    (framework_dir / "libraries" / "SdFat" / "src" / "ExFatLib" / "ExFatFile.h",
     "  uint64_t validLength() const {return m_validLength;}\n",
     "  " + LINES_MARK + "after preAllocate(), all of the file counts as written\n"
     "  void markAllValid() { m_validLength = m_dataLength; m_flags |= FILE_FLAG_DIR_DIRTY; }\n"),
    (framework_dir / "libraries" / "SdFat" / "src" / "FsLib" / "FsFile.h",
     "           m_xFile ? m_xFile->preAllocate(length) : false;\n  }\n",
     "  " + LINES_MARK + "see ExFatFile::markAllValid(); FAT does not need it\n"
     "  void markAllValid() { if (m_xFile) m_xFile->markAllValid(); }\n"),
]

for header, anchor, lines in ADDED_LINES:
    text = header.read_text()
    if lines in text:
        continue
    if LINES_MARK in text:
        raise RuntimeError(f"[patch_framework] {header} has other added lines: reinstall the framework package")
    if text.count(anchor) != 1:
        raise RuntimeError(f"[patch_framework] anchor not found in {header}")
    header.write_text(text.replace(anchor, anchor + lines))
    print(f"[patch_framework] lines added to {header}")
