import { toSimplified } from './chinese.js';

const comparable = (text) => toSimplified(text).toLowerCase().replace(/\s+/g, '');

export function artistFirst(query, tracks) {
  const at = Math.max(query.lastIndexOf('/'), query.lastIndexOf('／'));
  const artist = at < 0 ? '' : comparable(query.slice(at + 1));
  if (!artist) return tracks;
  const title = comparable(query.slice(0, at));
  const rank = (track) => (!comparable(track.artist).includes(artist) ? 2 : comparable(track.title).includes(title) ? 0 : 1);
  return tracks
    .map((track) => ({ track, rank: rank(track) }))
    .sort((a, b) => a.rank - b.rank)
    .map(({ track }) => track);
}
