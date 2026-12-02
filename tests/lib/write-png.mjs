// An RGB picture ({ w, h, px: RGB bytes }, as readPng gives it) written as a PNG, and a crop of one: the checks keep
// their native-scale crops on a host without ImageMagick.
import { writeFileSync } from 'node:fs';
import { deflateSync, crc32 } from 'node:zlib';

function chunk(kind, data) {
  const head = Buffer.alloc(8);
  head.writeUInt32BE(data.length, 0);
  head.write(kind, 4, 'latin1');
  const crc = Buffer.alloc(4);
  crc.writeUInt32BE(crc32(Buffer.concat([head.subarray(4), data])) >>> 0, 0);
  return Buffer.concat([head, data, crc]);
}

/** write img ({ w, h, px }) to file as an 8-bit RGB PNG */
export function writePng(file, img) {
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(img.w, 0), ihdr.writeUInt32BE(img.h, 4);
  ihdr[8] = 8, ihdr[9] = 2; // 8 bits, RGB
  const raw = Buffer.alloc((img.w * 3 + 1) * img.h);
  for (let y = 0; y < img.h; y++) {
    raw[y * (img.w * 3 + 1)] = 0; // no filter
    Buffer.from(img.px.buffer, img.px.byteOffset + y * img.w * 3, img.w * 3).copy(raw, y * (img.w * 3 + 1) + 1);
  }
  const sig = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
  writeFileSync(file, Buffer.concat([sig, chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
}

/** the w x h rectangle of img at (x, y), clamped to the picture (an error when nothing of it is inside) */
export function cropImage(img, x, y, w, h) {
  const x0 = Math.max(0, Math.round(x)), y0 = Math.max(0, Math.round(y));
  const x1 = Math.min(img.w, Math.round(x + w)), y1 = Math.min(img.h, Math.round(y + h));
  if (x1 <= x0 || y1 <= y0) throw new Error(`crop ${w}x${h}+${x}+${y} is outside the ${img.w}x${img.h} picture`);
  const out = { w: x1 - x0, h: y1 - y0, px: new Uint8Array((x1 - x0) * (y1 - y0) * 3) };
  for (let r = 0; r < out.h; r++) out.px.set(img.px.subarray(((y0 + r) * img.w + x0) * 3, ((y0 + r) * img.w + x1) * 3), r * out.w * 3);
  return out;
}

/** a copy of img with a one-pixel ring of radius r and colour [r, g, b] round each point (probe points marked) */
export function ringsImage(img, rings) {
  const out = { w: img.w, h: img.h, px: Uint8Array.from(img.px) };
  for (const { x, y, r, rgb } of rings)
    for (let a = 0; a < 64; a++) {
      const px = Math.round(x + r * Math.cos((a / 64) * 2 * Math.PI)), py = Math.round(y + r * Math.sin((a / 64) * 2 * Math.PI));
      if (px >= 0 && py >= 0 && px < img.w && py < img.h) out.px.set(rgb, (py * img.w + px) * 3);
    }
  return out;
}
