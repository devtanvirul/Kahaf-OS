'use strict';
'require baseclass';

/* What the owner pastes at script.google.com. It runs there as the owner, takes
 * files from this router only, and can hand none out again. @KEY@ becomes the
 * key that this router made. */
const text = `// Kahaf OS: puts the sealed copies of your router into your Google Drive.
// It only takes files. Nobody can read or delete anything through it.
// Keep this page to yourself: the key belongs to your router.
const KEY = '@KEY@';
const FOLDER = 'Kahaf OS backups';
const NEWEST = 60;  // 30 days, two a day
const MONTHS = 12;  // and one of each month
const NAME = /^kahaf-os-(\\d{4}-\\d\\d)-\\d\\d-\\d{6}\\.kahafos$/;

function doGet() {
  return say('KAHAF READY');
}

function doPost(e) {
  const lock = LockService.getScriptLock();
  try {
    const parts = /^([0-9a-f]{64})\\n([a-z0-9.-]{1,60})\\n([0-9a-f]{64})\\n/.exec(e.postData.contents.slice(0, 300));
    if (!parts || parts[1] !== KEY) return say('KAHAF KEY');
    if (!NAME.test(parts[2])) return say('KAHAF NAME');
    const bytes = Utilities.base64Decode(e.postData.contents.slice(parts[0].length));
    if (hash(bytes) !== parts[3]) return say('KAHAF BROKEN');
    lock.waitLock(60000);
    const folder = home(), before = list(folder), day = Date.now() - 86400000;
    if (before.filter(one => one.getDateCreated().getTime() > day).length >= 30) return say('KAHAF MANY');
    const file = folder.createFile(Utilities.newBlob(bytes, 'application/octet-stream', parts[2]));
    // Read again from Drive, so that OK means that it is there.
    const saved = hash(file.getBlob().getBytes());
    if (saved !== parts[3]) {
      file.setTrashed(true);
      return say('KAHAF BROKEN');
    }
    try { tidy([file].concat(before)); } catch (error) { console.error(error); }
    return say('KAHAF OK ' + saved);
  } catch (error) {
    console.error(error);
    return say('KAHAF ERROR');
  } finally {
    lock.releaseLock();
  }
}

function say(text) {
  return ContentService.createTextOutput(text);
}

function hash(bytes) {
  return Utilities.computeDigest(Utilities.DigestAlgorithm.SHA_256, bytes)
    .map(one => (one & 255).toString(16).padStart(2, '0')).join('');
}

function home() {
  const store = PropertiesService.getScriptProperties(), id = store.getProperty('folder');
  if (id) {
    try {
      const old = DriveApp.getFolderById(id);
      if (!old.isTrashed()) return old;
    } catch (error) { console.error(error); }
  }
  const made = DriveApp.createFolder(FOLDER);
  store.setProperty('folder', made.getId());
  return made;
}

function list(folder) {
  const all = [], files = folder.getFiles();
  while (files.hasNext()) {
    const one = files.next();
    if (NAME.test(one.getName()) && !one.isTrashed()) all.push(one);
  }
  return all;
}

// Old copies go to the trash of Drive, where they stay for 30 more days.
function tidy(files) {
  const seen = {};
  let months = 0;
  files.map(one => [one.getName(), one]).sort((a, b) => a[0] < b[0] ? 1 : a[0] > b[0] ? -1 : 0).forEach(([name, file], i) => {
    const month = NAME.exec(name)[1], first = !seen[month];
    seen[month] = true;
    if (first) months++;
    if (i >= NEWEST && !(first && months <= MONTHS)) file.setTrashed(true);
  });
}
`;

return baseclass.extend({
	text: key => text.replace('@KEY@', key)
});
