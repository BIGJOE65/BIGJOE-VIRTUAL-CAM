'use strict';

const APP_ORIGIN = 'https://bigjoe-virtual-cam-studio-9u2r7j.v2.appdeploy.ai';
const APP_URL = APP_ORIGIN + '/';
const EXTERNAL_HOSTS = new Set([
  'web.whatsapp.com',
  'web.telegram.org',
  'telegram.org',
  'www.telegram.org',
  'meet.google.com'
]);

function parseHttps(value) {
  try {
    const url = new URL(value);
    if (url.protocol !== 'https:' || url.username || url.password) return null;
    return url;
  } catch {
    return null;
  }
}

function isAppUrl(value) {
  const url = parseHttps(value);
  return Boolean(url && url.origin === APP_ORIGIN);
}

function isAllowedExternalUrl(value) {
  const url = parseHttps(value);
  const isZoomHost = Boolean(url && (url.hostname === 'zoom.us' || url.hostname.endsWith('.zoom.us')));
  return Boolean(url && (EXTERNAL_HOSTS.has(url.hostname) || isZoomHost) && url.port === '');
}

module.exports = { APP_ORIGIN, APP_URL, isAppUrl, isAllowedExternalUrl };
