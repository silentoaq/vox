if (window.top !== window || location.origin !== 'https://www.youtube.com') return;
refuseMicrophone();

const AD_KEYS = ['adPlacements', 'adSlots', 'playerAds', 'adBreakHeartbeatParams'];
const SKIP_BUTTONS = '.ytp-skip-ad-button, .ytp-ad-skip-button, .ytp-ad-skip-button-modern';
const FIND_PLAYER_MS = 100;
const TICK_MS = 1000;
const BUFFERING = 3;
const STYLE = `
html, body { overflow: hidden !important; background: #000 !important; }
#movie_player { position: fixed !important; inset: 0 !important; width: 100vw !important; height: 100vh !important;
  z-index: 2147483647 !important; background: #000 !important; }
.ytp-chrome-top, .ytp-chrome-bottom, .ytp-gradient-top, .ytp-gradient-bottom, .ytp-pause-overlay, .ytp-ce-element,
.ytp-endscreen-content, .ytp-autonav-endscreen-countdown-overlay, .ytp-watermark, .ytp-cards-teaser, .ytp-paid-content-overlay,
.ytp-suggested-action, .ytp-large-play-button, .iv-branding, .ytp-caption-window-container { display: none !important; }
`;

function stripAds(value) {
  if (!value || typeof value !== 'object') return;
  for (const key of AD_KEYS) delete value[key];
  stripAds(value.playerResponse);
}

const parse = JSON.parse;
JSON.parse = function (...args) {
  const value = parse.apply(this, args);
  stripAds(value);
  return value;
};
const readJson = Response.prototype.json;
Response.prototype.json = async function () {
  const value = await readJson.call(this);
  stripAds(value);
  return value;
};
let initialResponse;
Object.defineProperty(window, 'ytInitialPlayerResponse', {
  configurable: true,
  get: () => initialResponse,
  set(value) {
    stripAds(value);
    initialResponse = value;
  }
});

const style = document.createElement('style');
style.textContent = STYLE;
if (document.documentElement) document.documentElement.append(style);
else
  new MutationObserver((_, observer) => {
    if (!document.documentElement) return;
    observer.disconnect();
    document.documentElement.append(style);
  }).observe(document, { childList: true });

const handleAudio = createMediaGraph(videoChannel.post);
let player = null;
let wanted = false;

const play = HTMLMediaElement.prototype.play;
HTMLMediaElement.prototype.play = function (...args) {
  if (!wanted) return Promise.reject(new DOMException('Vox 沒有要播', 'NotAllowedError'));
  return play.apply(this, args);
};

const adShowing = () => player.classList.contains('ad-showing');

function report() {
  const video = player.querySelector('video');
  videoChannel.post({
    kind: 'state',
    id: player.getVideoData().video_id,
    state: adShowing() ? BUFFERING : player.getPlayerState(),
    time: player.getCurrentTime(),
    duration: player.getDuration(),
    ad: adShowing(),
    hidden: document.hidden,
    buffered: video ? video.readyState : -1,
    playable: player.getPlayerResponse()?.playabilityStatus?.status ?? ''
  });
}

function skipAd() {
  if (!adShowing()) return;
  const video = player.querySelector('video');
  if (video && Number.isFinite(video.duration)) video.currentTime = video.duration;
  player.querySelector(SKIP_BUTTONS)?.click();
}

function tick() {
  window._lact = Date.now();
  skipAd();
  report();
}

function command(message) {
  switch (message.kind) {
    case 'load':
      wanted = message.autoplay;
      if (wanted) player.loadVideoById(message.id, message.start);
      else player.cueVideoById(message.id, message.start);
      break;
    case 'play':
      wanted = true;
      player.playVideo();
      break;
    case 'pause':
      wanted = false;
      player.pauseVideo();
      break;
    case 'stop':
      wanted = false;
      player.stopVideo();
      break;
    case 'seek':
      player.seekTo(message.seconds, true);
      break;
    default:
      throw new Error(`YouTube 播放頁看不懂的指令：${message.kind}`);
  }
  report();
}

function adopt(element) {
  player = element;
  player.setAutonav(false);
  player.unMute();
  player.setVolume(100);
  player.addEventListener('onStateChange', report);
  player.addEventListener('onError', (code) => videoChannel.post({ kind: 'error', code, id: player.getVideoData().video_id }));
  videoChannel.listen((message) => handleAudio(message) || command(message));
  setInterval(tick, TICK_MS);
  window.dispatchEvent(new Event('resize'));
  videoChannel.post({ kind: 'ready' });
}

const finding = setInterval(() => {
  const element = document.getElementById('movie_player');
  if (typeof element?.getPlayerState !== 'function') return;
  clearInterval(finding);
  adopt(element);
}, FIND_PLAYER_MS);
