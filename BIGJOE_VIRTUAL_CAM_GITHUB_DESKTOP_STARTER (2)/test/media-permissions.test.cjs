'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const {
  describeRequestedMedia,
  describeAuthorizedMediaRequest
} = require('../desktop/media-permissions.cjs');
const { APP_URL } = require('../desktop/urls.cjs');

test('media consent names only the requested device types', () => {
  assert.equal(describeRequestedMedia(['video']), 'camera');
  assert.equal(describeRequestedMedia(['audio']), 'microphone');
  assert.equal(describeRequestedMedia(['video', 'audio']), 'camera and microphone');
});

test('unknown or empty media requests are not eligible for consent', () => {
  assert.equal(describeRequestedMedia([]), null);
  assert.equal(describeRequestedMedia(['video', 'screen']), null);
  assert.equal(describeRequestedMedia(undefined), null);
});

test('authorization is restricted to the exact studio origin and media permission', () => {
  assert.equal(describeAuthorizedMediaRequest(APP_URL, 'media', ['video']), 'camera');
  assert.equal(describeAuthorizedMediaRequest(APP_URL, 'media', ['audio']), 'microphone');
  assert.equal(describeAuthorizedMediaRequest(APP_URL, 'geolocation', ['audio']), null);
  assert.equal(describeAuthorizedMediaRequest('https://evil.example/', 'media', ['audio']), null);
  assert.equal(describeAuthorizedMediaRequest('http://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai/', 'media', ['video']), null);
  assert.equal(describeAuthorizedMediaRequest(APP_URL, 'media', ['audio', 'screen']), null);
});

test('voice-only consent requests microphone without implicitly requesting camera', () => {
  const devices = describeAuthorizedMediaRequest(APP_URL, 'media', ['audio']);
  assert.equal(devices, 'microphone');
  assert.equal(devices.includes('camera'), false);
});
