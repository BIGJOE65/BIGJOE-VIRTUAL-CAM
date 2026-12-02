'use strict';

const { createServer } = require('node:http');
const { timingSafeEqual } = require('node:crypto');
const { APP_ORIGIN } = require('./urls.cjs');

const DEFAULT_HOST = '127.0.0.1';
const DEFAULT_PORT = 47981;
const MAX_FRAME_BYTES = 512 * 1024;
const MAX_FRAME_AGE_MS = 350;
const MIN_FRAME_INTERVAL_MS = 50;

class HttpError extends Error {
  constructor(status, message) {
    super(message);
    this.status = status;
  }
}

function isValidJpeg(buffer) {
  if (buffer.length < 4 || buffer[0] !== 0xff || buffer[1] !== 0xd8 ||
      buffer[buffer.length - 2] !== 0xff || buffer[buffer.length - 1] !== 0xd9) return false;

  let offset = 2;
  let validDimensions = false;
  while (offset < buffer.length - 2) {
    if (buffer[offset] !== 0xff) return false;
    while (buffer[offset] === 0xff) offset += 1;
    if (offset >= buffer.length) return false;

    const marker = buffer[offset++];
    if (marker === 0xd8 || marker === 0x01 || (marker >= 0xd0 && marker <= 0xd7)) continue;
    if (offset + 2 > buffer.length) return false;

    const segmentLength = buffer.readUInt16BE(offset);
    if (segmentLength < 2 || offset + segmentLength > buffer.length) return false;
    if (marker === 0xda) {
      return validDimensions && segmentLength >= 6 &&
        offset + segmentLength < buffer.length - 2;
    }
    const isStartOfFrame = [0xc0, 0xc1, 0xc2, 0xc3, 0xc5, 0xc6, 0xc7, 0xc9, 0xca, 0xcb, 0xcd, 0xce, 0xcf]
      .includes(marker);
    if (isStartOfFrame) {
      if (segmentLength < 8 || offset + 8 > buffer.length) return false;
      const components = buffer[offset + 7];
      if (components === 0 || segmentLength < 8 + components * 3) return false;
      const height = buffer.readUInt16BE(offset + 3);
      const width = buffer.readUInt16BE(offset + 5);
      if (width !== 640 || height !== 360) return false;
      validDimensions = true;
    }
    offset += segmentLength;
  }
  return false;
}

function createReceiverService({
  token,
  host = DEFAULT_HOST,
  port = DEFAULT_PORT,
  maxFrameBytes = MAX_FRAME_BYTES,
  maxFrameAgeMs = MAX_FRAME_AGE_MS,
  now = Date.now,
  onError = error => console.error('BIGJOE receiver error:', error)
}) {
  if (typeof token !== 'string' || !/^[0-9a-f]{64}$/.test(token)) {
    throw new TypeError('Receiver token must be 64 lowercase hexadecimal characters.');
  }
  if (host !== DEFAULT_HOST) throw new TypeError('Receiver must bind only to 127.0.0.1.');
  if (!Number.isInteger(port) || port < 0 || port > 65535) throw new TypeError('Invalid receiver port.');

  const expectedToken = Buffer.from(token, 'hex');
  const origin = APP_ORIGIN;
  let server = null;
  let active = false;
  let latestFrame = null;
  let lastFrameReceivedAt = null;

  function isAuthorized(request) {
    const match = /^Bearer ([0-9a-f]{64})$/.exec(request.headers.authorization || '');
    if (!match) return false;
    return timingSafeEqual(expectedToken, Buffer.from(match[1], 'hex'));
  }

  function send(response, status, body, headers = {}) {
    response.writeHead(status, {
      'Cache-Control': 'no-store',
      'X-Content-Type-Options': 'nosniff',
      ...headers
    });
    response.end(body);
  }

  function addCors(request, response) {
    const requestOrigin = request.headers.origin;
    response.setHeader('Vary', 'Origin');
    if (requestOrigin !== undefined && requestOrigin !== origin) {
      throw new HttpError(403, 'Origin not allowed.');
    }
    if (requestOrigin === origin) {
      response.setHeader('Access-Control-Allow-Origin', origin);
      response.setHeader('Access-Control-Allow-Methods', 'GET, POST, OPTIONS');
      response.setHeader('Access-Control-Allow-Headers', 'Authorization, Content-Type');
      response.setHeader('Access-Control-Allow-Private-Network', 'true');
      response.setHeader('Access-Control-Max-Age', '600');
    }
  }

  function getStatus() {
    const frameAge = latestFrame ? now() - latestFrame.receivedAt : Infinity;
    const connected = active && frameAge >= 0 && frameAge <= maxFrameAgeMs;
    return {
      active,
      connected,
      lastFrameAt: connected ? latestFrame.receivedAt : null
    };
  }

  async function readFrameBody(request) {
    const contentLength = request.headers['content-length'];
    if (contentLength !== undefined &&
        (!/^\d+$/.test(contentLength) || Number(contentLength) > maxFrameBytes)) {
      request.resume();
      throw new HttpError(413, 'Frame exceeds the permitted size.');
    }
    const chunks = [];
    let total = 0;
    let oversized = false;
    await new Promise((resolve, reject) => {
      request.on('data', chunk => {
        total += chunk.length;
        if (total > maxFrameBytes) {
          oversized = true;
          chunks.length = 0;
        } else if (!oversized) {
          chunks.push(chunk);
        }
      });
      request.once('end', resolve);
      request.once('aborted', () => reject(new HttpError(400, 'Incomplete frame upload.')));
      request.once('error', reject);
    });
    if (oversized) throw new HttpError(413, 'Frame exceeds the permitted size.');
    return Buffer.concat(chunks, total);
  }

  async function handle(request, response) {
    try {
      addCors(request, response);
      const address = server && server.address();
      const boundPort = address && typeof address === 'object' ? address.port : port;
      if (request.headers.host !== `${DEFAULT_HOST}:${boundPort}`) {
        throw new HttpError(421, 'Use the receiver loopback address.');
      }

      if (request.method === 'OPTIONS' && request.url === '/frame') {
        if (request.headers.origin !== origin) throw new HttpError(403, 'Origin not allowed.');
        return send(response, 204);
      }

      if (request.method === 'GET' && request.url === '/health') {
        return send(response, 200, JSON.stringify(getStatus()), { 'Content-Type': 'application/json' });
      }

      if (request.url === '/frame' && request.method === 'GET') {
        if (!isAuthorized(request)) throw new HttpError(401, 'Unauthorized.');
        const status = getStatus();
        if (!status.connected) return send(response, 204);
        return send(response, 200, latestFrame.jpeg, {
          'Content-Type': 'image/jpeg',
          'Content-Length': latestFrame.jpeg.length
        });
      }

      if (request.url === '/frame' && request.method === 'POST') {
        if (!isAuthorized(request)) throw new HttpError(401, 'Unauthorized.');
        if (!active) throw new HttpError(409, 'Camera output is stopped.');
        const contentType = (request.headers['content-type'] || '').split(';', 1)[0].trim().toLowerCase();
        if (contentType !== 'image/jpeg') throw new HttpError(415, 'Expected image/jpeg.');
        const jpeg = await readFrameBody(request);
        if (!isValidJpeg(jpeg)) throw new HttpError(422, 'Expected a valid 640x360 JPEG frame.');
        const receivedAt = now();
        if (lastFrameReceivedAt !== null && receivedAt - lastFrameReceivedAt < MIN_FRAME_INTERVAL_MS) {
          throw new HttpError(429, 'Frame rate exceeds the permitted limit.');
        }
        latestFrame = { jpeg, receivedAt };
        lastFrameReceivedAt = receivedAt;
        return send(response, 204);
      }

      throw new HttpError(404, 'Not found.');
    } catch (error) {
      if (error instanceof HttpError) {
        return send(response, error.status, error.message);
      }
      onError(error);
      if (response.headersSent) response.destroy();
      else send(response, 500, 'Receiver error.');
    }
  }

  async function start() {
    if (server && server.listening) return;
    const nextServer = createServer((request, response) => { void handle(request, response); });
    nextServer.headersTimeout = 10_000;
    nextServer.requestTimeout = 5_000;
    nextServer.keepAliveTimeout = 1_000;
    nextServer.maxHeadersCount = 32;
    server = nextServer;
    await new Promise((resolve, reject) => {
      const onListening = () => {
        nextServer.removeListener('error', onListenError);
        resolve();
      };
      const onListenError = error => {
        nextServer.removeListener('listening', onListening);
        server = null;
        reject(error);
      };
      nextServer.once('listening', onListening);
      nextServer.once('error', onListenError);
      nextServer.on('error', onError);
      nextServer.listen({ host, port, exclusive: true });
    });
  }

  async function close() {
    active = false;
    latestFrame = null;
    lastFrameReceivedAt = null;
    if (!server || !server.listening) {
      server = null;
      return;
    }
    const closingServer = server;
    await new Promise((resolve, reject) => {
      closingServer.close(error => error ? reject(error) : resolve());
    });
    if (server === closingServer) server = null;
  }

  return {
    start,
    close,
    isListening() {
      return Boolean(server && server.listening);
    },
    serverAddress() {
      return server && server.address();
    },
    setActive(value) {
      active = Boolean(value);
      if (!active) {
        latestFrame = null;
        lastFrameReceivedAt = null;
      }
    },
    getStatus
  };
}

module.exports = { createReceiverService, isValidJpeg };
