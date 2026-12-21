import { toSimplified } from './chinese.js';

const ARTIST_MARK = /\s*[/／]\s*/g;
const ARTIST_SEPARATOR = /[、,，&＆/／]|\s+(?:x|feat\.?|ft\.?)\s+/i;
const MARKS = /[\u0300-\u036f\ufe0e\ufe0f\u200d]/g;
const PUNCTUATION = /[\s（）()【】[\]「」『』"'’·・．.,，!！?？~～\-—_|｜]/g;
const OUTSIDER_RANK = 3;

const comparable = (text) =>
  toSimplified(text.normalize('NFKD').replace(MARKS, '').replace(/[đĐ]/g, 'd').replace(PUNCTUATION, '')).toLowerCase();

export function parseSongQuery(text) {
  const trimmed = text.trim();
  const last = [...trimmed.matchAll(ARTIST_MARK)].at(-1);
  if (last) {
    const title = trimmed.slice(0, last.index).trim();
    const artist = trimmed.slice(last.index + last[0].length).trim();
    if (title && artist) return { title, artist };
  }
  return { title: trimmed, artist: '' };
}

export const searchText = (query) => (query.artist ? `${query.title} ${query.artist}` : query.title);

function artistMatches(wanted, artist) {
  return artist
    .split(ARTIST_SEPARATOR)
    .map(comparable)
    .some((name) => name && (name.includes(wanted) || wanted.includes(name)));
}

export function rankTracks(query, tracks) {
  const title = comparable(query.title);
  const artist = comparable(query.artist);
  const own = new Set(artist ? tracks.filter((track) => artistMatches(artist, track.artist)) : []);
  const titleRank = (track) => {
    const name = comparable(track.title);
    return name === title ? 0 : name.includes(title) ? 1 : 2;
  };
  return tracks
    .map((track) => ({ track, rank: (own.size && !own.has(track) ? OUTSIDER_RANK : 0) + titleRank(track) }))
    .sort((a, b) => a.rank - b.rank)
    .map(({ track }) => track);
}
