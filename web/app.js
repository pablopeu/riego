'use strict';

const $ = id => document.getElementById(id);
const days = [...$('week').querySelectorAll('button')];
const steppers = [...document.querySelectorAll('.stepper button')];
const settingsInputs = [...$('settings').querySelectorAll('input, select, form button, #sync')];
const pad = value => String(value).padStart(2, '0');
const hour = minute => `${pad(Math.floor(minute / 60))}:${pad(minute % 60)}`;
const countdown = seconds => `${pad(Math.floor(seconds / 60))}:${pad(seconds % 60)}`;
const shortDays = ['Dom', 'Lun', 'Mar', 'Mié', 'Jue', 'Vie', 'Sáb'];

let status;
let online = false;
let busy = false;
let settingsOpen = false;
let access = '';
let generation = 0;
let timer;
let draft;
let dirty = false;
let offsetDirty = false;
let routerDirty = false;
let apDirty = false;
let waitingForReconnect = false;

function put(id, text) {
  const node = $(id);
  if (node.textContent !== text) node.textContent = text;
}

function note(id, message = '', failed = false) {
  const node = $(id);
  put(id, message);
  node.hidden = !message;
  node.classList.toggle('failed', failed);
}

async function request(path, fields) {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 5500);
  try {
    const options = { cache: 'no-store', credentials: 'same-origin', signal: controller.signal };
    if (fields) {
      options.method = 'POST';
      options.headers = { 'X-Riego': '1', 'Content-Type': 'application/x-www-form-urlencoded' };
      options.body = new URLSearchParams(fields).toString();
    }
    const response = await fetch('/api/' + path, options);
    const data = await response.json();
    if (!response.ok) {
      const error = new Error(data.error || 'No se pudo completar la operación.');
      error.code = response.status;
      throw error;
    }
    return data;
  } finally {
    clearTimeout(timeout);
  }
}

function controls() {
  const blocked = !online || busy;
  $('automatic').disabled = blocked;
  $('manual1').disabled = $('manual2').disabled = blocked || !!status?.phase;
  $('stop').disabled = blocked;
  $('saveSchedule').disabled = blocked;
  $('start').disabled = blocked;
  days.forEach(button => { button.disabled = blocked; });
  steppers.forEach(button => {
    const value = draft?.['zone' + button.dataset.zone];
    button.disabled = blocked || (button.dataset.step === '1' ? value >= 60 : value <= 1);
  });
  settingsInputs.forEach(input => { input.disabled = blocked; });
  $('gateSubmit').disabled = busy;
  $('retry').disabled = busy;
}

function setOnline(value) {
  online = value;
  put('connection', value ? 'Acceso local' : 'Sin conexión');
  $('connectionDot').classList.toggle('online', value);
  if (!value) {
    put('phaseText', 'Controlador sin conexión');
    $('remaining').hidden = true;
    put('autoText', 'Estado sin confirmar');
    put('next', '');
    put('rtcFooter', 'RTC sin confirmar');
    put('clock', 'Sin conexión');
    $('clockHint').hidden = true;
    $('storage').hidden = true;
    put('routerState', 'Sin conexión');
    $('routerAddress').hidden = true;
    put('rtcInfo', 'Sin confirmar');
    put('uptime', '—');
    $('rssiRow').hidden = true;
    $('statusDot').classList.remove('active');
    $('stop').classList.remove('active');
    $('stop').parentElement.classList.remove('active');
  }
  controls();
}

function renderDraft() {
  days.forEach((button, index) => button.setAttribute('aria-pressed', !!(draft.days & (1 << index))));
  put('minutes1', String(draft.zone1));
  put('minutes2', String(draft.zone2));
  $('noDays').hidden = draft.days !== 0;
  controls();
}

function localDate(utc, offset) {
  return new Date((utc + offset * 60) * 1000);
}

function formatClock(date) {
  return `${pad(date.getUTCDate())}/${pad(date.getUTCMonth() + 1)}/${date.getUTCFullYear()} · ${hour(date.getUTCHours() * 60 + date.getUTCMinutes())}:${pad(date.getUTCSeconds())}`;
}

function renderStatus(value) {
  status = value;
  const program = value.schedule;
  setOnline(true);
  put('version', ' · v' + value.version);
  put('infoVersion', 'v' + value.version);
  $('automatic').setAttribute('aria-checked', program.enabled);
  put('autoText', program.enabled ? 'Habilitado' : 'Suspendido');
  const phases = ['', 'Regando zona 1', 'Pausa entre zonas', 'Regando zona 2'];
  const idle = value.utc < 0 ? 'Reloj sin configurar' :
    (program.enabled ? 'En reposo' : 'Riego automático suspendido');
  put('phaseText', value.phase ? phases[value.phase] : idle);
  $('remaining').hidden = !value.phase;
  $('remaining').dateTime = 'PT' + value.remaining + 'S';
  put('remaining', ' · ' + countdown(value.remaining));
  $('statusDot').classList.toggle('active', !!value.phase);
  $('storage').hidden = !value.storageError;
  $('stop').classList.toggle('active', !!value.phase);
  $('stop').parentElement.classList.toggle('active', !!value.phase);
  if (value.next >= 0) {
    const date = localDate(value.next, program.offset);
    put('next', `Próximo turno: ${shortDays[date.getUTCDay()]} ${hour(date.getUTCHours() * 60 + date.getUTCMinutes())}`);
  } else {
    put('next', !program.days ? 'Sin días de riego programados' : '');
  }
  put('rtcFooter', value.utc >= 0 ? 'RTC operativo' : 'RTC sin hora válida');
  put('saved1', program.zone1 + ' min');
  put('saved2', program.zone2 + ' min');

  if (!dirty) {
    draft = { ...program };
    if ($('start').value !== hour(program.minute)) $('start').value = hour(program.minute);
    renderDraft();
  }

  put('clock', value.utc >= 0 ? formatClock(localDate(value.utc, program.offset)) : 'El RTC no tiene una hora válida.');
  const drift = Math.abs(Date.now() / 1000 - value.utc);
  const hint = value.utc < 0 ? 'Sincronizá el reloj para usar el automático.' :
    'La hora del controlador difiere de la de este dispositivo. Podés sincronizarla.';
  note('clockHint', value.utc < 0 || drift > 120 ? hint : '');
  if (!offsetDirty && document.activeElement !== $('offset')) $('offset').value = program.offset;
  const minutes = Math.floor(value.uptime / 60);
  put('uptime', `${Math.floor(minutes / 1440)} d ${Math.floor(minutes % 1440 / 60)} h ${minutes % 60} min`);
  put('rtcInfo', value.utc >= 0 ? 'Operativo' : value.rtc);
}

function renderSettings(config) {
  if (!routerDirty) {
    $('routerEnabled').checked = config.enabled;
    if (document.activeElement !== $('routerSsid')) $('routerSsid').value = config.ssid;
  }
  if (!apDirty && document.activeElement !== $('apName')) $('apName').value = config.ap;
  put('routerState', config.state);
  $('routerAddress').hidden = !config.ip;
  put('routerAddress', config.ip ? `http://${config.mdns} · ${config.ip}` : '');
  $('rssiRow').hidden = typeof config.rssi !== 'number';
  put('rssi', config.rssi + ' dBm');
  note('scanState', config.scan);
  const picker = $('networks');
  const previous = [...picker.options].slice(1).map(option => option.value);
  if (JSON.stringify(previous) !== JSON.stringify(config.networks)) {
    picker.replaceChildren(new Option('Elegir red', ''), ...config.networks.map(name => new Option(name, name)));
  }
  picker.hidden = !config.networks.length;
}

function gate(mode, data = {}) {
  const was = access;
  access = mode;
  const authorized = mode === 'authorized';
  if (!authorized) settingsOpen = false;
  $('gate').hidden = authorized;
  $('settingsOpen').hidden = !authorized || settingsOpen;
  $('dashboard').hidden = !authorized || settingsOpen;
  $('settings').hidden = !authorized || !settingsOpen;
  $('footer').hidden = !authorized;
  if (data.version) put('version', ' · v' + data.version);
  if (data.demo) $('demoLabel').hidden = false;
  if (authorized) return;

  const setup = mode === 'setup';
  const login = mode === 'login';
  $('gateForm').hidden = !setup && !login;
  $('retry').hidden = mode !== 'offline' && mode !== 'reconnect' && mode !== 'blocked';
  if (was !== mode) {
    $('gatePassword').value = '';
    note('gateNote');
  }
  $('gatePassword').autocomplete = setup ? 'new-password' : 'current-password';
  $('gatePassword').minLength = setup ? 8 : 1;
  put('gateSubmit', setup ? 'Guardar contraseña' : 'Ingresar');
  const copy = {
    setup: ['Elegí tu contraseña', 'Usá de 8 a 63 caracteres ASCII. Es la clave de la red propia y la que vas a usar para ingresar desde tu red doméstica.'],
    login: ['Ingresá a Riego', 'Usá la contraseña personal que elegiste al instalar el controlador.'],
    blocked: ['Conectate a Riego', 'Elegí la red Wi-Fi propia del controlador y volvé a intentar desde esta página.'],
    offline: ['Sin conexión', 'Conectate a la red Wi-Fi de Riego y volvé a intentar.'],
    pending: ['Actualizando el acceso…', 'Esperá un momento.'],
    reconnect: ['Volvé a conectarte', `Elegí la red ${data.name} con tu contraseña personal y abrí http://192.168.4.1. Si el celular conserva la clave anterior, elegí Olvidar red y conectate de nuevo.`]
  };
  const [title, detail] = copy[mode] || ['Conectando…', 'Consultando el controlador.'];
  put('gateTitle', title);
  put('gateCopy', detail);
  controls();
}

function queuePoll(delay) {
  clearTimeout(timer);
  if (!waitingForReconnect) timer = setTimeout(poll, delay);
}

async function poll() {
  if (busy || waitingForReconnect) return;
  const id = generation;
  try {
    if (access !== 'authorized') {
      const data = await request('access');
      if (id !== generation) return;
      gate(data.access, data);
    }
    if (access === 'authorized') {
      const value = await request('status');
      if (id !== generation) return;
      renderStatus(value);
      if (settingsOpen) {
        const configuration = await request('settings');
        if (id === generation && settingsOpen) renderSettings(configuration);
      }
    }
  } catch (error) {
    if (id !== generation) return;
    if (access === 'authorized' && (error.code === 401 || error.code === 403)) gate('pending');
    else if (access === 'authorized') setOnline(false);
    else if (access !== 'setup' && access !== 'login') gate('offline');
  } finally {
    if (id === generation && !busy) {
      const delay = access === 'pending' || (online && (status?.phase || settingsOpen)) ? 1000 : 4000;
      queuePoll(delay);
    }
  }
}

async function action(path, fields, feedback, success) {
  if (busy) return;
  busy = true;
  ++generation;
  clearTimeout(timer);
  note(feedback);
  controls();
  try {
    const value = await request(path, fields);
    if (success) success(value);
    if (value.schedule) renderStatus(value);
  } catch (error) {
    note(feedback, error.code ? error.message : 'Sin respuesta del controlador. Verificá la conexión.', true);
    if (!error.code && access === 'authorized') setOnline(false);
  } finally {
    busy = false;
    controls();
    queuePoll(0);
  }
}

function reconnect(result) {
  waitingForReconnect = true;
  gate('reconnect', result);
}

$('gateForm').addEventListener('submit', event => {
  event.preventDefault();
  const password = $('gatePassword').value;
  if (access === 'setup') action('access', { password }, 'gateNote', reconnect);
  if (access === 'login') action('login', { password }, 'gateNote', () => gate('authorized'));
});
$('retry').addEventListener('click', () => {
  waitingForReconnect = false;
  gate('');
  queuePoll(0);
});
$('settingsOpen').addEventListener('click', () => {
  settingsOpen = true;
  gate('authorized');
  window.scrollTo(0, 0);
  $('settingsClose').focus();
  if (!busy) queuePoll(0);
});
$('settingsClose').addEventListener('click', () => {
  settingsOpen = false;
  gate('authorized');
  window.scrollTo(0, 0);
  $('settingsOpen').focus();
});
$('automatic').addEventListener('click', () => {
  action('automatic', { enabled: status.schedule.enabled ? 0 : 1 }, 'controlNote');
});
$('start').addEventListener('input', () => { dirty = true; note('saveNote'); });
days.forEach((button, index) => button.addEventListener('click', () => {
  dirty = true;
  draft.days ^= 1 << index;
  note('saveNote');
  renderDraft();
}));
steppers.forEach(button => button.addEventListener('click', () => {
  dirty = true;
  draft['zone' + button.dataset.zone] += Number(button.dataset.step);
  note('saveNote');
  renderDraft();
}));
$('scheduleForm').addEventListener('submit', event => {
  event.preventDefault();
  const [hours, minutes] = $('start').value.split(':').map(Number);
  action('schedule', { minute: hours * 60 + minutes, days: draft.days, zone1: draft.zone1, zone2: draft.zone2 },
    'saveNote', () => { dirty = false; note('saveNote', 'Programación guardada.'); });
});
$('manual1').addEventListener('click', () => action('manual', { zone: 1 }, 'controlNote'));
$('manual2').addEventListener('click', () => action('manual', { zone: 2 }, 'controlNote'));
$('stop').addEventListener('click', () => action('stop', {}, 'controlNote', () => note('controlNote', 'Riego detenido.')));
$('sync').addEventListener('click', () => {
  action('sync', { utc: Math.floor(Date.now() / 1000) }, 'clockNote', () => note('clockNote', 'Reloj sincronizado.'));
});
$('offset').addEventListener('input', () => { offsetDirty = true; });
$('offsetForm').addEventListener('submit', event => {
  event.preventDefault();
  action('offset', { offset: $('offset').value }, 'clockNote', () => {
    offsetDirty = false;
    note('clockNote', 'Desplazamiento guardado.');
  });
});
$('routerForm').addEventListener('input', () => { routerDirty = true; });
$('routerForm').addEventListener('submit', event => {
  event.preventDefault();
  action('router', { enabled: +$('routerEnabled').checked, ssid: $('routerSsid').value, password: $('routerPassword').value },
    'routerNote', () => {
      routerDirty = false;
      $('routerPassword').value = '';
      note('routerNote', 'Conexión guardada. La red propia sigue disponible.');
    });
});
$('forget').addEventListener('click', () => action('router', { forget: 1 }, 'routerNote', () => {
  routerDirty = false;
  $('routerPassword').value = '';
  note('routerNote', 'Red olvidada. Podés seguir desde la red propia.');
}));
$('scan').addEventListener('click', () => action('scan', {}, 'routerNote'));
$('networks').addEventListener('change', () => {
  if ($('networks').value) {
    $('routerSsid').value = $('networks').value;
    routerDirty = true;
  }
});
$('apForm').addEventListener('input', () => { apDirty = true; });
$('apForm').addEventListener('submit', event => {
  event.preventDefault();
  action('access', { name: $('apName').value, password: $('apPassword').value }, 'apNote', result => {
    apDirty = false;
    $('apPassword').value = '';
    if (result.reconnect) reconnect(result);
    else note('apNote', 'Red propia guardada.');
  });
});
window.addEventListener('pageshow', () => { if (!busy) queuePoll(0); });
queuePoll(0);
