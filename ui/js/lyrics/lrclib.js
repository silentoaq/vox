import { fetchJson } from '../host.js';

const DURATION_TOLERANCE = 4;
const LRC_LINE = /^\[(\d+):(\d+(?:\.\d+)?)\](.*)$/gm;

function parseLrc(text, duration) {
  const lines = [...text.matchAll(LRC_LINE)].map((line) => ({
    start: Math.round((Number(line[1]) * 60 + Number(line[2])) * 1000),
    text: line[3].trim()
  }));
  return lines.map((line, i) => ({ ...line, end: lines[i + 1]?.start ?? duration * 1000 }));
}

export async function lrclibLines(track) {
  const params = new URLSearchParams({ track_name: track.title, artist_name: track.artist });
  const found = await fetchJson(`https://lrclib.net/api/search?${params}`);
  const gap = (song) => Math.abs(song.duration - track.duration);
  const timed = found.filter((song) => song.syncedLyrics && gap(song) <= DURATION_TOLERANCE);
  if (!timed.length) return [];
  const song = timed.reduce((best, song) => (gap(song) < gap(best) ? song : best));
  return parseLrc(song.syncedLyrics, track.duration);
}
