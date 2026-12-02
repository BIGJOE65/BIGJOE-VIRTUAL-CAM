'use strict';

const { isAppUrl } = require('./urls.cjs');

function describeRequestedMedia(mediaTypes) {
  if (!Array.isArray(mediaTypes) || mediaTypes.length === 0) return null;
  const devices = mediaTypes.map(type => {
    if (type === 'video') return 'camera';
    if (type === 'audio') return 'microphone';
    return null;
  });
  if (devices.some(device => device === null)) return null;
  return [...new Set(devices)].join(' and ');
}

// Return a consent prompt description only for a recognized media request from
// the exact, trusted studio origin. In particular, audio-only must not imply video.
function describeAuthorizedMediaRequest(requestingUrl, permission, mediaTypes) {
  if (permission !== 'media' || !isAppUrl(requestingUrl)) return null;
  return describeRequestedMedia(mediaTypes);
}

module.exports = { describeRequestedMedia, describeAuthorizedMediaRequest };
