'use strict';

const test = require('node:test');
const assert = require('node:assert/strict');
const { describeRequestedMedia } = require('../desktop/media-permissions.cjs');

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
