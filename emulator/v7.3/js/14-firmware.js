let fw = {
    choice: 'good',
    keep: true,
    step: 0
  },
  busy = false;
function nextVersion() {
  let n = version().split('.').map(Number);
  return n[0] + '.' + n[1] + '.' + (n[2] + 1);
}
function resetUpdate() {
  fw = {
    choice: 'good',
    keep: true,
    step: 0
  };
}
function fwChoose(choice) {
  fw.choice = choice;
  fw.step = 0;
  fw.file = null;
  render();
}
function inspectBin(x) {
  let f = x.files[0];
  if (!f) return;
  fw.file = {
    name: f.name,
    bytes: f.size
  };
  fw.choice = 'local';
  fw.step = 0;
  render();
}
function fwCheck() {
  fw.step = 1;
  render();
}
function fwPlan(keep) {
  fw.keep = keep;
  render();
}
function fwStore() {
  let old = localStorage.getItem(key + 'upgrade');
  if (old && !confirm('Replace the previous pre-update backup?')) return false;
  localStorage.setItem(key + 'upgrade', JSON.stringify({
    ...s,
    release: version()
  }));
  return true;
}
function takeUpdateBackup() {
  try {
    if (fwStore()) done('Pre-update backup saved');
  } catch {
    alert('Browser storage unavailable. Backup was not saved.');
  }
}
function backupData() {
  try {
    return JSON.parse(localStorage.getItem(key + 'upgrade'));
  } catch {
    return null;
  }
}
function recoverUpdate() {
  let back = backupData();
  if (!back || !confirm('Replace the current network and customer data with the pre-update backup? The current firmware version will stay.')) return;
  let ver = version(),
    boots = s.boots;
  s = back;
  s.release = ver;
  s.boots = boots;
  who = sel = 0;
  step = 0;
  resetUpdate();
  save('Pre-update backup restored');
  go(0);
}
function clearUpdate() {
  if (!confirm('Delete the pre-update backup from this browser?')) return;
  try {
    localStorage.removeItem(key + 'upgrade');
    done('Update backup removed');
  } catch {
    alert('Storage unavailable');
  }
}
function firmware() {
  let ver = version(),
    next = nextVersion(),
    good = fw.choice === 'good',
    local = fw.choice === 'local',
    bk = backupData(),
    name = local ? fw.file.name : 'kahaf-' + next + '-' + (fw.choice === 'model' ? 'other-board' : 'wr3000s-v1') +
      '-sysupgrade.bin';
  let result = good ? 'Demo checks passed' : local ? !/\.bin$/i.test(name) ? 'Select a .bin file' :
    !fw.file.bytes ? 'Empty file' : 'Unverified file · installation blocked' : fw.choice === 'model' ?
    'Wrong model · blocked' : 'Integrity check failed · blocked';
  let source = div('fwSamples', [['good', 'Compatible'], ['model', 'Wrong model'], ['broken',
    'Corrupted']].map(([id, n]) => btn(n, 'fwChoose("' + id + '")', fw.choice === id ? 'soft' : '')).join(''));
  let box = div('fileSlot', ic('drive') + '<div class="break">' + bold(e(name)) + small(local ?
    fw.file.bytes.toLocaleString() + ' bytes · Local metadata only' : '15.2 MiB · Simulated image') + '</div>') +
    '<label class="browseFile">' + ic('up') +
    ' Choose local .bin<input type="file" accept=".bin" onchange="inspectBin(this)"></label>' +
    small('Local files stay on your device. Only the file name and size are read. Use a sample for the complete simulation.');
  let verify = fw.step === 0 ? div('gap', btn('Verify BIN ' + ic('right'), 'fwCheck()', 'primary')) : div('gap',
      chip(result, good ? 'ok' : 'bad') + (local ?
    note('This offline demo cannot verify a real firmware signature or compatibility. Select Compatible to try the update.') :
    line('Model & layout', fw.choice === 'model' ? chip('Mismatch', 'bad') : chip('Match', 'ok')) +
    line('Demo signature & checksum', fw.choice === 'broken' ? chip('Failed', 'bad') : chip('Pass', 'ok'))));
  let choose = card('2. Installation mode', div('planOptions', [[true, 'Keep settings & data',
    'Keep network, billing, devices and traffic.'], [false, 'Clean install',
    'Restart setup with an empty database.']].map(([keep, t, h]) => btn('<span>' + bold(t) + small(h) +
    '</span>' + (fw.keep === keep ? ic('check') : ''), 'fwPlan(' + keep + ')', fw.keep === keep ? 'selected' :
    '')).join('')) + note('A separate browser backup is saved before the simulated reboot. Passwords are session-only.') + (fw.step === 1 && good ?
    btn('Review update', 'reviewUpdate()', 'primary') : small('Verify a compatible sample to continue.')));
  return div('fwHero', div('eyebrow', 'FIRMWARE &nbsp; / &nbsp; OFFLINE SIMULATION') + '<h2>' + machine +
    '</h2>' + row(chip('Current v' + ver, 'ok') + ic('right') + chip('Demo v' + next)) +
    small('Standard layout · mediatek / filogic · No hardware changes')) + (fw.step === 2 ? card('Update complete',
      chip('Running v' + ver, 'ok') + note('Demo reboot complete. ' + s.users.length + ' customers and ' +
    s.dev.length + ' devices retained.') + btn('Try another update', 'resetUpdate();render()')) : div('grid',
      card('1. Choose firmware', source + box + verify) + choose)) + card('Pre-update backup', (bk ?
    line('Saved version', 'v' + (bk.release || '6.0.0') + ' · ' + fmt(bk.date)) + line('Data', bk.users.length +
    ' customers · ' + bk.pay.length + ' payments') :
    small('No backup yet. Stored in this browser separately from the System snapshot.')) + div('row gap',
      btn('Back up now', 'takeUpdateBackup()') + (bk ? btn('Restore data', 'recoverUpdate()') + btn('Delete backup',
      'clearUpdate()', 'mini remove') : '')));
}
function reviewUpdate() {
  if (fw.choice !== 'good' || fw.step !== 1) return;
  modal('Review update', line('Model', machine) + line('Firmware', version() + ' → ' + nextVersion()) +
    line('Mode', fw.keep ? 'Keep settings & data' : 'Clean install') + note((fw.keep ? 'Retain' : 'Clear') + ' ' +
    s.users.length + ' customers, ' + s.dev.length + ' devices and ' + s.pay.length +
    ' payment records. A new backup will replace any previous pre-update backup.') + form('performUpdate', (fw.keep ?
    '' : field('Type CLEAN to reset the demo', 'phrase', '', 'text', 'required pattern="CLEAN"')) + div('gap',
      between(btn('Cancel', 'closeBox()'), sub('Simulate update')))));
}
function performUpdate(o) {
  if (busy || fw.choice !== 'good' || fw.step !== 1 || !fw.keep && o.phrase !== 'CLEAN') return;
  try {
    localStorage.setItem(key + 'upgrade', JSON.stringify({
      ...s,
      release: version()
    }));
  } catch {
    return alert('Backup failed. Update stopped.');
  }
  busy = true;
  let next = nextVersion(),
    keep = fw.keep;
  $('box').innerHTML = '<h2>Simulating update</h2><div class="gap" id="phase">Backup saved</div><div class="bar"><i id="install" style="width:18%"></i></div>' +
    small('No firmware is written to a router.');
  let index = 0,
    timer = setInterval(() => {
      index++;
      if (index < 4) {
        $('phase').textContent = ['', 'Preparing image', 'Applying demo settings', 'Restarting emulator'][index];
        $('install').style.width = 22 + index * 25 + '%';
        return;
      }
      clearInterval(timer);
      let newState = keep ? JSON.parse(JSON.stringify(s)) : base();
      newState.release = next;
      newState.boots = s.boots + 1;
      newState.last = now() + ' · Update';
      newState.lastInstall = keep ? 'Keep settings' : 'Clean install';
      if (!keep) newState.sample = 'No customers';
      try {
        localStorage.setItem(key, JSON.stringify(newState));
      } catch {
        busy = false;
        closeBox();
        alert('Storage error. Your current state is unchanged.');
        return;
      }
      s = newState;
      busy = false;
      resetUpdate();
      step = 0;
      sel = who = 0;
      profile = 0;
      fw.step = keep ? 2 : 0;
      save('Demo updated · ' + next);
      go(keep ? 10 : 0);
    }, 430);
}
$('box').addEventListener('cancel', ev => {
  if (busy) ev.preventDefault();
});
