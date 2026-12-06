import { createStageBand } from './stageBand.js';

const MODES = ['output', 'desktop'];
const DESKTOP_LAYOUT = { lineCount: 2, direction: 'horizontal', align: 'stagger', zoom: false };
const TOOLBAR_MARGIN = 32;

const mode = new URLSearchParams(location.search).get('mode');
if (!MODES.includes(mode)) throw new Error(`歌詞頁不認得的模式：${mode}`);
const desktop = mode === 'desktop';

const root = document.documentElement;
const toolbar = document.getElementById('toolbar');
const bandElement = document.getElementById('band');
const band = createStageBand(bandElement);
let song = { title: '', artist: '', lines: [] };
let clock = { ms: 0, playing: false, at: performance.now() };
let labels = null;
let state = { fontSize: 40, hovered: false, button: '', locked: false, lockHover: false, overUnlock: false };
let reported = '';
let frame = 0;

const now = () => clock.ms + (clock.playing ? performance.now() - clock.at : 0);

function draw() {
  frame = 0;
  const card = song.title ? { key: `title:${song.title}:${song.artist}`, card: true, title: song.title, artist: song.artist } : null;
  band.render({ ms: now(), card, notice: null, lines: song.lines.length ? song.lines : null });
  if (clock.playing) frame = requestAnimationFrame(draw);
}

function redraw() {
  if (!frame) frame = requestAnimationFrame(draw);
}

function applyFont(css) {
  const link = document.getElementById('fontCss');
  if (link?.getAttribute('href') === css) return;
  link?.remove();
  if (!css) return;
  const next = document.createElement('link');
  next.rel = 'stylesheet';
  next.href = css;
  next.id = 'fontCss';
  document.head.append(next);
}

function labelOf(action) {
  switch (action) {
    case 'toggle':
      return labels[clock.playing ? 'pause' : 'play'];
    case 'lock':
      return labels[state.locked ? 'unlock' : 'lock'];
    case 'restart':
    case 'skip':
    case 'earlier':
    case 'later':
      return labels[action];
    case 'smaller':
    case 'bigger':
    case 'close':
      return null;
    default:
      throw new Error(`桌面歌詞工具列不認得的按鈕：${action}`);
  }
}

function report() {
  const ratio = window.devicePixelRatio;
  const buttons = [...toolbar.querySelectorAll('button')].map((button) => {
    const box = button.getBoundingClientRect();
    return { action: button.dataset.action, left: box.left * ratio, top: box.top * ratio, right: box.right * ratio, bottom: box.bottom * ratio };
  });
  const toolbarWidth = [...toolbar.children].reduce((width, group) => width + group.offsetWidth + 8, 0);
  const message = {
    type: 'layout',
    height: (toolbar.offsetHeight + bandElement.offsetHeight) * ratio,
    minWidth: (toolbarWidth + TOOLBAR_MARGIN) * ratio,
    buttons
  };
  const json = JSON.stringify(message);
  if (json === reported) return;
  reported = json;
  window.chrome.webview.postMessage(message);
}

function renderToolbar() {
  if (!labels) return;
  for (const button of toolbar.querySelectorAll('button')) {
    const action = button.dataset.action;
    const label = labelOf(action);
    if (label !== null) button.textContent = label;
    button.classList.toggle('on', state.locked ? action === 'lock' && state.overUnlock : action === state.button);
  }
  document.body.classList.toggle('hovered', state.hovered);
  document.body.classList.toggle('locked', state.locked);
  document.body.classList.toggle('lock-hover', state.lockHover);
  report();
}

const handlers = {
  song(message) {
    song = message;
    band.reset();
    redraw();
  },
  clock(message) {
    const toggled = message.playing !== clock.playing;
    clock = { ms: message.ms, playing: message.playing, at: performance.now() - Math.max(0, Date.now() - message.sentAt) };
    if (desktop && toggled) renderToolbar();
    redraw();
  },
  style(message) {
    const { look, layout } = message;
    root.lang = message.lang;
    root.style.setProperty('--sung', look.sung);
    root.style.setProperty('--unsung', look.unsung);
    root.style.setProperty('--outline-color', look.outline);
    root.style.setProperty('--outline-width', String(look.outlineWidth));
    root.style.setProperty('--lyric-weight', String(look.weight));
    root.style.setProperty('--lyric-bg', look.backgroundOn ? `color-mix(in srgb, ${look.background} 80%, transparent)` : 'transparent');
    root.style.setProperty('--lyric-font', message.family);
    applyFont(message.css);
    if (!desktop) {
      root.style.setProperty('--lyric-size', `${layout.size}px`);
      band.setLayout({ lineCount: layout.lineCount, direction: layout.direction, align: layout.align, zoom: layout.zoom });
    }
    redraw();
  },
  background(message) {
    document.body.classList.toggle('green', message.green);
  },
  labels(message) {
    labels = message;
    if (desktop) renderToolbar();
  },
  desktop(message) {
    if (!desktop) throw new Error('直播歌詞頁收到桌面歌詞的狀態');
    const sized = message.fontSize !== state.fontSize;
    state = message;
    if (sized) {
      root.style.setProperty('--lyric-size', `${state.fontSize}px`);
      band.measureAll();
      redraw();
    }
    renderToolbar();
  }
};

if (desktop) {
  document.body.classList.add('desktop');
  toolbar.hidden = false;
  band.setLayout(DESKTOP_LAYOUT);
  root.style.setProperty('--lyric-size', `${state.fontSize}px`);
  window.addEventListener('resize', () => {
    band.measureAll();
    redraw();
    report();
  });
}

window.chrome.webview.addEventListener('message', (e) => {
  const handler = handlers[e.data.type];
  if (!handler) throw new Error(`歌詞頁收到不認得的訊息：${e.data.type}`);
  handler(e.data);
});

document.fonts.addEventListener('loadingdone', () => {
  band.measureAll();
  redraw();
  if (desktop) report();
});
