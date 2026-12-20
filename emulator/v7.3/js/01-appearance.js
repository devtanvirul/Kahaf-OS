// UI preferences remain independent of simulated router data, resets and backups.
const appearance = (() => {
  const modes = ['Light', 'Dark', 'System'];
  const preferenceKey = 'kahaf.ui.appearance';
  const media = window.matchMedia('(prefers-color-scheme: dark)');
  const icons = ['sun', 'moon', 'system'];
  Object.assign(paths, {
    sun: 'M16 12a4 4 0 1 1-8 0 4 4 0 0 1 8 0ZM12 2v2m0 16v2M2 12h2m16 0h2M5 5l1.4 1.4m11.2 11.2L19 19M5 19l1.4-1.4M17.6 6.4 19 5',
    moon: 'M20.8 13.2A9 9 0 1 1 10.8 3a7.3 7.3 0 0 0 10 10.2Z',
    system: 'M4 4h16q2 0 2 2v9q0 2-2 2H4q-2 0-2-2V6q0-2 2-2ZM12 17v4M8 21h8'
  });
  let mode = 'System',
    canSave = true;
  try {
    const last = localStorage.getItem(preferenceKey);
    if (modes.includes(last)) mode = last;
  } catch {
    canSave = false;
  }
  function resolved() {
    return mode === 'System' ? media.matches ? 'Dark' : 'Light' : mode;
  }
  function description() {
    return (mode === 'System' ? 'Following this device · ' + resolved() : mode + ' mode') + (canSave ? '' : ' · Session only');
  }
  function sync() {
    document.documentElement.dataset.theme = resolved().toLowerCase();
    document.querySelector('meta[name=theme-color]').content = resolved() === 'Dark' ? '#101216' : '#f5f6f8';
    document.querySelectorAll('[data-mode]').forEach(el => el.setAttribute('aria-pressed', String(el.dataset.mode === mode)));
    document.querySelectorAll('[data-appearance]').forEach(el => el.textContent = description());
  }
  function choose(value) {
    if (!modes.includes(value)) return;
    mode = value;
    try {
      localStorage.setItem(preferenceKey, mode);
      canSave = true;
    } catch {
      canSave = false;
    }
    sync();
  }
  function picker() {
    return '<div class="themePicker" role="group" aria-label="Appearance">' +
      modes.map((name, i) => '<button type="button" title="' + (i === 2 ? 'Follow device theme' : name + ' mode') +
      '" data-mode="' + name + '" aria-label="' + name + '" aria-pressed="' + (name === mode) +
      '" onclick="appearance.choose(this.dataset.mode)">' + ic(icons[i]) + '<span>' + name + '</span></button>').join('') + '</div>';
  }
  function settings() {
    return div('card themeSetting', '<div><h2>Appearance</h2><small aria-live="polite" data-appearance>' +
      description() + '</small></div>' + picker());
  }
  const follow = () => {
    if (mode === 'System') sync();
  };
  if (media.addEventListener) media.addEventListener('change', follow);else if (media.addListener) media.addListener(follow);
  sync();
  return {
    picker,
    choose,
    settings
  };
})();
