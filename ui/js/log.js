import { call } from './host.js';

export function writeLog(line) {
  call('log.write', { line }).catch((e) => console.error('紀錄寫不進去', line, e));
}
