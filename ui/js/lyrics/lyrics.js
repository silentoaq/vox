import { toSimplified, toTraditional } from '../chinese.js';
import { sourceOf } from '../sources.js';
import { alignWords, evenChars } from './align.js';
import { kugouLines } from './kugou.js';
import { lrclibLines } from './lrclib.js';

const CONVERTERS = { hant: toTraditional, hans: toSimplified };
const KANA = /[\u3040-\u30ff]/;

export function inScript(lines, script) {
  const convert = CONVERTERS[script];
  if (!convert || lines.some((line) => KANA.test(line.text))) return lines;
  return lines.map((line) => {
    const text = convert(line.text);
    return [...text].length === [...line.text].length ? { ...line, text } : line;
  });
}

const withEvenChars = (lines) =>
  lines.filter((line) => line.text).map((line) => ({ ...line, chars: line.chars ?? evenChars(line) }));

function withWords(name, lines, krc, options) {
  const merged = alignWords(lines, krc, options);
  const worded = merged.filter((line) => line.chars).length;
  const total = merged.filter((line) => line.text).length;
  return { label: `${name} 行時間＋酷狗逐字（${worded}/${total} 行）`, lines: withEvenChars(merged) };
}

async function videoLyrics(track) {
  if (!track.duration) return { label: '影片沒有片長，不找歌詞', lines: [] };
  try {
    const krc = await kugouLines(track);
    return { label: krc.length ? '酷狗逐字' : '沒有片長對得上的歌詞', lines: krc };
  } catch (e) {
    console.error('酷狗歌詞失敗', e);
    return { label: `酷狗失敗：${e.message}`, lines: [] };
  }
}

async function lyricsInsteadOf(source, krc, track) {
  let lrc;
  try {
    lrc = await lrclibLines(track);
  } catch (e) {
    console.error('LRCLIB 歌詞失敗', e);
    return { label: `${source.name} 歌詞缺句，LRCLIB 失敗：${e.message}，用酷狗逐字`, lines: krc };
  }
  if (!lrc.length) return { label: `${source.name} 歌詞缺句，LRCLIB 沒有，用酷狗逐字`, lines: krc };
  return withWords(`${source.name} 歌詞缺句，LRCLIB`, lrc, krc, { anchor: true });
}

export async function lyricsFor(track) {
  if (track.kind === 'video') return videoLyrics(track);
  const source = sourceOf(track.source);
  let kugouError = null;
  const [lines, krc] = await Promise.all([
    source.timedLines(track),
    kugouLines(track).catch((e) => {
      kugouError = e;
      console.error('酷狗歌詞失敗', e);
      return [];
    })
  ]);
  const note = kugouError ? `，酷狗失敗：${kugouError.message}` : '';
  if (lines.length && krc.length && lines.at(-1).end < krc.at(-1).start) return lyricsInsteadOf(source, krc, track);
  if (lines.length && krc.length) return withWords(source.name, lines, krc);
  if (lines.length) return { label: `${source.name} 行時間${note}`, lines: withEvenChars(lines) };
  if (krc.length) return { label: '酷狗逐字', lines: krc };
  return { label: `沒有歌詞${note}`, lines: [] };
}
