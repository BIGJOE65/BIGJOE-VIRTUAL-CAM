'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { mkdtemp, readFile, rm, writeFile } = require('node:fs/promises');
const os = require('node:os');
const path = require('node:path');
const { loadOrCreateReceiverToken } = require('../desktop/receiver-token.cjs');

const safeStorage = {
  isEncryptionAvailable: () => true,
  encryptString: value => Buffer.from(`protected:${value}`),
  decryptString: value => {
    const encrypted = value.toString();
    if (!encrypted.startsWith('protected:')) throw new Error('Invalid protected value.');
    return encrypted.slice('protected:'.length);
  }
};

test('generates, protects, and reuses a receiver token', async t => {
  const directory = await mkdtemp(path.join(os.tmpdir(), 'bigjoe-receiver-token-'));
  t.after(() => rm(directory, { recursive: true, force: true }));

  const token = await loadOrCreateReceiverToken({ directory, safeStorage });
  assert.match(token, /^[0-9a-f]{64}$/);
  assert.equal(await loadOrCreateReceiverToken({ directory, safeStorage }), token);
  assert.notEqual((await readFile(path.join(directory, 'receiver-token.dpapi'))).toString(), token);
});

test('does not silently replace a corrupted saved token', async t => {
  const directory = await mkdtemp(path.join(os.tmpdir(), 'bigjoe-receiver-corrupt-'));
  t.after(() => rm(directory, { recursive: true, force: true }));
  await writeFile(path.join(directory, 'receiver-token.dpapi'), 'not-encrypted');

  await assert.rejects(loadOrCreateReceiverToken({ directory, safeStorage }), /Invalid protected value/);
});

test('refuses plaintext fallback when secure storage is unavailable', async () => {
  await assert.rejects(
    loadOrCreateReceiverToken({ directory: os.tmpdir(), safeStorage: {
      isEncryptionAvailable: () => false
    } }),
    /refusing to store a receiver token in plaintext/
  );
});
