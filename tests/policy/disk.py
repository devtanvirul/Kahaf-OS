"""Terminate the entire emulated machine five times without guest shutdown."""
import os
import signal
import subprocess

assert os.getuid() != 0
common = ["qemu-system-aarch64", "-machine", "virt", "-cpu", "cortex-a53",
          "-m", "256M", "-display", "none", "-serial", "stdio", "-monitor", "none",
          "-no-reboot", "-nic", "none", "-kernel", "generic-kernel.bin",
          "-initrd", "diskram", "-drive", "if=none,id=lab,file=state.raw,format=raw,cache=none",
          "-device", "virtio-blk-pci,drive=lab", "-append"]
retained = []
paired = scoped = rolled_back = False
for stage, marker in (("pay", "CUT_COMMITTED"), ("dirty", "CUT_UNCOMMITTED"),
                      ("paircut", "CUT_PAIR_STAGED"), ("scopecut", "CUT_SCOPE_STAGED"),
                      ("exchange", "CUT_SCOPE_EXCHANGED"), ("verify", "DISK_RECOVERY_PASS")):
    args = f"console=ttyAMA0 rdinit=/disk-init kahaf_disk=1 stage={stage} panic=1 quiet"
    with subprocess.Popen(common + [args], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as vm:
        try:
            for raw in vm.stdout:
                line = raw.decode(errors="replace").strip()
                print(line)
                if stage == "verify" and line.startswith("PASS scoped interruption,"):
                    rolled_back = True
                if stage == "verify" and line.startswith("PASS scoped pair retained receipt"):
                    scoped = True
                if stage == "verify" and line.startswith("PASS paired ext4 restart,"):
                    paired = True
                if line.startswith("RETAINED "):
                    retained.append(line)
                if line == marker:
                    if stage != "verify":
                        vm.kill()
                        assert vm.wait(timeout=10) == -signal.SIGKILL
                    else:
                        assert vm.wait(timeout=10) == 0
                    break
                if "Kernel panic" in line:
                    raise RuntimeError(stage)
            else:
                raise RuntimeError("missing " + marker)
        finally:
            if vm.poll() is None:
                vm.kill()
assert rolled_back, "missing scoped rollback verification"
assert paired, "missing paired recovery verification"
assert scoped, "missing scoped retention verification"
assert len(retained) == 2 and retained[0] == retained[1], retained
print("PASS payment survived all five cuts, replay rejected, hot journal recovered")
