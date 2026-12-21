"""Inspect both private acknowledgment bytes and customer HTML in a fresh lab."""
import subprocess

for station in (1, 2, 3):
    wire = bytes([0, 192, 0, 2, station+1, 2, 171, 0, 0, 0, station])
    result = subprocess.run(["./portal_worker"], input=wire, capture_output=True, timeout=5)
    assert result.returncode == (3 if station == 3 else 0)
    if station == 3:
        assert not result.stdout
        continue
    size, data = result.stdout.split(b"\n", 1)
    proof, page = data[:int(size)], data[int(size):]
    assert bool(proof) == (station == 1)
    assert b"0123456789" not in data and "গ্রাহক".encode() not in proof
    assert "পরীক্ষা নেট".encode() in page and b"tel:+8801700000000" in page
print("PASS saved portal support and private proof minimization")
