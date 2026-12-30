"""Offline integrity test. Never launches a goggle command."""
from hashlib import sha256
from pathlib import Path
import re
root=Path(__file__).resolve().parent
entries=(root/'SHA256SUMS.txt').read_text().splitlines()
for line in entries:
    want,leaf=line.split('  ',1)
    path=(root/leaf).resolve()
    if root not in path.parents or not path.is_file() or sha256(path.read_bytes()).hexdigest()!=want:
        raise ValueError('Missing or changed file '+leaf)
for line in (root/'transfer/pair-12.1.txt').read_text().splitlines():
    want,leaf=line.split('  ',1)
    data=(root/'release'/leaf).read_bytes()
    if data[:6]!=b'\x7fELF\x01\x01' or data[18:20]!=b'\x28\0' or sha256(data).hexdigest()!=want.lower():
        raise ValueError('Invalid ARM program '+leaf)
report=(root/'model/tests121c.txt').read_text()
identity=sha256((root/'release/HDZGOGGLE.new').read_bytes()).hexdigest()
if report.count(identity)!=4 or report.count('  PASS')!=4 or '  FAIL' in report:
    raise ValueError('Unexpected model results')
full=(root/'checks/full.log').read_text()
assert identity in full and 'PASS release binary' in full
assert (root/'checks/ui.log').read_text().count('PASS ')==90
for f in ('starts.txt','arm-test.txt'):
    assert 'Failures 0' in (root/'checks'/f).read_text()
for doc in ('START_HERE.md','HARDWARE.md','EVIDENCE.md'):
    for path in re.findall(r'\]\(([^)]+)\)',(root/doc).read_text(encoding='utf8')):
        if '://' not in path and not (root/path).is_file():
            raise ValueError('Missing link '+path)
print('PASS',len(entries),'package hashes, paired ARM files, model identities and document links')

