// Writes the station's four tunes into ../Resources/audio/bgm:  node games/exit_zero/tools/make_music.mjs
// Everything is made here from sines and noise. The same script gives the same files.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const OUT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', 'Resources', 'audio', 'bgm'), RATE = 22050;
const NOTE = Object.fromEntries('C C# D D# E F F# G G# A A# B'.split(' ').map((n, i) => [n, i]));
const freq = n => 440 * 2 ** ((NOTE[n.slice(0, -1)] - 9 + 12 * (n.at(-1) - 4)) / 12);
const VOICES = {
  keys: { decay: 0.55, parts: [[1, 1], [2, 0.35], [3, 0.12]] }, bell: { decay: 0.8, parts: [[1, 1], [3.01, 0.25], [5.4, 0.08]] },
  bass: { decay: 0.4, parts: [[1, 1], [2, 0.45], [3, 0.15]] }, flute: { decay: 1.3, soft: 700, parts: [[1, 1], [2, 0.12], [3, 0.05]] }, mallet: { decay: 0.16, parts: [[1, 1], [4, 0.3]] },
};
// bars: [chord notes, bass note, tune as beat:note ...]; style: what plays under it
function tune(name, bpm, beats, bars, { lead, chords, bass, hats = [], swing = 0 }) {
  const beat = 60 / bpm, mix = new Float64Array(Math.round(bars.length * beats * beat * RATE));
  let seed = 1; const noise = () => (seed = (seed * 48271) % 2147483647) / 1073741823.5 - 1;
  const at = (bar, b) => (bar * beats + b + (b % 1 === 0.5 ? swing : 0)) * beat;
  const play = (t, note, loud, voice) => {
    const { decay, parts, soft = 80 } = VOICES[voice], f = freq(note), s = Math.round(t * RATE);
    for (let i = 0; i < decay * 5 * RATE; i++) mix[(s + i) % mix.length] += loud * Math.exp(-i / RATE / decay) * Math.min(1, i / soft) * parts.reduce((a, [k, v]) => a + v * Math.sin(2 * Math.PI * f * k * i / RATE), 0);
  };
  bars.forEach(([chord, root, line], n) => {
    for (const b of bass.on) play(at(n, b), root, 0.2, 'bass');
    for (const b of chords.on) for (const c of chord.split(' ')) play(at(n, b), c, chords.loud, chords.voice);
    for (const b of hats) { const s = Math.round(at(n, b) * RATE); let last = 0; for (let i = 0; i < 900; i++) { const v = noise(); mix[(s + i) % mix.length] += 0.035 * (v - last) * Math.exp(-i / 200); last = v; } }
    for (const part of line.split(' ').filter(Boolean)) { const [b, note] = part.split(':'); play(at(n, Number(b)), note, 0.15, lead); }
  });
  const top = mix.reduce((a, v) => Math.max(a, Math.abs(v)), 0), out = Buffer.alloc(44 + mix.length * 2);
  out.write('RIFF', 0); out.writeUInt32LE(36 + mix.length * 2, 4); out.write('WAVEfmt ', 8); out.writeUInt32LE(16, 16); out.writeUInt16LE(1, 20); out.writeUInt16LE(1, 22);
  out.writeUInt32LE(RATE, 24); out.writeUInt32LE(RATE * 2, 28); out.writeUInt16LE(2, 32); out.writeUInt16LE(16, 34); out.write('data', 36); out.writeUInt32LE(mix.length * 2, 40);
  mix.forEach((v, i) => out.writeInt16LE(Math.round(v / top * 19000), 44 + i * 2));
  fs.mkdirSync(OUT, { recursive: true }); fs.writeFileSync(path.join(OUT, name + '.wav'), out);
}
tune('Concourse', 108, 4, [
  ['A3 C4 E4', 'F2', '0:A4 1.5:C5 3:E5'], ['B3 D4 F4', 'G2', '0:D5 2:B4 3.5:G4'], ['G3 B3 D4', 'E2', '0:B4 1.5:D5 3:G5'], ['G3 C4 E4', 'A2', '0:E5 2:C5'],
  ['F3 A3 C4', 'D2', '0:A4 1:C5 2:F5 3.5:E5'], ['F3 B3 D4', 'G2', '0:D5 1.5:E5 3:D5'], ['G3 B3 E4', 'C3', '0:C5 1.5:G4 3:E5'], ['G3 A#3 E4', 'C3', '0:D5 2:C5'],
  ['A3 C4 E4', 'F2', '0.5:A4 1:C5 2.5:F5'], ['B3 D4 F4', 'G2', '0:G5 1.5:F5 3:D5'], ['G#3 B3 D4', 'E2', '0:E5 1:G#4 2:B4 3.5:D5'], ['G3 C4 E4', 'A2', '0:C5 2.5:A4 3:B4'],
  ['F3 A3 C4', 'D2', '0:C5 1.5:D5 3:F5'], ['F3 B3 D4', 'G2', '0:B4 1:D5 2:G5'], ['G3 B3 E4', 'C3', '0:E5'], ['F3 B3 D4', 'G2', '2:G4 3:B4'],
], { lead: 'bell', chords: { on: [0.5, 1.5, 3], loud: 0.045, voice: 'keys' }, bass: { on: [0, 1.5, 2] }, hats: [0.5, 1, 1.5, 2.5, 3, 3.5], swing: 0.08 });
tune('Mall', 128, 4, [
  ['G3 B3 D4', 'G2', '0:D5 0.5:D5 1.5:B4 2.5:G4 3:A4'], ['G3 B3 E4', 'E2', '0:B4 1:G5 2:E5'], ['G3 C4 E4', 'C3', '0:E5 0.5:E5 1.5:C5 2.5:A4 3:B4'], ['F#3 A3 D4', 'D2', '0:A4 1:F#5 2:D5'],
  ['G3 B3 D4', 'G2', '0:D5 0.5:D5 1.5:G5 3:A5'], ['G#3 B3 E4', 'E2', '0:B5 1.5:G#5 3:E5'], ['G3 C4 E4', 'A2', '0:C5 1:E5 2:A5 3:G5'], ['F#3 A3 C4', 'D2', '0:F#5 1.5:E5 3:D5'],
  ['G3 C4 E4', 'C3', '0:G5 1:E5 2:C5 3:E5'], ['F#3 B3 D4', 'B2', '0:F#5 1:D5 2:B4'], ['G3 C4 E4', 'A2', '0:E5 1:C5 2:A4 3:C5'], ['G3 B3 D4', 'G2', '0:D5 1:B4 2:G4'],
  ['G3 C4 E4', 'C3', '0:E5 0.5:F#5 1:G5 2.5:E5'], ['A3 D4 F#4', 'D3', '0:A5 1.5:F#5 3:D5'], ['G3 B3 D4', 'G2', '0:G5'], ['F#3 A3 D4', 'D2', '1:D5 2:E5 3:F#5'],
], { lead: 'mallet', chords: { on: [1, 3], loud: 0.05, voice: 'mallet' }, bass: { on: [0, 2, 2.5] }, hats: [0.5, 1.5, 2.5, 3.5] });
tune('Passages', 80, 4, [
  ['G3 C4 E4', 'A2', '1:E5 3:G5'], ['F#3 A3 C4', 'D2', '0:F#5 2.5:D5'], ['F#3 B3 D4', 'G2', '1:B4 3:D5'], ['G3 B3 E4', 'C3', '0:E5'],
  ['G3 C4 E4', 'A2', '1:A5 2:G5 3:E5'], ['G3 B3 D4', 'E2', '0:B4 3:D5'], ['E3 A3 C4', 'F2', '0:C5 2:A4'], ['E3 G#3 D4', 'E2', '1:B4 2:D5 3:G#4'],
  ['G3 C4 E4', 'A2', '0:A4'], ['F#3 A3 C4', 'D2', '2:C5 3:D5'],
], { lead: 'bell', chords: { on: [0, 2.5], loud: 0.05, voice: 'keys' }, bass: { on: [0, 2.5] }, hats: [1, 3], swing: 0.12 });
tune('ExitZero', 76, 3, [
  ['A3 C#4 F#4', 'D2', '0:F#5 2:A5'], ['A3 C#4 E4', 'A2', '0:E5 2:C#5'], ['F#3 B3 D4', 'B2', '0:D5 1:E5 2:F#5'], ['F#3 A3 D4', 'F#2', '0:A4'],
  ['G3 B3 D4', 'G2', '0:B4 2:D5'], ['F#3 A3 D4', 'D2', '0:A4 2:F#5'], ['G3 B3 E4', 'E2', '0:G5 1:F#5 2:E5'], ['G3 C#4 E4', 'A2', '0:E5'],
  ['A3 C#4 F#4', 'D2', '0:F#5 2:A5'], ['A3 C#4 E4', 'A2', '0:B5 2:A5'], ['F#3 B3 D4', 'B2', '0:F#5 1:E5 2:D5'], ['F#3 A3 D4', 'F#2', '0:A4 2:D5'],
  ['G3 B3 D4', 'G2', '0:B4 1:D5 2:G5'], ['G3 C#4 E4', 'A2', '0:F#5 2:E5'], ['F#3 A3 D4', 'D2', '0:D5'], ['F#3 A3 D4', 'D2', ''],
], { lead: 'flute', chords: { on: [1, 2], loud: 0.05, voice: 'keys' }, bass: { on: [0] } });
