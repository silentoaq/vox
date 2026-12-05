import { savedJson, saveText } from './storage.js';

const CHOICE_KEY = 'karaokeOutput';
const SHARED_IDS = ['default', 'communications'];
export const OUTPUT_TRACKS = ['acc', 'voc'];

export function createOutputs(onChange) {
  let choice = savedJson(CHOICE_KEY, { acc: null, voc: null });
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

  return {
    async start() {
      navigator.mediaDevices.addEventListener('devicechange', refresh);
      await refresh();
    },
    devices: () => devices,
    chosen: (track) => choice[track],
    target(track) {
      if (!choice[track]) return '';
      return find(choice[track].id) ? choice[track].id : null;
    },
    choose(track, id) {
      choice = { ...choice, [track]: id ? { id, name: find(id).name } : null };
      saveText(CHOICE_KEY, JSON.stringify(choice));
      onChange();
    }
  };
}
