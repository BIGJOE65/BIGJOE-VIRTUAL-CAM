'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { APP_URL, isAppUrl, isAllowedExternalUrl } = require('../desktop/urls.cjs');

test('only the exact BIGJOE HTTPS origin is an app URL', () => {
  assert.equal(isAppUrl(APP_URL), true);
  assert.equal(isAppUrl(APP_URL + 'studio'), true);
  for (const invalid of [
    'http://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/',
    'https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai.evil.example/',
    'https://evil.example/',
    'file:///C:/Windows/system.ini',
    'javascript:alert(1)',
    'https://user:pass@bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/'
  ]) assert.equal(isAppUrl(invalid), false, invalid);
});

test('external navigation is restricted to named messaging and OBS domains', () => {
  assert.equal(isAllowedExternalUrl('https://obsproject.com/download'), true);
  assert.equal(isAllowedExternalUrl('https://web.whatsapp.com/'), true);
  assert.equal(isAllowedExternalUrl('https://web.telegram.org/'), true);
  assert.equal(isAllowedExternalUrl('https://github.com/'), false);
  assert.equal(isAllowedExternalUrl('https://obsproject.com.evil.example/'), false);
  assert.equal(isAllowedExternalUrl('http://obsproject.com/download'), false);
});
