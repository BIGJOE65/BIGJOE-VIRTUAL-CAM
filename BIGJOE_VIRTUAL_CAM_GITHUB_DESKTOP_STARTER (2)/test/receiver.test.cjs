'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { createReceiverService, isValidJpeg } = require('../desktop/receiver.cjs');

const token = 'a'.repeat(64);
const origin = 'https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai';
const jpeg = Buffer.from(
  'ffd8ffc00011080168028003011100021100031100ffda000c03010002110311003f0000ffd9',
  'hex'
);

async function withReceiver(options, callback) {
  const service = createReceiverService({ token, port: 0, ...options });
  await service.start();
  const address = service.serverAddress();
  try {
    await callback(`http://127.0.0.1:${address.port}`, service);
  } finally {
    await service.close();
  }
}

test('accepts only a well-formed 640x360 JPEG', () => {
  assert.equal(isValidJpeg(jpeg), true);
  assert.equal(isValidJpeg(Buffer.from([0xff, 0xd8, 0xff, 0xd9])), false);
  assert.equal(isValidJpeg(Buffer.from('ffd8ffc00011080168028103011100021100031100ffda000c03010002110311003f0000ffd9', 'hex')), false);
});

test('rejects unauthorized and cross-origin frame requests', async () => {
  await withReceiver({}, async baseUrl => {
    const unauthorized = await fetch(`${baseUrl}/frame`, { method: 'POST', body: jpeg });
    assert.equal(unauthorized.status, 401);

    const crossOrigin = await fetch(`${baseUrl}/health`, {
      headers: { Origin: 'https://attacker.example' }
    });
    assert.equal(crossOrigin.status, 403);
  });
});

test('requires explicit activation, authenticates frames, and serves fresh output', async () => {
  let time = 10_000;
  await withReceiver({ now: () => time }, async (baseUrl, service) => {
    const headers = {
      Authorization: `Bearer ${token}`,
      'Content-Type': 'image/jpeg',
      Origin: origin
    };
    const stopped = await fetch(`${baseUrl}/frame`, { method: 'POST', headers, body: jpeg });
    assert.equal(stopped.status, 409);

    const preflight = await fetch(`${baseUrl}/frame`, {
      method: 'OPTIONS',
      headers: {
        Origin: origin,
        'Access-Control-Request-Method': 'POST',
        'Access-Control-Request-Headers': 'authorization,content-type'
      }
    });
    assert.equal(preflight.status, 204);
    assert.equal(preflight.headers.get('access-control-allow-origin'), origin);
    assert.equal(preflight.headers.get('access-control-allow-private-network'), 'true');

    service.setActive(true);
    const posted = await fetch(`${baseUrl}/frame`, { method: 'POST', headers, body: jpeg });
    assert.equal(posted.status, 204);
    assert.equal(service.getStatus().connected, true);

    const throttled = await fetch(`${baseUrl}/frame`, { method: 'POST', headers, body: jpeg });
    assert.equal(throttled.status, 429);
    time += 50;
    const nextFrame = await fetch(`${baseUrl}/frame`, { method: 'POST', headers, body: jpeg });
    assert.equal(nextFrame.status, 204);

    const frame = await fetch(`${baseUrl}/frame`, {
      headers: { Authorization: `Bearer ${token}` }
    });
    assert.equal(frame.status, 200);
    assert.equal(frame.headers.get('content-type'), 'image/jpeg');
    assert.deepEqual(Buffer.from(await frame.arrayBuffer()), jpeg);

    time += 351;
    assert.equal(service.getStatus().connected, false);
    const stale = await fetch(`${baseUrl}/frame`, {
      headers: { Authorization: `Bearer ${token}` }
    });
    assert.equal(stale.status, 204);

    service.setActive(false);
    assert.equal(service.getStatus().active, false);
  });
});

test('rejects invalid media, non-JPEG data, and oversized payloads', async () => {
  await withReceiver({ maxFrameBytes: 64 }, async (baseUrl, service) => {
    service.setActive(true);
    const authorization = `Bearer ${token}`;
    const wrongType = await fetch(`${baseUrl}/frame`, {
      method: 'POST',
      headers: { Authorization: authorization, 'Content-Type': 'text/plain' },
      body: jpeg
    });
    assert.equal(wrongType.status, 415);

    const invalidJpeg = await fetch(`${baseUrl}/frame`, {
      method: 'POST',
      headers: { Authorization: authorization, 'Content-Type': 'image/jpeg' },
      body: Buffer.from([0xff, 0xd8, 0xff, 0xd9])
    });
    assert.equal(invalidJpeg.status, 422);

    const oversized = await fetch(`${baseUrl}/frame`, {
      method: 'POST',
      headers: { Authorization: authorization, 'Content-Type': 'image/jpeg' },
      body: Buffer.alloc(65, 0)
    });
    assert.equal(oversized.status, 413);
    assert.equal(service.getStatus().connected, false);
  });
});

test('receiver can be restarted without enabling output', async () => {
  const service = createReceiverService({ token, port: 0 });
  await service.start();
  await service.close();
  await service.start();
  try {
    const address = service.serverAddress();
    const response = await fetch(`http://127.0.0.1:${address.port}/health`);
    assert.deepEqual(await response.json(), {
      active: false,
      connected: false,
      lastFrameAt: null
    });
  } finally {
    await service.close();
  }
});
