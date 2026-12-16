import { PITCH_WORKLET_PATH, createEffectsGraph } from './effectsGraph.js';

const SAMPLE_RATE = 44100;
const LOOKAHEAD_SEGMENTS = 2;
const DRIFT_SECONDS = 0.05;
const START_LEAD_SECONDS = 0.05;
const TRACKS = ['acc', 'voc'];
const SILENT_SINK = { type: 'none' };

const segmentName = (stem, index) => `${stem}_${String(index).padStart(4, '0')}.opus`;
const sinkKey = (output) => (output === null ? 'none' : `device:${output}`);
const sameOutputs = (a, b) =>
  TRACKS.every((track) => a[track].length === b[track].length && a[track].every((output, i) => output === b[track][i]));

export function createKaraoke() {
  let stems = null;
  let outputs = { acc: [''], voc: [''] };
  let lanes = [];
  let volume = 0.6;
  let vocal = 0;
  let effectSettings = null;
  let semitones = 0;
  let song = null;
  let playing = null;
  const decoders = new Map();
  const known = new Map();
  const loadedListeners = [];
  const failedListeners = [];

  function createLane(output, tracks) {
    const ctx = new AudioContext(output === '' ? {} : { sinkId: SILENT_SINK });
    if (output) ctx.setSinkId(output).catch((e) => console.error(`伴唱輸出裝置 ${output} 切換失敗`, e));
    const master = ctx.createGain();
    const effects = createEffectsGraph(ctx, ctx.destination, location.origin + PITCH_WORKLET_PATH);
    master.connect(effects.input);
    master.gain.value = volume;
    if (effectSettings) effects.apply(effectSettings);
    effects.setPitch(semitones);
    const gains = {};
    for (const track of tracks) {
      gains[track] = ctx.createGain();
      gains[track].connect(master);
    }
    if (gains.voc) gains.voc.gain.value = vocal;
    return { ctx, master, effects, gains };
  }

  function ensureLanes() {
    if (lanes.length) return;
    const groups = new Map();
    for (const track of TRACKS) {
      for (const output of outputs[track]) {
        const key = sinkKey(output);
        if (!groups.has(key)) groups.set(key, { output, tracks: [] });
        groups.get(key).tracks.push(track);
      }
    }
    lanes = [...groups.values()].map(({ output, tracks }) => createLane(output, tracks));
  }

  function closeLanes() {
    stop();
    for (const lane of lanes) lane.ctx.close();
    lanes = [];
  }

  function decode(data) {
    const rate = lanes[0].ctx.sampleRate;
    if (!decoders.has(rate)) decoders.set(rate, new OfflineAudioContext({ numberOfChannels: 2, length: 1, sampleRate: rate }));
    return decoders.get(rate).decodeAudioData(data);
  }

  const segmentAt = (seconds) => Math.floor((seconds * SAMPLE_RATE) / song.stride);
  const segmentStart = (index) => (index * song.stride) / SAMPLE_RATE;
  const latency = () => lanes[0].effects.latency();
  const heard = (clock) => playing.anchorPosition + (clock.lane.ctx.currentTime - clock.anchorTime) - latency();

  function fail(current, message) {
    if (current.failed) return;
    current.failed = true;
    for (const listener of failedListeners) listener(current.id, message);
  }

  async function load(index) {
    if (song.failed || !song.ready.has(index) || song.buffers.has(index) || song.loading.has(index)) return;
    const current = song;
    current.loading.add(index);
    try {
      const responses = await Promise.all(TRACKS.map((stem) => fetch(`${stems}/${current.id}/${segmentName(stem, index)}`)));
      for (const res of responses) if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const [acc, voc] = await Promise.all(responses.map(async (res) => decode(await res.arrayBuffer())));
      current.buffers.set(index, { acc, voc });
    } catch (e) {
      fail(current, `伴唱第 ${index} 段載入失敗：${e.message}`);
      return;
    } finally {
      current.loading.delete(index);
    }
    if (song !== current) return;
    schedule();
    for (const listener of loadedListeners) listener();
  }

  function schedule() {
    if (!playing) return;
    for (const [index, buffers] of song.buffers) {
      if (playing.scheduled.has(index)) continue;
      for (const clock of playing.clocks) {
        const now = clock.lane.ctx.currentTime;
        const ideal = clock.anchorTime + (segmentStart(index) - playing.anchorPosition);
        if (ideal + buffers.acc.duration <= now) continue;
        const at = Math.max(ideal, now + START_LEAD_SECONDS);
        for (const [track, gain] of Object.entries(clock.lane.gains)) {
          const source = clock.lane.ctx.createBufferSource();
          source.buffer = buffers[track];
          source.connect(gain);
          source.start(at, at - ideal);
          playing.sources.push(source);
        }
      }
      playing.scheduled.add(index);
    }
  }

  function stop() {
    if (!playing) return;
    for (const source of playing.sources) source.stop();
    playing = null;
  }

  function start(seconds) {
    stop();
    playing = {
      anchorPosition: seconds + START_LEAD_SECONDS + latency(),
      clocks: lanes.map((lane) => ({ lane, anchorTime: lane.ctx.currentTime + START_LEAD_SECONDS })),
      sources: [],
      scheduled: new Set()
    };
    schedule();
  }

  return {
    setStems(url) {
      stems = url;
    },
    setOutputs(next) {
      if (sameOutputs(next, outputs)) return;
      outputs = { acc: [...next.acc], voc: [...next.voc] };
      if (!lanes.length) return;
      const at = playing ? heard(playing.clocks[0]) : null;
      closeLanes();
      ensureLanes();
      if (at !== null) start(at);
    },
    setSong(id) {
      stop();
      const seen = known.get(id);
      song = id
        ? {
            id,
            stride: seen?.stride ?? 0,
            total: seen?.total ?? 0,
            ready: new Set(seen?.ready),
            buffers: new Map(),
            loading: new Set(),
            failed: false
          }
        : null;
    },
    async onStatus(status) {
      if (!known.has(status.id)) known.set(status.id, { stride: 0, total: 0, ready: new Set() });
      const seen = known.get(status.id);
      if (status.state === 'separating') {
        seen.stride = status.stride;
        seen.total = status.total;
      } else if (status.state === 'segment') {
        seen.ready.add(status.segment);
      }
      if (!song || status.id !== song.id) return;
      if (status.state === 'separating') {
        song.stride = status.stride;
        song.total = status.total;
      } else if (status.state === 'segment') {
        song.ready.add(status.segment);
      } else if (status.state === 'complete') {
        const current = song;
        try {
          const res = await fetch(`${stems}/${current.id}/segments.json`, { cache: 'no-store' });
          if (!res.ok) throw new Error(`HTTP ${res.status}`);
          const meta = await res.json();
          if (!meta.segments) throw new Error('沒有任何分段');
          current.stride = meta.stride;
          current.total = meta.segments;
          for (let i = 0; i < meta.segments; i++) current.ready.add(i);
        } catch (e) {
          fail(current, `伴唱分段資料載入失敗：${e.message}`);
        }
      }
    },
    progress: () => (song && song.total ? { ready: song.ready.size, total: song.total } : null),
    failed: () => Boolean(song?.failed),
    onLoaded: (listener) => loadedListeners.push(listener),
    onFailed: (listener) => failedListeners.push(listener),
    sync(seconds, isPlaying) {
      if (!song || !song.stride || song.failed) return false;
      ensureLanes();
      for (const lane of lanes) if (lane.ctx.state === 'suspended') lane.ctx.resume();
      const index = segmentAt(seconds);
      for (let i = index; i <= index + LOOKAHEAD_SEGMENTS; i++) load(i);
      if (!song.buffers.has(index)) {
        stop();
        return false;
      }
      if (!isPlaying) {
        stop();
        return true;
      }
      if (!playing || playing.clocks.some((clock) => Math.abs(heard(clock) - seconds) > DRIFT_SECONDS)) start(seconds);
      else schedule();
      return true;
    },
    setVolume(value) {
      volume = value;
      for (const lane of lanes) lane.master.gain.value = value;
    },
    setVocal(value) {
      vocal = value;
      for (const lane of lanes) if (lane.gains.voc) lane.gains.voc.gain.value = value;
    },
    setEffects(settings) {
      effectSettings = settings;
      for (const lane of lanes) lane.effects.apply(settings);
    },
    setPitch(value) {
      semitones = value;
      if (!lanes.length) return;
      const at = playing ? heard(playing.clocks[0]) : null;
      for (const lane of lanes) lane.effects.setPitch(value);
      if (at !== null) start(at);
    }
  };
}
