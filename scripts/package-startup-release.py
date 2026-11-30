#!/usr/bin/env python3
"""Package the exact tested 0.4.15 APKs and their attributed startup evidence."""
import hashlib
import json
from pathlib import Path
import zipfile
from test_evidence import accepted, payload, source_inputs

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "verification"
VERSION = "0.4.15"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


binding = json.loads((OUT / "build-inputs.json").read_text())
assert binding["files"] == source_inputs(), "Source differs from tested build"
artifacts = json.loads((OUT / "startup-0.4.15-artifacts.json").read_text())
current = {}
for name, record in artifacts.items():
    apk = OUT / name
    assert sha(apk) == record["sha256"], name
    product = name.removesuffix("-0.4.15.apk")
    assert payload(apk) == binding["apkPayloads"][product], name
    assert record["signatureVerified"] and record["noDebugVendorFixtures"], name
    current[name] = sha(apk)

report_path = OUT / "selinux-0.4.15-results.json"
report = json.loads(report_path.read_text())
assert report["artifacts"] == current
passed = [key for key, row in report["cases"].items()
          if row.get("status") == "passed" and row.get("artifacts") == current]
assert len(passed) == 79
assert sum(key.startswith("M6-") for key in passed) == 64
for key in passed:
    row, attribution = accepted(report_path, key, current)
    assert row["buildInputsSHA256"] == sha(OUT / "build-inputs.json")
    assert row["apkPayloads"] == binding["apkPayloads"]
assert "L99-restored" in passed
vivo = json.loads((OUT / "vivo-startup-0.4.15-20261130.json").read_text())
assert vivo["physicalPreservation"]["moduleApkSha256"] == current["AppStateShield-0.4.15.apk"]
assert vivo["networkAtPhysicalAcceptance"]["activeHttpProxy"]
assert all(row["moduleSha256"] == current["AppStateShield-0.4.15.apk"]
           for row in vivo["targets"].values())
native = json.loads((OUT / "native-compat-20261130-results.json").read_text())
with zipfile.ZipFile(OUT / "AppStateShield-0.4.15.apk") as apk:
    assert hashlib.sha256(apk.read("lib/arm64-v8a/libnativecompat.so")).hexdigest() == native["nativecompatSHA256"]
    assert all(b"proxy trace api=" not in apk.read(name)
               for name in apk.namelist() if name.endswith(".dex"))

files = [
    "verification/RELEASE-0.4.15.md",
    "verification/AppStateShield-0.4.15.apk",
    "verification/AppStateVerifier-0.4.15.apk",
    "verification/GONGKAOLEIDA-CMCC-STARTUP-20261130.md",
    "verification/startup-0.4.15-artifacts.json",
    "verification/vivo-startup-0.4.15-20261130.json",
    "verification/selinux-0.4.15-results.json",
    "verification/native-compat-20261130-results.json",
    "verification/build-inputs.json",
    "verification/legacy/selinux-0.4.15-results-before-proxy-selector-fix-20261130.json",
    "verification/legacy/selinux-0.4.15-before-fixture-panel-fix-20261130.json",
    "verification/legacy/build-inputs-0.4.15-before-fixture-panel-fix-20261130.json",
    "verification/evidence/startup-20261130/gongkaoleida-emulator-warning.png",
    "verification/evidence/startup-20261130/china-mobile-emulator-warning.png",
    "verification/evidence/startup-20261130/proxy-callers.txt",
    "README.md", "PROJECT-RELATIONSHIPS.md", "AGENTS.md",
    "docs/TEST-MANUAL.md", "docs/TEST-EXECUTION-POLICY.md", "docs/ARCHITECTURE.md",
    "app/src/main/java/io/github/lwtdzh/appstateshield/IntegratedEntry.java",
    "app/src/main/java/io/github/lwtdzh/appstateshield/NativeLibraries.java",
    "app/src/main/java/io/github/lwtdzh/vpnstateshield/ProxyHooks.java",
    "app/src/main/cpp/nativecompat.cpp", "shared/native/code-view.h",
    "shared/test/NativeCompatTest.cpp", "shared/test/CompatVectorFixture.cpp",
    "verifier/src/main/java/io/github/lwtdzh/devicestateprobe/ProbeActivity.java",
    "scripts/selinux-test.py", "scripts/test_device.py", "scripts/test_evidence.py",
    "scripts/native-compat-test.py", "scripts/build-all.sh", "scripts/sign-apk.py",
    "scripts/package-startup-release.py",
]
archive = OUT / "AppStateShield-0.4.15-release.zip"
manifest = "".join(sha(ROOT / name) + "  " + name + "\n" for name in files)
with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    z.write(OUT / "RELEASE-0.4.15.md", "README.md")
    for name in files:
        z.write(ROOT / name, name)
    z.writestr("SHA256SUMS.txt", manifest)
with zipfile.ZipFile(archive) as z:
    assert z.testzip() is None
    for name in files:
        assert hashlib.sha256(z.read(name)).hexdigest() == sha(ROOT / name)
assets = [OUT / name for name in artifacts] + [archive]
sums = OUT / "AppStateShield-0.4.15-SHA256SUMS.txt"
sums.write_text("".join(sha(path) + "  " + path.name + "\n" for path in assets))
print("Verified 79 current cases, 64 combinations, native payload, vivo evidence and archive")
print("Release package: " + str(archive))
