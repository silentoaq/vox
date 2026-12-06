if (window.top === window) return;
const microphoneRefusal = () => new DOMException('Vox 不讓內嵌頁用麥克風', 'NotAllowedError');
if (window.MediaDevices) MediaDevices.prototype.getUserMedia = () => Promise.reject(microphoneRefusal());
for (const name of ['getUserMedia', 'webkitGetUserMedia'])
  if (name in Navigator.prototype) Navigator.prototype[name] = (_constraints, _granted, refused) => refused(microphoneRefusal());

const isEmbed = (origin) => location.origin === origin && location.pathname.startsWith('/embed/');
if (!(isEmbed('https://www.youtube.com') || isEmbed('https://open.spotify.com'))) return;

const SILENT_SINK = { type: 'none' };
const SYSTEM_SINKS = [''];
const graphs = new WeakMap();
const plainRoutes = new WeakMap();
let graph = null;
let media = null;
let effects = null;
let level = 1;
let muted = false;
let ownsVolume = false;
let semitones = 0;
let sinks = SYSTEM_SINKS;

function apply() {
  const volume = muted ? 0 : level;
  if (graph && graph.media === media) {
    if (effects) graph.chain.apply(effects);
    graph.chain.setPitch(semitones);
    graph.gain.gain.value = volume;
    if (graph.sinks !== sinks) route(graph, sinks, (wanted) => rerouteGraph(graph, wanted));
  } else if (media) {
    if (ownsVolume) media.volume = volume;
    const element = media;
    if (!plainRoutes.has(element)) plainRoutes.set(element, { sinks: SYSTEM_SINKS, routing: Promise.resolve() });
    const entry = plainRoutes.get(element);
    if (entry.sinks !== sinks) route(entry, sinks, (wanted) => reroutePlain(element, wanted));
  }
}

async function sinkId(name) {
  if (name === '') return '';
  if (name === null) return SILENT_SINK;
  const devices = await navigator.mediaDevices.enumerateDevices();
  const device = devices.find((candidate) => candidate.kind === 'audiooutput' && candidate.label === name);
  if (!device) throw new Error(`內嵌頁找不到輸出裝置「${name}」`);
  return device.deviceId;
}

function route(entry, wanted, reroute) {
  entry.sinks = wanted;
  entry.routing = entry.routing
    .then(() => entry.sinks === wanted && reroute(wanted))
    .catch((e) => window.parent.postMessage({ kind: 'app-outputs-failed', message: e.message }, location.ancestorOrigins[0]));
}

async function reroutePlain(element, wanted) {
  const [main, ...copies] = await Promise.all(wanted.map(sinkId));
  if (copies.length || typeof main !== 'string') throw new Error('沒經過 Web Audio 的播放只能送到一個輸出裝置');
  await element.setSinkId(main);
}

async function rerouteGraph(entry, wanted) {
  const [main, ...copies] = await Promise.all(wanted.map(sinkId));
  for (const copy of entry.copies.splice(0)) copy.close();
  await entry.ctx.setSinkId(main);
  if (copies.length && !entry.tap) {
    entry.tap = entry.ctx.createMediaStreamDestination();
    entry.gain.connect(entry.tap);
  }
  for (const id of copies) {
    const copy = new AudioContext({ latencyHint: 'playback', sinkId: SILENT_SINK });
    entry.copies.push(copy);
    await copy.setSinkId(id);
    copy.createMediaStreamSource(entry.tap.stream).connect(copy.destination);
  }
}

function keepGraph(element, ctx, chain, gain) {
  graphs.set(element, { media: element, ctx, chain, gain, sinks: SYSTEM_SINKS, routing: Promise.resolve(), copies: [], tap: null });
}

const createSource = AudioContext.prototype.createMediaElementSource;
let ownSource = false;

function adopt(ctx, element, node) {
  const gain = ctx.createGain();
  const chain = createEffectsGraph(ctx, gain, pitchWorkletUrl);
  AudioNode.prototype.connect.call(node, chain.input);
  node.connect = (destination, ...rest) => {
    gain.connect(destination, ...rest);
    return destination;
  };
  keepGraph(element, ctx, chain, gain);
}

AudioContext.prototype.createMediaElementSource = function (element) {
  const node = createSource.call(this, element);
  if (!ownSource) adopt(this, element, node);
  return node;
};

function connect(element) {
  media = element;
  if (!graphs.has(element) && (element.currentSrc || element.src).startsWith('blob:')) {
    const ctx = new AudioContext({ latencyHint: 'playback' });
    const gain = ctx.createGain();
    gain.connect(ctx.destination);
    const chain = createEffectsGraph(ctx, gain, pitchWorkletUrl);
    ownSource = true;
    try {
      ctx.createMediaElementSource(element).connect(chain.input);
    } finally {
      ownSource = false;
    }
    keepGraph(element, ctx, chain, gain);
  }
  graph = graphs.get(element) ?? graph;
  apply();
}

const play = HTMLMediaElement.prototype.play;
HTMLMediaElement.prototype.play = function (...args) {
  connect(this);
  return play.apply(this, args);
};

window.addEventListener('message', (e) => {
  if (e.source !== window.parent) return;
  switch (e.data?.kind) {
    case 'app-effects':
      effects = e.data.settings;
      break;
    case 'app-volume':
      level = e.data.level;
      ownsVolume = true;
      break;
    case 'app-mute':
      muted = e.data.muted;
      ownsVolume = true;
      break;
    case 'app-pitch':
      semitones = e.data.semitones;
      break;
    case 'app-outputs':
      sinks = e.data.sinks;
      break;
    default:
      return;
  }
  apply();
});
