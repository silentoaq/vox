if (window.top === window) return;
refuseMicrophone();
if (!(location.origin === 'https://open.spotify.com' && location.pathname.startsWith('/embed/'))) return;

const handle = createMediaGraph((message) => window.parent.postMessage(message, location.ancestorOrigins[0]));
window.addEventListener('message', (e) => {
  if (e.source === window.parent) handle(e.data);
});
