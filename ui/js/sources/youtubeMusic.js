import { call, fetchJson, on } from '../host.js';
import { language } from '../i18n.js';
import { urlOf } from '../link.js';
import { writeLog } from '../log.js';
import { TrackNotFound } from '../trackNotFound.js';
import { first, walk } from '../walk.js';

const WEB_CLIENT = { clientName: 'WEB_REMIX', clientVersion: '1.20250101.01.00' };
const TIMED_CLIENT = { clientName: '26', clientVersion: '7.01.05' };
const VIDEO_CLIENT = { clientName: 'WEB', clientVersion: '2.20250101.00.00' };
const MUSIC_HOST = 'music.youtube.com';
const SEARCH_PARAMS = {
  song: 'EgWKAQIIAWoKEAkQBRAKEAMQBA%3D%3D',
  video: 'EgWKAQIQAWoKEAkQChAFEAMQBA%3D%3D'
};
const RADIO_PREFIX = 'RDAMVM';
const LIBRARY_PLAYLISTS = 'FEmusic_liked_playlists';
const CHARTS = 'FEmusic_charts';
const HOME = 'FEmusic_home';
const PLAYLIST_BROWSE_PREFIX = 'VL';
const SONG_VIDEO_TYPE = 'MUSIC_VIDEO_TYPE_ATV';
const UPLOAD_VIDEO_TYPE = 'MUSIC_VIDEO_TYPE_UGC';
const VIDEO_LOCKUP = 'LOCKUP_CONTENT_TYPE_VIDEO';
const CLOCK = /^\d+:\d{2}(:\d{2})?$/;
const NOT_ORIGINAL = /伴奏|翻唱|instrumental|karaoke|\bcover\b/i;
const LYRICS_PAGE = 'MUSIC_PAGE_TYPE_TRACK_LYRICS';
const ALBUM_PAGE = 'MUSIC_PAGE_TYPE_ALBUM';
const UNSTARTED = -1;
const PLAYING = 1;
const ENDED = 0;
const LAYOUT_ATTRIBUTES = ['class', 'hidden', 'data-view', 'data-idle', 'data-active', 'data-window-hidden'];
const SEEK_SETTLE_SECONDS = 1;
const WATCH_MS = 1000;
const WRONG_VIDEO_MS = 3000;
const STALL_MS = 15000;
const RETRY_MS = 1000;
const REOPEN_TRIES = 2;
const STATE_NAMES = { [-1]: '還沒開始', 0: '播完', 1: '播放中', 2: '暫停', 3: '緩衝中', 5: '已備好' };
const LINK_HOSTS = new Set(['youtube.com', 'www.youtube.com', 'm.youtube.com', 'music.youtube.com']);
const SHORT_LINK_HOST = 'youtu.be';
const LINK_PATH = /^\/(?:shorts|live|embed)\/([^/]+)/;
const VIDEO_ID = /^[A-Za-z0-9_-]{11}$/;

function innertube(path, body, client, { anonymous = client === TIMED_CLIENT } = {}) {
  return fetchJson(`https://${MUSIC_HOST}/youtubei/v1/${path}?prettyPrint=false`, {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ ...body, context: { client: client === TIMED_CLIENT ? client : { ...client, hl: language.id() } } }),
    anonymous
  });
}

const runsText = (node) => (node?.runs ?? []).map((run) => run.text).join('');
const columnText = (column) => runsText(column.musicResponsiveListItemFlexColumnRenderer?.text);
const pageTypeOf = (run) =>
  run.navigationEndpoint?.browseEndpoint?.browseEndpointContextSupportedConfigs?.browseEndpointContextMusicConfig
    ?.pageType;

function seconds(clock) {
  return clock ? clock.split(':').reduce((total, piece) => total * 60 + Number(piece), 0) : 0;
}

function idOfLink(text) {
  const url = urlOf(text);
  if (!url) return null;
  const id =
    url.hostname === SHORT_LINK_HOST
      ? url.pathname.slice(1)
      : !LINK_HOSTS.has(url.hostname)
        ? null
        : url.pathname === '/watch'
          ? url.searchParams.get('v')
          : LINK_PATH.exec(url.pathname)?.[1];
  return id && VIDEO_ID.test(id) ? id : null;
}

async function search(query) {
  const lists = await Promise.all([searchKind(query, 'song'), searchKind(query, 'video')]);
  const found = new Map();
  for (const track of lists.flat()) {
    const known = found.get(track.id);
    if (!known || (!known.duration && track.duration)) found.set(track.id, track);
  }
  return Promise.all(
    [...found.values()].map(async (result) => (result.duration ? result : { ...result, duration: (await track(result.id)).duration }))
  );
}

async function searchKind(query, kind) {
  const res = await innertube('search', { query, params: SEARCH_PARAMS[kind] }, WEB_CLIENT, { anonymous: true });
  const tracks = [];
  for (const item of walk(res, 'musicResponsiveListItemRenderer')) {
    const id = item.playlistItemData?.videoId ?? first(item, 'videoId');
    const columns = item.flexColumns ?? [];
    if (!id || columns.length < 2) continue;
    const parts = columnText(columns[1]).split(' • ');
    const clock = [...parts].reverse().find((part) => CLOCK.test(part.trim()));
    const thumbs = first(item.thumbnail ?? {}, 'thumbnails') ?? [];
    tracks.push({
      source: 'ytm',
      kind,
      id,
      title: columnText(columns[0]),
      artist: parts[0] ?? '',
      album: kind === 'song' && parts.length > 2 ? parts[1] : '',
      duration: seconds(clock?.trim()),
      thumb: thumbs.at(-1)?.url ?? ''
    });
  }
  return tracks;
}

function panelTrack(panel) {
  const byline = panel.longBylineText?.runs ?? [];
  return {
    source: 'ytm',
    kind: first(panel.navigationEndpoint ?? {}, 'musicVideoType') === SONG_VIDEO_TYPE ? 'song' : 'video',
    id: panel.videoId,
    title: runsText(panel.title),
    artist: runsText(panel.longBylineText).split(' • ')[0],
    album: byline.find((run) => pageTypeOf(run) === ALBUM_PAGE)?.text ?? '',
    duration: seconds(runsText(panel.lengthText)),
    thumb: panel.thumbnail?.thumbnails?.at(-1)?.url ?? ''
  };
}

async function track(id) {
  const res = await innertube('next', { videoId: id, isAudioOnly: true }, WEB_CLIENT);
  const panel = [...walk(res, 'playlistPanelVideoRenderer')].find((item) => item.videoId === id);
  if (!panel) throw new TrackNotFound(`YouTube Music 查不到 ${id}`);
  return panelTrack(panel);
}

async function radio({ id }) {
  const res = await innertube('next', { videoId: id, playlistId: RADIO_PREFIX + id, isAudioOnly: true }, WEB_CLIENT);
  return (first(res, 'playlistPanelRenderer')?.contents ?? [])
    .map((item) => item.playlistPanelVideoRenderer ?? item.playlistPanelVideoWrapperRenderer?.primaryRenderer?.playlistPanelVideoRenderer)
    .filter((panel) => panel?.videoId && panel.videoId !== id)
    .filter((panel) => first(panel.navigationEndpoint ?? {}, 'musicVideoType') !== UPLOAD_VIDEO_TYPE)
    .map(panelTrack)
    .filter((track) => !NOT_ORIGINAL.test(track.title));
}

const continued = (token, client) => innertube('browse', { continuation: token }, client);

async function playlists() {
  let res = await innertube('browse', { browseId: LIBRARY_PLAYLISTS }, WEB_CLIENT);
  const lists = [];
  for (;;) {
    for (const item of walk(res, 'musicTwoRowItemRenderer')) {
      const browseId = item.navigationEndpoint?.browseEndpoint?.browseId;
      if (!browseId) continue;
      lists.push({
        id: browseId,
        name: runsText(item.title),
        detail: runsText(item.subtitle),
        thumb: first(item.thumbnailRenderer ?? {}, 'thumbnails')?.at(-1)?.url ?? ''
      });
    }
    const token = first(res, 'continuationCommand')?.token;
    if (!token) return lists;
    res = await continued(token, WEB_CLIENT);
  }
}

function playlistItemTrack(item) {
  const columns = item.flexColumns;
  return {
    source: 'ytm',
    kind: first(item.overlay ?? {}, 'musicVideoType') === SONG_VIDEO_TYPE ? 'song' : 'video',
    id: item.playlistItemData.videoId,
    title: columnText(columns[0]),
    artist: columnText(columns[1]),
    album: columns[2] ? columnText(columns[2]) : '',
    thumb: first(item.thumbnail ?? {}, 'thumbnails')?.at(-1)?.url ?? ''
  };
}

async function musicPlaylistTracks(browseId) {
  const shelf = first(await innertube('browse', { browseId }, WEB_CLIENT), 'musicPlaylistShelfRenderer');
  if (!shelf) throw new Error(`YouTube Music 歌單 ${browseId} 沒有歌曲清單`);
  let items = shelf.contents ?? [];
  const tracks = [];
  for (;;) {
    for (const entry of items) {
      const item = entry.musicResponsiveListItemRenderer;
      if (item?.playlistItemData?.videoId) tracks.push(playlistItemTrack(item));
    }
    const token = items.at(-1)?.continuationItemRenderer?.continuationEndpoint?.continuationCommand?.token;
    if (!token) return tracks;
    items = first(await continued(token, WEB_CLIENT), 'continuationItems') ?? [];
  }
}

function lockupTrack(lockup) {
  const metadata = lockup.metadata.lockupMetadataViewModel;
  const badges = [...walk(lockup.contentImage, 'thumbnailBadgeViewModel')].map((badge) => badge.text);
  return {
    source: 'ytm',
    kind: 'video',
    id: lockup.contentId,
    title: metadata.title.content,
    artist: first(metadata.metadata ?? {}, 'metadataParts')?.[0]?.text?.content ?? '',
    album: '',
    duration: seconds(badges.find((text) => CLOCK.test(text))),
    thumb: lockup.contentImage.thumbnailViewModel.image.sources.at(-1).url
  };
}

function ownedVideoTrack(video) {
  return {
    source: 'ytm',
    kind: 'video',
    id: video.videoId,
    title: runsText(video.title),
    artist: runsText(video.shortBylineText),
    album: '',
    duration: Number(video.lengthSeconds ?? 0),
    thumb: video.thumbnail.thumbnails.at(-1).url
  };
}

function videoEntryTrack(entry) {
  if (entry.lockupViewModel?.contentType === VIDEO_LOCKUP) return lockupTrack(entry.lockupViewModel);
  if (entry.playlistVideoRenderer?.isPlayable) return ownedVideoTrack(entry.playlistVideoRenderer);
  return null;
}

async function videoPlaylistTracks(browseId) {
  const section = first(await innertube('browse', { browseId }, VIDEO_CLIENT), 'itemSectionRenderer');
  if (!section) throw new Error(`YouTube 播放清單 ${browseId} 沒有影片清單`);
  let items = (first(section, 'playlistVideoListRenderer') ?? section).contents ?? [];
  const tracks = [];
  for (;;) {
    for (const entry of items) {
      const track = videoEntryTrack(entry);
      if (track) tracks.push(track);
    }
    const last = items.at(-1);
    const token = first(last?.continuationItemViewModel ?? last?.continuationItemRenderer ?? {}, 'token');
    if (!token) return tracks;
    items = first(await continued(token, VIDEO_CLIENT), 'continuationItems') ?? [];
  }
}

async function playlistTracks(browseId) {
  const [videos, songs] = await Promise.all([videoPlaylistTracks(browseId), musicPlaylistTracks(browseId)]);
  const known = new Map(songs.map((song) => [song.id, song]));
  return videos.map((video) => ({ ...video, ...known.get(video.id) }));
}

async function charts() {
  const res = await innertube('browse', { browseId: CHARTS }, WEB_CLIENT);
  const lists = [];
  for (const shelf of walk(res, 'musicCarouselShelfRenderer')) {
    for (const item of shelf.contents ?? []) {
      const card = item.musicTwoRowItemRenderer;
      const browseId = card?.navigationEndpoint?.browseEndpoint?.browseId;
      if (browseId?.startsWith(PLAYLIST_BROWSE_PREFIX)) lists.push({ id: browseId, name: runsText(card.title) });
    }
  }
  return lists;
}

async function recommended() {
  const res = await innertube('browse', { browseId: HOME }, WEB_CLIENT);
  const tracks = [];
  const seen = new Set();
  for (const item of walk(res, 'musicResponsiveListItemRenderer')) {
    const id = item.playlistItemData?.videoId;
    const columns = item.flexColumns ?? [];
    if (!id || columns.length < 2 || seen.has(id)) continue;
    seen.add(id);
    const parts = columnText(columns[1]).split(' • ');
    tracks.push({
      source: 'ytm',
      kind: first(item.overlay ?? {}, 'musicVideoType') === SONG_VIDEO_TYPE ? 'song' : 'video',
      id,
      title: columnText(columns[0]),
      artist: parts[0] ?? '',
      album: parts.length > 2 ? parts[1] : '',
      duration: 0,
      thumb: first(item.thumbnail ?? {}, 'thumbnails')?.at(-1)?.url ?? ''
    });
  }
  return tracks;
}

async function timedLines(song) {
  const next = await innertube('next', { videoId: song.id }, TIMED_CLIENT);
  let browseId = null;
  for (const endpoint of walk(next, 'browseEndpoint')) {
    if (endpoint.browseEndpointContextSupportedConfigs?.browseEndpointContextMusicConfig?.pageType === LYRICS_PAGE)
      browseId = endpoint.browseId;
  }
  if (!browseId) return [];
  const data = first(await innertube('browse', { browseId }, TIMED_CLIENT), 'timedLyricsData') ?? [];
  return data
    .filter((entry) => entry.cueRange)
    .map((entry) => {
      const text = (entry.lyricLine ?? '').trim();
      return {
        start: Number(entry.cueRange.startTimeMilliseconds),
        end: Number(entry.cueRange.endTimeMilliseconds),
        text: text === '♪' ? '' : text
      };
    });
}

let ready = false;
let loaded = null;
let report = { id: null, state: UNSTARTED, time: 0, duration: 0, at: 0 };
let seekTarget = null;
let seen = null;
let goodAt = 0;
let wrongSince = null;
let reopens = 0;
let gaveUp = false;
let loadFailures = 0;
let down = null;
let retryAt = 0;
const audio = new Map();

const failed = (what) => (e) => console.error(`YouTube 播放頁${what}失敗`, e);

function command(message) {
  if (ready) call('video.send', { message }).catch(failed('指令'));
}

function setAudio(message) {
  audio.set(message.kind, message);
  command(message);
}

function replay() {
  for (const message of audio.values()) command(message);
  if (loaded) command({ kind: 'load', ...loaded, start: report.time });
}

function pageState(now) {
  if (!ready) return '播放頁還沒開好';
  if (!seen) return '播放頁沒有回報';
  return [
    `${Math.round((now - seen.at) / 1000)} 秒前回報 ${STATE_NAMES[seen.state] ?? seen.state}`,
    `第 ${Math.round(seen.time)} 秒`,
    seen.ad ? '有廣告' : '沒廣告',
    seen.hidden ? '頁面被隱藏' : '頁面看得見',
    `資料 ${seen.buffered}`,
    seen.playable || '沒有可播狀態'
  ].join('，');
}

function open() {
  ready = false;
  seen = null;
  wrongSince = null;
  down = null;
  goodAt = performance.now();
  call('video.open', { id: loaded.id }).catch(failed('開啟'));
}

function reload(reason) {
  writeLog(`${reason}，重開播放頁`);
  open();
}

function reopen(reason, onError) {
  if (reopens === REOPEN_TRIES) {
    wrongSince = null;
    goodAt = performance.now();
    gaveUp = true;
    loaded.autoplay = false;
    command({ kind: 'stop' });
    onError(`${reason}，重開 ${reopens} 次還是一樣`);
    return;
  }
  reopens++;
  writeLog(`${reason}，重開播放頁第 ${reopens} 次`);
  open();
}

function watch(onError) {
  if (!loaded) return;
  const now = performance.now();
  if (down !== null) {
    if (now >= retryAt) reload(down);
    return;
  }
  if (gaveUp) return;
  if (wrongSince !== null && now - wrongSince >= WRONG_VIDEO_MS) {
    reopen(`播放頁在播別的影片 ${seen.id}，要的是 ${loaded.id}`, onError);
    return;
  }
  if (!loaded.autoplay || now - goodAt < (ready ? STALL_MS : STALL_MS * 2 ** loadFailures)) return;
  const reason = `播放頁 ${Math.round((now - goodAt) / 1000)} 秒沒在播 ${loaded.id}，${pageState(now)}`;
  if (ready) {
    reopen(reason, onError);
    return;
  }
  loadFailures++;
  reload(reason);
}

function follow(box) {
  let placed = '';
  let measuring = false;
  const place = () => {
    measuring = false;
    const rect = box.getBoundingClientRect();
    const bounds = {
      x: rect.left,
      y: rect.top,
      width: rect.width,
      height: rect.height,
      scale: window.devicePixelRatio,
      visible: box.checkVisibility({ visibilityProperty: true }) && rect.width > 0 && rect.height > 0
    };
    const key = JSON.stringify(bounds);
    if (key === placed) return;
    placed = key;
    call('video.place', bounds).catch(failed('擺放'));
  };
  const measure = () => {
    if (measuring) return;
    measuring = true;
    setTimeout(place);
  };
  new ResizeObserver(measure).observe(box);
  new MutationObserver(measure).observe(document.body, { attributes: true, subtree: true, attributeFilter: LAYOUT_ATTRIBUTES });
  window.addEventListener('resize', measure);
  measure();
}

const player = {
  async mount(element, { onChange, onEnded, onError, onOutputsFailed }) {
    const box = document.createElement('div');
    box.className = 'source';
    box.dataset.source = 'ytm';
    element.append(box);
    on('video', (message) => {
      switch (message.kind) {
        case 'ready':
          ready = true;
          down = null;
          loadFailures = 0;
          replay();
          onChange();
          break;
        case 'state': {
          if (!loaded) return;
          seen = { ...message, at: performance.now() };
          if (message.id !== loaded.id) {
            if (!message.ad) wrongSince ??= seen.at;
            return;
          }
          wrongSince = null;
          const playing = message.state === PLAYING && message.time !== report.time;
          if (playing) reopens = 0;
          if (playing || !loaded.autoplay) goodAt = seen.at;
          const ended = message.state === ENDED && report.state !== ENDED;
          report = seen;
          if (ended) onEnded();
          onChange();
          break;
        }
        case 'error':
          gaveUp = true;
          onError(message.code);
          break;
        case 'app-outputs-failed':
          onOutputsFailed(message.message);
          break;
        case 'gone': {
          console.error(message.message);
          const wasReady = ready;
          ready = false;
          if (!loaded || gaveUp) break;
          if (wasReady) reopen(message.message, onError);
          else {
            down = message.message;
            retryAt = performance.now() + RETRY_MS * 2 ** loadFailures++;
          }
          onChange();
          break;
        }
        default:
          throw new Error(`YouTube 播放頁傳來看不懂的訊息：${message.kind}`);
      }
    });
    follow(box);
    setInterval(() => watch(onError), WATCH_MS);
    window.addEventListener('online', () => {
      if (down !== null) reload(down);
    });
  },
  load({ id }, autoplay) {
    seekTarget = null;
    loaded = { id, autoplay };
    report = { id, state: UNSTARTED, time: 0, duration: 0, at: performance.now() };
    goodAt = report.at;
    wrongSince = null;
    reopens = 0;
    gaveUp = false;
    if (ready) command({ kind: 'load', ...loaded, start: 0 });
    else open();
  },
  play() {
    if (loaded && !loaded.autoplay) {
      loaded.autoplay = true;
      reopens = 0;
      gaveUp = false;
    }
    if (down !== null) reload(down);
    command({ kind: 'play' });
  },
  pause() {
    if (loaded) loaded.autoplay = false;
    command({ kind: 'pause' });
  },
  stop() {
    loaded = null;
    down = null;
    command({ kind: 'stop' });
  },
  seek(sec) {
    seekTarget = sec;
    report = { ...report, time: sec, at: performance.now() };
    goodAt = report.at;
    command({ kind: 'seek', seconds: sec });
  },
  setVolume: (volume) => setAudio({ kind: 'app-volume', level: volume / 100 }),
  setMuted: (muted) => setAudio({ kind: 'app-mute', muted }),
  currentTime() {
    const elapsed = report.state === PLAYING ? (performance.now() - report.at) / 1000 : 0;
    const reported = report.duration ? Math.min(report.time + elapsed, report.duration) : report.time + elapsed;
    if (seekTarget !== null && Math.abs(reported - seekTarget) > SEEK_SETTLE_SECONDS) return seekTarget;
    seekTarget = null;
    return reported;
  },
  duration: () => report.duration,
  isPlaying: () => report.state === PLAYING,
  unreachable: () => loaded !== null && !ready && loadFailures > 1,
  setEffects: (settings) => setAudio({ kind: 'app-effects', settings }),
  setPitch: (semitones) => setAudio({ kind: 'app-pitch', semitones }),
  setOutputs: (sinks) => setAudio({ kind: 'app-outputs', sinks })
};

async function whoAmI() {
  const header = first(await innertube('account/account_menu', {}, WEB_CLIENT), 'activeAccountHeaderRenderer');
  if (!header) return null;
  return { name: runsText(header.accountName), avatar: header.accountPhoto?.thumbnails?.at(-1)?.url ?? '' };
}

export const youtubeMusic = {
  id: 'ytm',
  name: 'YouTube',
  site: 'youtube',
  webUrl: (id) => `https://music.youtube.com/watch?v=${id}`,
  idOfLink,
  search,
  track,
  radio,
  playlists,
  playlistTracks,
  charts,
  recommended,
  timedLines,
  whoAmI,
  accountChanged() {},
  player
};
