// Does a folder or file name point at a cloud-synced place? A browser hides the real path, so this reads what it can
// see: the names of the folder and the file, or a path the desktop app gives.
const HINT = /one ?drive|dropbox|google ?drive|googledrive|my ?drive|icloud|\bbox sync\b|sync\.com|mega(sync)?\b|\bpcloud\b|other computers|^[gG]:[\\/]|[\\/][gG]:[\\/]/i;
export const CLOUD_TEXT = 'Cloud-synced folder. Save to a local drive.';
export const cloudHint = (...parts: (string | null | undefined)[]) => parts.some(p => !!p && HINT.test(p));
