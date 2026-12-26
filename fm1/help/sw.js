/* The FM-1 guide without a connection. The page comes from the network when there is one, so it is always the newest, and from here
 * when there is none (or it takes over 3 s). Copyright (c) 2026 wake. */
const CACHE = 'fm1-help-1', FILES = ['./', 'manifest.webmanifest', 'icon-192.png', 'icon-512.png', 'fonts/jetbrains-mono-latin-400-normal.woff2', 'fonts/jetbrains-mono-latin-700-normal.woff2', 'fonts/jetbrains-mono-latin-800-normal.woff2', 'fonts/jost-latin-700-normal.woff2'];
self.addEventListener('install', e => e.waitUntil(caches.open(CACHE).then(c => c.addAll(FILES.map(f => new Request(f, { cache: 'reload' })))).then(() => self.skipWaiting())));
self.addEventListener('activate', e => e.waitUntil(caches.keys().then(k => Promise.all(k.filter(n => n.startsWith('fm1-help-') && n !== CACHE).map(n => caches.delete(n)))).then(() => self.clients.claim())));
self.addEventListener('fetch', e => {
  const r = e.request;
  if (r.method !== 'GET' || !r.url.startsWith(self.registration.scope)) return;
  const key = r.mode === 'navigate' ? './' : r;
  const net = fetch(r.mode === 'navigate' ? new Request(r.url, { cache: 'no-cache' }) : r).then(a => {
    if (a.ok) { const b = a.clone(); e.waitUntil(caches.open(CACHE).then(c => c.put(key, b))); }
    return a;
  });
  e.respondWith(caches.open(CACHE).then(c => c.match(key)).then(old => {
    if (!old) return net;
    if (r.mode !== 'navigate') { net.catch(() => {}); return old; }
    return Promise.race([net.then(a => a.ok ? a : old), new Promise(ok => setTimeout(() => ok(old), 3000))]).catch(() => old);
  }));
});
