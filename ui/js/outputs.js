import { savedJson, saveText } from './storage.js';

const CHOICE_KEY = 'karaokeOutput';
const STREAM_KEY = 'cableCopy';
const SHARED_IDS = ['default', 'communications'];
const CABLE_DEVICE = '(VB-Audio Virtual Cable)';
const CABLE_16CH = /^CABLE In 16/i;
export const OUTPUT_TRACKS = ['acc', 'voc'];

export function createOutputs(onChange) {
  let choice = savedJson(CHOICE_KEY, { acc: null, voc: null });
  let streamCopy = savedJson(STREAM_KEY, { acc: false, voc: false });
  let devices = [];

  async function refresh() {
    const listed = (await navigator.mediaDevices.enumerateDevices()).filter((device) => device.kind === 'audiooutput');
    if (listed.some((device) => !device.label)) throw new Error('輸出裝置沒有名稱，裝置權限沒有生效');
    devices = listed
      .filter((device) => !SHARED_IDS.includes(device.deviceId))
      .map((device) => ({ id: device.deviceId, name: device.label }));
    onChange();
  }

  const find = (id) => devices.find((device) => device.id === id);
  const cable = () => devices.find((device) => device.name.endsWith(CABLE_DEVICE) && !CABLE_16CH.test(device.name));

  function target(track) {
    if (!choice[track]) return '';
    return find(choice[track].id) ? choice[track].id : null;
  }

  function sinks(track) {
    const ids = [target(track)];
    if (streamCopy[track] && cable()) ids.push(cable().id);
    return [...new Set(ids)];
  }

  return {
    async start() {
      navigator.mediaDevices.addEventListener('devicechange', refresh);
      await refresh();
    },
    devices: () => devices,
    chosen: (track) => choice[track],
    target,
    cableFound: () => Boolean(cable()),
    streamCopy: (track) => streamCopy[track],
    targets: () => Object.fromEntries(OUTPUT_TRACKS.map((track) => [track, sinks(track)])),
    sinkNames: (track) => sinks(track).map((id) => (id ? find(id).name : id)),
    choose(track, id) {
      choice = { ...choice, [track]: id ? { id, name: find(id).name } : null };
      saveText(CHOICE_KEY, JSON.stringify(choice));
      onChange();
    },
    setStreamCopy(track, on) {
      streamCopy = { ...streamCopy, [track]: on };
      saveText(STREAM_KEY, JSON.stringify(streamCopy));
      onChange();
    }
  };
}
