'use strict';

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

module.exports = { describeRequestedMedia };
