import { saveFlag, savedFlag, savedJson, saveText } from './storage.js';

const CHOICE_KEY = 'karaokeOutput';
const STREAM_KEY = 'streamCopy';
const SHARED_IDS = ['default', 'communications'];
const CABLE_NAME = 'CABLE Input (VB-Audio Virtual Cable)';
export const OUTPUT_TRACKS = ['acc', 'voc'];

export function createOutputs(onChange) {
  let choice = savedJson(CHOICE_KEY, { acc: null, voc: null });
  let streamCopy = savedFlag(STREAM_KEY, false);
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
  const cable = () => devices.find((device) => device.name === CABLE_NAME);

  function target(track) {
    if (!choice[track]) return '';
    return find(choice[track].id) ? choice[track].id : null;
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
    streamCopy: () => streamCopy,
    targets() {
      const acc = [target('acc')];
      if (streamCopy && cable()) acc.push(cable().id);
      return { acc: [...new Set(acc)], voc: [target('voc')] };
    },
    choose(track, id) {
      choice = { ...choice, [track]: id ? { id, name: find(id).name } : null };
      saveText(CHOICE_KEY, JSON.stringify(choice));
      onChange();
    },
    setStreamCopy(on) {
      streamCopy = on;
      saveFlag(STREAM_KEY, on);
      onChange();
    }
  };
}
