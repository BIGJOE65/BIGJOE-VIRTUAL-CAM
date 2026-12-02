'use strict';

const { randomBytes } = require('node:crypto');
const { mkdir, readFile, rename, unlink, writeFile } = require('node:fs/promises');
const path = require('node:path');

const TOKEN_FILE = 'receiver-token.dpapi';
const TOKEN_PATTERN = /^[0-9a-f]{64}$/;

async function loadOrCreateReceiverToken({ directory, safeStorage }) {
  if (!safeStorage || !safeStorage.isEncryptionAvailable()) {
    throw new Error('Windows secure storage is unavailable; refusing to store a receiver token in plaintext.');
  }
  await mkdir(directory, { recursive: true, mode: 0o700 });
  const tokenPath = path.join(directory, TOKEN_FILE);
  let encrypted;
  try {
    encrypted = await readFile(tokenPath);
  } catch (error) {
    if (error.code !== 'ENOENT') throw error;
  }

  if (encrypted) {
    const token = safeStorage.decryptString(encrypted);
    if (!TOKEN_PATTERN.test(token)) throw new Error('Saved receiver token is invalid; refusing to replace it silently.');
    return token;
  }

  const token = randomBytes(32).toString('hex');
  const temporaryPath = `${tokenPath}.${process.pid}.tmp`;
  const protectedToken = safeStorage.encryptString(token);
  try {
    await writeFile(temporaryPath, protectedToken, { flag: 'wx', mode: 0o600 });
    await rename(temporaryPath, tokenPath);
  } finally {
    await unlink(temporaryPath).catch(error => {
      if (error.code !== 'ENOENT') throw error;
    });
  }
  return token;
}

module.exports = { loadOrCreateReceiverToken };
