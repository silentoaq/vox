import { toSimplified } from './chinese.js';

const ARTIST_MARK = /\s*[/／]\s*/g;
const ARTIST_SEPARATOR = /[、,，&＆/／]|\s+(?:x|feat\.?|ft\.?)\s+/i;
const MARKS = /[\u0300-\u036f\ufe0e\ufe0f\u200d]/g;
const PUNCTUATION = /[\s（）()【】[\]「」『』"'’·・．.,，!！?？~～\-—_|｜]/;
const SUBTITLE = /\s[-—–]\s|[（(【[「『《]/;
const EXCLUDE_MARK = /(^|\s)-+(?=\S)/g;
const WORD = /[a-z0-9]/;
const OUTSIDER_RANK = 3;

function outline(text) {
  const plain = toSimplified(text.normalize('NFKD').replace(MARKS, '').replace(/[đĐ]/g, 'd')).toLowerCase();
  const edges = new Set([0]);
  let flat = '';
  let last = '';
  for (const char of plain) {
    if (PUNCTUATION.test(char)) {
      edges.add(flat.length);
      last = '';
      continue;
    }
    if (last && WORD.test(last) !== WORD.test(char)) edges.add(flat.length);
    flat += char;
    last = char;
  }
  edges.add(flat.length);
  return { flat, edges };
}

const comparable = (text) => outline(text).flat;

function cut({ flat, edges }, from, to) {
  const inside = [...edges].filter((edge) => edge >= from && edge <= to).map((edge) => edge - from);
  return { flat: flat.slice(from, to), edges: new Set([0, to - from, ...inside]) };
}

function within(text, word) {
  if (!word) return false;
  const opens = WORD.test(word[0]);
  const closes = WORD.test(word.at(-1));
  for (let at = text.flat.indexOf(word); at >= 0; at = text.flat.indexOf(word, at + 1)) {
    if ((!opens || text.edges.has(at)) && (!closes || text.edges.has(at + word.length))) return true;
  }
  return false;
}

function mainTitle(title) {
  const at = title.search(SUBTITLE);
  return at > 0 ? title.slice(0, at) : title;
}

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

export const searchText = (query) =>
  (query.artist ? `${query.title} ${query.artist}` : query.title).replace(EXCLUDE_MARK, '$1');

function artistMatches(wanted, artist) {
  return artist
    .split(ARTIST_SEPARATOR)
    .map(outline)
    .some((name) => within(name, wanted.flat) || within(wanted, name.flat));
}

function titleWithArtist(text, name, artist) {
  if (!name) return false;
  const end = text.flat.length;
  if (text.flat.startsWith(name) && end > name.length) return artistMatches(cut(text, name.length, end), artist);
  if (text.flat.endsWith(name) && end > name.length) return artistMatches(cut(text, 0, end - name.length), artist);
  return false;
}

export function rankTracks(query, tracks) {
  const title = outline(query.title);
  const artist = outline(query.artist);
  const own = new Set(artist.flat ? tracks.filter((track) => artistMatches(artist, track.artist)) : []);
  const titleRank = (track) => {
    const names = [comparable(track.title), comparable(mainTitle(track.title))];
    if (names.some((name) => titleWithArtist(title, name, track.artist))) return 0;
    return names.includes(title.flat) ? 1 : 2;
  };
  return tracks
    .map((track) => ({ track, rank: (own.size && !own.has(track) ? OUTSIDER_RANK : 0) + titleRank(track) }))
    .sort((a, b) => a.rank - b.rank)
    .map(({ track }) => track);
}
