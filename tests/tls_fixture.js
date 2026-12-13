// Test-only local TLS peers. No credentials or external network access.
const tls = require('tls');
const net = require('net');
const fs = require('fs');
const [key, cert, expiredCert, crossCert, portFile] = process.argv.slice(2);
const ports = {};
function record(name, server) {
  ports[name] = server.address().port;
  if (Object.keys(ports).length === 7) fs.writeFileSync(portFile, JSON.stringify(ports));
}
function peer(certificate, name) {
  const server = tls.createServer({key: fs.readFileSync(key), cert: fs.readFileSync(certificate), minVersion: 'TLSv1.2', maxVersion: 'TLSv1.2'}, socket => {
    socket.setTimeout(5000, () => socket.destroy());
    socket.once('data', () => socket.end('HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}'));
    socket.on('error', () => {});
  });
  server.on('tlsClientError', () => {});
  server.listen(0, '127.0.0.1', () => record(name, server));
}
peer(cert, 'valid');
peer(expiredCert, 'expired');
peer(crossCert, 'cross');
// Accept TCP but deliberately withhold the TLS handshake for cancellation.
const stalled = net.createServer(socket => socket.on('error', () => {}));
stalled.listen(0, '127.0.0.1', () => record('stalled', stalled));

// Minimal Gateway peer. Require a masked Identify, heartbeat and pong before
// asking the client to resume. Split one event across TLS writes and frames.
const crypto = require('crypto');
let gatewayConnections = 0;
const gateway = tls.createServer({
    key: fs.readFileSync(key), cert: fs.readFileSync(cert),
    minVersion: 'TLSv1.2', maxVersion: 'TLSv1.2'
}, socket => {
    const resumed = gatewayConnections++ > 0;
    let upgraded = false, identified = false, heartbeats = 0, pong = false, reconnect = false;
    let input = Buffer.alloc(0);
    socket.setTimeout(8000, () => socket.destroy());
    socket.on('error', () => {});
    const frame = (op, payload, fin = true) => {
        const bytes = Buffer.from(payload);
        if (bytes.length > 125) throw new Error('test frame exceeds short length');
        return Buffer.concat([Buffer.from([(fin ? 128 : 0) | op, bytes.length]), bytes]);
    };
    const send = obj => socket.write(frame(1, JSON.stringify(obj)));
    socket.on('data', data => {
        input = Buffer.concat([input, data]);
        if (input.length > 8192) return socket.destroy();
        if (!upgraded) {
            const end = input.indexOf('\r\n\r\n');
            if (end < 0) return;
            const keyLine = /^Sec-WebSocket-Key: ([A-Za-z0-9+/=]+)\r?$/im.exec(input.subarray(0, end).toString());
            if (!keyLine || Buffer.from(keyLine[1], 'base64').length !== 16) return socket.destroy();
            const accept = crypto.createHash('sha1')
                .update(keyLine[1] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64');
            const head = 'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n' +
                'Connection: Upgrade\r\nSec-WebSocket-Accept: ' + accept + '\r\n\r\n';
            socket.write(Buffer.concat([Buffer.from(head), frame(1, '{"op":10,"d":{"heartbeat_interval":1100}}')]));
            input = input.subarray(end + 4);
            upgraded = true;
        }
        while (input.length >= 2) {
            const op = input[0], size = input[1] & 127;
            if (!(input[1] & 128) || size === 127) return socket.destroy();
            const offset = size === 126 ? 4 : 2;
            if (input.length < offset) return;
            const length = size === 126 ? input.readUInt16BE(2) : size;
            if (input.length < offset + 4 + length) return;
            const bytes = Buffer.from(input.subarray(offset + 4, offset + 4 + length));
            for (let i = 0; i < length; i++) bytes[i] ^= input[offset + i % 4];
            input = input.subarray(offset + 4 + length);
            if (op === 0x8a) {
                if (bytes.toString() !== 'fixture ping') return socket.destroy();
                pong = true;
            } else if (op === 0x81) {
                let obj;
                try { obj = JSON.parse(bytes.toString()); } catch { return socket.destroy(); }
                if (obj.op === 1) {
                    heartbeats++;
                    send({op: 11, d: null});
                } else if (obj.op === (resumed ? 6 : 2) && !identified &&
                           obj.d.token === 'fixture.never_a_real_token') {
                    identified = true;
                    if (resumed) {
                        if (obj.d.session_id !== 'fixture_session' || obj.d.seq !== 2)
                            return socket.destroy();
                        send({op: 0, t: 'RESUMED', s: 3, d: {}});
                    } else {
                        if (obj.d.intents !== 3585) return socket.destroy();
                        send({op: 0, t: 'READY', s: 1, d: {
                            session_id: 'fixture_session', resume_gateway_url: 'wss://gateway.discord.gg'
                        }});
                        const dispatch = JSON.stringify({op: 0, t: 'MESSAGE_CREATE', s: 2,
                            d: {content: 'fixture message \u03b1', channel_id: '123'}});
                        socket.write(frame(1, dispatch.slice(0, 40), false));
                        socket.write(frame(9, 'fixture ping'));
                        socket.write(frame(0, dispatch.slice(40)));
                    }
                } else return socket.destroy();
            } else return socket.destroy();
            if (!resumed && identified && heartbeats >= 2 && pong && !reconnect) {
                reconnect = true;
                send({op: 7, d: null});
            }
        }
    });
});
gateway.on('tlsClientError', () => {});
gateway.listen(0, '127.0.0.1', () => record('gateway', gateway));

const files = tls.createServer({
    key: fs.readFileSync(key), cert: fs.readFileSync(cert),
    minVersion: 'TLSv1.2', maxVersion: 'TLSv1.2'
}, socket => {
    const blob = Buffer.from([65, 0, 255, 90]);
    let input = Buffer.alloc(0);
    socket.setTimeout(5000, () => socket.destroy());
    socket.on('error', () => {});
    socket.on('data', data => {
        input = Buffer.concat([input, data]);
        if (input.length > 8192) return socket.destroy();
        const end = input.indexOf('\r\n\r\n');
        if (end < 0) return;
        const header = input.subarray(0, end).toString();
        if (header.startsWith('GET /attachments/1/2/fixture.bin HTTP/1.1')) {
            if (/authorization:/i.test(header)) return socket.destroy();
            return socket.end(Buffer.concat([
                Buffer.from('HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n'),
                blob, Buffer.from('\r\n0\r\n\r\n')
            ]));
        }
        const boundary = /boundary=(RetroCord[a-f0-9]{48})/.exec(header);
        const length = /Content-Length: (\d+)/.exec(header);
        if (!header.startsWith('POST /api/v10/channels/123/messages HTTP/1.1') ||
            !header.includes('Authorization: Bot fixture_bot') || !boundary || !length)
            return socket.destroy();
        const size = Number(length[1]);
        if (input.length < end + 4 + size) return;
        const body = input.subarray(end + 4);
        const name = boundary[1];
        const expected = Buffer.concat([
            Buffer.from('--' + name + '\r\nContent-Disposition: form-data; name="payload_json"\r\n' +
                'Content-Type: application/json\r\n\r\n{"content":"fixture"}\r\n--' + name +
                '\r\nContent-Disposition: form-data; name="files[0]"; filename="fixture.bin"\r\n' +
                'Content-Type: application/octet-stream\r\n\r\n'),
            blob, Buffer.from('\r\n--' + name + '--\r\n')
        ]);
        if (!body.equals(expected) || size !== expected.length) return socket.destroy();
        socket.end('HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}');
    });
});
files.on('tlsClientError', () => {});
files.listen(0, '127.0.0.1', () => record('files', files));

// Exercise the actual Windows sign-in UI and TLS requests without Discord accounts.
const oauth = tls.createServer({
    key: fs.readFileSync(key), cert: fs.readFileSync(cert),
    minVersion: 'TLSv1.2', maxVersion: 'TLSv1.2'
}, socket => {
    let input = Buffer.alloc(0);
    socket.setTimeout(5000, () => socket.destroy());
    socket.on('error', () => {});
    const response = (status, obj) => {
        const body = JSON.stringify(obj);
        socket.end(`HTTP/1.1 ${status}\r\nContent-Type: application/json\r\n` +
            `Content-Length: ${Buffer.byteLength(body)}\r\n\r\n${body}`);
    };
    socket.on('data', data => {
        input = Buffer.concat([input, data]);
        if (input.length > 8192) return socket.destroy();
        const end = input.indexOf('\r\n\r\n');
        if (end < 0) return;
        const header = input.subarray(0, end).toString();
        const auth = /^Authorization: Bearer (.+)\r?$/im.exec(header);
        if (header.startsWith('POST /api/v10/oauth2/token HTTP/1.1')) {
            const length = /^Content-Length: (\d+)\r?$/im.exec(header);
            if (!length || /authorization:/i.test(header) ||
                !/content-type: application\/x-www-form-urlencoded/i.test(header))
                return response('400 Bad Request', {});
            if (input.length < end + 4 + Number(length[1])) return;
            const form = new URLSearchParams(input.subarray(end + 4).toString());
            if (form.get('client_id') !== '123456789012345678' || form.has('client_secret'))
                return response('400 Bad Request', {});
            if (form.get('grant_type') === 'refresh_token' &&
                form.get('refresh_token') === 'fixture_refresh') {
                return response('200 OK', {
                    token_type: 'Bearer', access_token: 'fixture_refreshed',
                    refresh_token: 'fixture_rotated'
                });
            }
            const verifier = form.get('code_verifier') || '';
            const challenge = crypto.createHash('sha256').update(verifier).digest('base64')
                .replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
            if (form.get('grant_type') !== 'authorization_code' ||
                form.get('redirect_uri') !== 'http://127.0.0.1:48731/oauth2/callback' ||
                !/^[a-zA-Z0-9_-]{43}$/.test(verifier) ||
                form.get('code') !== 'fixture_' + challenge)
                return response('400 Bad Request', {});
            return response('200 OK', {
                token_type: 'Bearer', access_token: 'fixture_browser',
                refresh_token: 'fixture_refresh'
            });
        }
        const access = auth && auth[1].trim();
        const memberships = header.startsWith(
            'GET /api/v10/users/@me/guilds?limit=200 HTTP/1.1');
        const guilds = [{id: '323456789012345678', name: 'Fixture Guild'}];
        if (access === 'fixture.accepted-cookie') {
            if (header.startsWith('GET /api/v10/users/@me HTTP/1.1'))
                return response('200 OK', {
                    id: '223456789012345678', username: 'FixtureSession'
                });
            if (memberships)
                return response('200 OK', guilds);
            return response('403 Forbidden', {});
        }
        if (!['fixture.pasted+token/=', 'fixture_browser', 'fixture_refreshed'].includes(access))
            return response('401 Unauthorized', {});
        if (header.startsWith('GET /api/v10/oauth2/@me HTTP/1.1')) {
            return response('200 OK', {
                application: {id: '123456789012345678'},
                user: {id: '223456789012345678', username: 'FixtureAccount'},
                scopes: access === 'fixture.pasted+token/=' ? ['identify'] : ['identify', 'guilds'],
                expires: new Date(Date.now() + (access === 'fixture_browser' ? 25000 : 3600000)).toISOString()
            });
        }
        if (memberships && access !== 'fixture.pasted+token/=')
            return response('200 OK', guilds);
        response('403 Forbidden', {});
    });
});
oauth.on('tlsClientError', () => {});
oauth.listen(0, '127.0.0.1', () => record('oauth', oauth));
