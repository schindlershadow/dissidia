// ?api= chooses another server in development only: on the real site a link could otherwise send the admin key or a recovery code to a stranger.
import { apiBase } from '../src/protocol.js';
import fs from 'node:fs';
let fails = 0; const ok = (c, m) => { if (!c) fails++; console.log(c ? 'ok  ' : 'FAIL', m); };
const link = '?api=https://stranger.example&debug=1';
ok(apiBase(link, false) === '' && apiBase(link, undefined) === '', 'a built site ignores ?api=');
ok(apiBase(link, true) === 'https://stranger.example', 'vite dev takes it');
ok(apiBase('', true) === '', 'no ?api=: same origin');
const main = fs.readFileSync(new URL('../src/main.js', import.meta.url), 'utf8');
ok(/API\.base = apiBase\(location\.search, import\.meta\.env\.DEV\)/.test(main) && !/get\('api'\)/.test(main), 'main.js uses it');
process.exit(fails ? 1 : 0);
