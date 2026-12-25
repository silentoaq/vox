import { sourceOf, sources } from './sources.js';

const OUTPUT_FEATURES = '; microphone; speaker-selection';
const EMBED_ORIGIN = 'https://open.spotify.com';

function delegateOutputSelection() {
  const setAttribute = Element.prototype.setAttribute;
  Element.prototype.setAttribute = function (name, value) {
    const delegated = this instanceof HTMLIFrameElement && name.toLowerCase() === 'allow';
    return setAttribute.call(this, name, delegated ? value + OUTPUT_FEATURES : value);
  };
}

export function createPlayback(element, handlers) {
  let active = null;
  let wanted = false;
  let sinks = null;
  const mounted = new Map();
  const mount = (source) => {
    if (!mounted.has(source))
      mounted.set(source, source.player.mount(element, handlers).then(() => sinks && source.player.setOutputs(sinks)));
    return mounted.get(source);
  };
  delegateOutputSelection();
  window.addEventListener('message', (e) => {
    if (e.origin === EMBED_ORIGIN && e.data?.kind === 'app-outputs-failed') handlers.onOutputsFailed(e.data.message);
  });
  const ready = mount(sources[0]);

  return {
    ready,
    async load(track, autoplay) {
      wanted = autoplay;
      const next = sourceOf(track.source);
      if (active && active !== next) active.player.stop();
      active = next;
      element.dataset.active = track.source;
      await mount(next);
      if (active === next) next.player.load(track, autoplay);
    },
    toggle() {
      if (!active) return;
      wanted = !active.player.isPlaying();
      if (wanted) active.player.play();
      else active.player.pause();
    },
    play() {
      wanted = true;
      active?.player.play();
    },
    pause() {
      wanted = false;
      active?.player.pause();
    },
    stop() {
      wanted = false;
      active?.player.stop();
      active = null;
      delete element.dataset.active;
    },
    seek: (sec) => active?.player.seek(sec),
    setVolume(volume) {
      for (const source of sources) source.player.setVolume(volume);
    },
    setMuted: (muted) => active?.player.setMuted(muted),
    setEffects(settings) {
      for (const source of sources) source.player.setEffects?.(settings);
    },
    setPitch(semitones) {
      for (const source of sources) source.player.setPitch(semitones);
    },
    setOutputs(next) {
      sinks = next;
      for (const [source, ready] of mounted) ready.then(() => source.player.setOutputs(sinks));
    },
    time: () => (active ? active.player.currentTime() : 0),
    duration: () => (active ? active.player.duration() : 0),
    isPlaying: () => (active ? active.player.isPlaying() : false),
    unreachable: () => active?.player.unreachable?.() ?? false,
    wantsToPlay: () => wanted
  };
}
