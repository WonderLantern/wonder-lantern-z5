/* Z5 LUT converter core (browser, no upload): .cube / .3dl / HaldCLUT PNG / .WL3(L) -> the card format the module
 * reads (research/lut/lut_looks.py, lut_thumbs.py):
 *   'WL3L' header (22 B) + 17^3 x RGB u16 (red fastest)            = 29,500 B
 *   'Z5NM' + zh name (16 x UTF-16LE) + en name (16 B ASCII)         -> 29,552 B
 *   'Z5TH' + u32 length + PNG (72 x 36, 8-bit palette, <= 4096 B)    (menu thumbnail, B98)
 * The table resampling matches lut_library.hald_to_table byte for byte (same float order, round half to even);
 * thumbnails and previews use the module's integer trilinear (lut_model.lut_rgb). camera_verified: false.
 */
(function (root) {
  'use strict';
  const N = 17, NODES = N * N * N, TABLE_BYTES = 22 + NODES * 6, NAMED_BYTES = TABLE_BYTES + 52;
  const THUMB_W = 72, THUMB_H = 36, THUMB_MAX = 4096, PALETTE = 64;

  function rint(x) {                      // numpy rint: round half to even
    const f = Math.floor(x), d = x - f;
    if (d > 0.5) return f + 1;
    if (d < 0.5) return f;
    return f % 2 === 0 ? f : f + 1;
  }
  const clamp16 = v => (v < 0 ? 0 : v > 65535 ? 65535 : v);

  function header() {
    const b = new Uint8Array(22), v = new DataView(b.buffer);
    b.set([0x57, 0x4C, 0x33, 0x4C]);     // 'WL3L'
    v.setUint16(4, 1, true); v.setUint16(6, N, true);
    v.setUint16(14, 65535, true); v.setUint16(16, 65535, true); v.setUint16(18, 65535, true);
    return b;
  }

  /* Resample an n^3 cube to 17^3 nodes (trilinear). fetch(b, g, r, ch) -> value in 0..unit; pos(k) -> grid
   * coordinate of node k. Float order as lut_library.hald_to_table: w = (wb * wg) * wr, sum over db, dg, dr,
   * then v / unit * 65535. */
  function resample(n, fetch, unit, pos) {
    pos = pos || (k => k * (n - 1) / (N - 1));
    const I = [], F = [];
    for (let k = 0; k < N; k++) {
      let p = pos(k);
      p = p < 0 ? 0 : p > n - 1 ? n - 1 : p;
      const i = Math.min(Math.trunc(p), n - 2);
      I.push(i); F.push(p - i);
    }
    const t = new Uint16Array(NODES * 3);
    for (let b = 0; b < N; b++) for (let g = 0; g < N; g++) for (let r = 0; r < N; r++) {
      const o = ((b * N + g) * N + r) * 3;
      for (let ch = 0; ch < 3; ch++) {
        let acc = 0;
        for (let db = 0; db < 2; db++) for (let dg = 0; dg < 2; dg++) for (let dr = 0; dr < 2; dr++) {
          const w = ((db ? F[b] : 1 - F[b]) * (dg ? F[g] : 1 - F[g])) * (dr ? F[r] : 1 - F[r]);
          acc += w * fetch(I[b] + db, I[g] + dg, I[r] + dr, ch);
        }
        t[o + ch] = clamp16(rint(acc / unit * 65535));
      }
    }
    return t;
  }

  /* ---------- parsers: each returns {table: Uint16Array(17^3*3), title, zh?, en?, note?} ---------- */

  function nums(line) { return line.trim().split(/\s+/).map(Number); }

  function parseCube(text) {
    let title = '', n3 = 0, n1 = 0, dmin = [0, 0, 0], dmax = [1, 1, 1], r1 = null, r3 = null;
    const data = [];
    for (let raw of text.split(/\r?\n/)) {
      const line = raw.replace(/#.*/, '').trim();
      if (!line) continue;
      const key = line.split(/\s+/)[0].toUpperCase();
      if (/^[-+.\d]/.test(line)) { data.push(nums(line)); continue; }
      const rest = line.slice(key.length).trim();
      if (key === 'TITLE') title = rest.replace(/^"|"$/g, '');
      else if (key === 'LUT_3D_SIZE') n3 = parseInt(rest, 10);
      else if (key === 'LUT_1D_SIZE') n1 = parseInt(rest, 10);
      else if (key === 'DOMAIN_MIN') dmin = nums(rest);
      else if (key === 'DOMAIN_MAX') dmax = nums(rest);
      else if (key === 'LUT_1D_INPUT_RANGE') r1 = nums(rest);
      else if (key === 'LUT_3D_INPUT_RANGE') r3 = nums(rest);
    }
    if (!n3 && !n1) throw new Error('不是 .cube 文件（没有 LUT_3D_SIZE / LUT_1D_SIZE）');
    if (data.length !== n1 + n3 * n3 * n3) throw new Error(`.cube 数据行数 ${data.length}，应为 ${n1 + n3 ** 3}`);
    for (const d of data) if (d.length < 3 || d.slice(0, 3).some(x => !isFinite(x))) throw new Error('.cube 数据行格式错误');
    if (data.some(d => d.slice(0, 3).some(x => x < -0.5 || x > 1.5)))
      throw new Error('.cube 输出值超出 0–1 很多，可能不是给照片用的 LUT');
    // optional 1D shaper (Resolve writes it before the 3D data), applied first
    const lo1 = r1 ? [r1[0], r1[0], r1[0]] : dmin, hi1 = r1 ? [r1[1], r1[1], r1[1]] : dmax;
    const lo3 = r3 ? [r3[0], r3[0], r3[0]] : (n1 ? [0, 0, 0] : dmin), hi3 = r3 ? [r3[1], r3[1], r3[1]] : (n1 ? [1, 1, 1] : dmax);
    const shaper = n1 ? data.slice(0, n1) : null;
    const lut1 = (x, ch) => {           // x in 0..1 (display) -> shaper output
      let p = (x - lo1[ch]) / (hi1[ch] - lo1[ch]) * (n1 - 1);
      p = p < 0 ? 0 : p > n1 - 1 ? n1 - 1 : p;
      const i = Math.min(Math.floor(p), n1 - 2), f = p - i;
      return shaper[i][ch] * (1 - f) + shaper[i + 1][ch] * f;
    };
    let table;
    if (!n3) {                          // 1D only: per channel curve at every node
      table = new Uint16Array(NODES * 3);
      for (let b = 0; b < N; b++) for (let g = 0; g < N; g++) for (let r = 0; r < N; r++) {
        const o = ((b * N + g) * N + r) * 3, x = [r / 16, g / 16, b / 16];
        for (let ch = 0; ch < 3; ch++) table[o + ch] = clamp16(rint(lut1(x[ch], ch) * 65535));
      }
    } else {
      const cube = data.slice(n1);      // red fastest: index r + n g + n^2 b
      const fetch = (b, g, r, ch) => cube[(b * n3 + g) * n3 + r][ch];
      if (!shaper && [0, 1, 2].every(c => lo3[c] === 0 && hi3[c] === 1)) {
        table = resample(n3, fetch, 1);
      } else {
        // general case: node -> (shaper) -> 3D grid position, sampled per node (separate axes)
        table = new Uint16Array(NODES * 3);
        for (let b = 0; b < N; b++) for (let g = 0; g < N; g++) for (let r = 0; r < N; r++) {
          let x = [r / 16, g / 16, b / 16];
          if (shaper) x = x.map(lut1);
          const p = x.map((v, c) => {
            let q = (v - lo3[c]) / (hi3[c] - lo3[c]) * (n3 - 1);
            return q < 0 ? 0 : q > n3 - 1 ? n3 - 1 : q;
          });
          const i = p.map(q => Math.min(Math.floor(q), n3 - 2)), f = p.map((q, c) => q - i[c]);
          const o = ((b * N + g) * N + r) * 3;
          for (let ch = 0; ch < 3; ch++) {
            let acc = 0;
            for (let db = 0; db < 2; db++) for (let dg = 0; dg < 2; dg++) for (let dr = 0; dr < 2; dr++)
              acc += ((db ? f[2] : 1 - f[2]) * (dg ? f[1] : 1 - f[1])) * (dr ? f[0] : 1 - f[0]) *
                fetch(i[2] + db, i[1] + dg, i[0] + dr, ch);
            table[o + ch] = clamp16(rint(acc * 65535));
          }
        }
      }
    }
    return { table, title };
  }

  function parse3dl(text) {
    const rows = [];
    let mesh = null;
    for (let raw of text.split(/\r?\n/)) {
      const line = raw.replace(/#.*/, '').trim();
      if (!line || !/^[-+\d]/.test(line)) continue;
      const v = nums(line);
      if (v.some(x => !isFinite(x))) continue;
      if (!mesh && v.length > 3) { mesh = v; continue; }
      if (v.length === 3) rows.push(v);
    }
    const n = mesh ? mesh.length : Math.round(Math.cbrt(rows.length));
    if (n < 2 || rows.length !== n * n * n) throw new Error(`.3dl 数据 ${rows.length} 行，与网格 ${n} 不符`);
    const mx = Math.max(...rows.map(r => Math.max(r[0], r[1], r[2])));
    const unit = mx <= 1023 ? 1023 : mx <= 4095 ? 4095 : 65535;
    // .3dl: blue fastest (index b + n g + n^2 r)
    const table = resample(n, (b, g, r, ch) => rows[(r * n + g) * n + b][ch], unit);
    return { table, title: '', note: `.3dl 输出按 ${unit === 1023 ? 10 : unit === 4095 ? 12 : 16} 位解释` };
  }

  function parseHald(rgba, w, h) {
    // HaldCLUT level L: (L^3) x (L^3) image, cube size L^2, red fastest in raster order
    let L = Math.round(Math.cbrt(w));
    if (w !== h || L * L * L !== w) throw new Error(`图片 ${w}×${h} 不是 HaldCLUT（应为正方形，边长 = 级数³，如 512×512）`);
    const n = L * L;
    const table = resample(n, (b, g, r, ch) => rgba[((b * n + g) * n + r) * 4 + ch], 255);
    return { table, title: '' };
  }

  function parseWl3(buf) {
    const d = new Uint8Array(buf), v = new DataView(buf);
    if (d.length < TABLE_BYTES || String.fromCharCode(...d.slice(0, 4)) !== 'WL3L' ||
      v.getUint16(4, true) !== 1 || v.getUint16(6, true) !== N) throw new Error('不是 17³ 的 WL3L/WL3 文件');
    const table = new Uint16Array(NODES * 3);
    for (let i = 0; i < NODES * 3; i++) table[i] = v.getUint16(22 + 2 * i, true);
    let zh, en;
    if (d.length >= NAMED_BYTES && String.fromCharCode(...d.slice(TABLE_BYTES, TABLE_BYTES + 4)) === 'Z5NM') {
      zh = new TextDecoder('utf-16le').decode(d.slice(TABLE_BYTES + 4, TABLE_BYTES + 36)).replace(/\0+$/, '');
      en = new TextDecoder('ascii').decode(d.slice(TABLE_BYTES + 36, TABLE_BYTES + 52)).replace(/\0+$/, '');
    }
    return { table, title: '', zh, en };
  }

  /* ---------- names ---------- */
  let gbSet = null;
  function gb2312L1() {                // characters the firmware font can draw: GB2312 level 1 (lead 0xB0-0xD7)
    if (gbSet) return gbSet;
    gbSet = new Set();
    const dec = new TextDecoder('gb18030');
    for (let a = 0xB0; a <= 0xD7; a++) for (let b = 0xA1; b <= 0xFE; b++) {
      const s = dec.decode(new Uint8Array([a, b]));
      const c = s.charCodeAt(0);
      if (s.length === 1 && s !== '�' && !(c >= 0xE000 && c <= 0xF8FF)) gbSet.add(s);
    }
    return gbSet;
  }
  function checkZh(s) {                // -> list of characters the camera cannot show, or error text
    if (s.length > 16) return '中文名最多 16 个字';
    const bad = [...s].filter(ch => !(ch >= ' ' && ch <= '~') && !gb2312L1().has(ch));
    return bad.length ? `相机字库没有：${[...new Set(bad)].join(' ')}` : '';
  }
  function checkEn(s) {
    if (s.length > 16) return '英文名最多 16 个字符';
    return /^[ -~]*$/.test(s) ? '' : '英文名只能用英文字母、数字和符号';
  }
  function nameBlock(zh, en) {
    const b = new Uint8Array(52);
    b.set([0x5A, 0x35, 0x4E, 0x4D]);   // 'Z5NM'
    for (let i = 0; i < zh.length; i++) { const c = zh.charCodeAt(i); b[4 + 2 * i] = c & 255; b[5 + 2 * i] = c >> 8; }
    for (let i = 0; i < en.length; i++) b[36 + i] = en.charCodeAt(i);
    return b;
  }

  /* ---------- the module's integer trilinear (lut_model.lut_rgb) ---------- */
  function lutRgb(t, rgb, out) {       // rgb / out: RGBA byte arrays
    for (let p = 0; p < rgb.length; p += 4) {
      const s = [];
      for (let c = 0; c < 3; c++) {
        const q = (rgb[p + c] * 4112) >> 8, i = Math.min(q >> 8, N - 2);
        s.push(i, q - (i << 8));
      }
      const [ri, rf, gi, gf, bi, bf] = s;
      const lerp = (a, b, f) => (a * (256 - f) + b * f + 128) >> 8;
      for (let ch = 0; ch < 3; ch++) {
        const c = (db, dg, dr) => t[(((bi + db) * N + gi + dg) * N + ri + dr) * 3 + ch];
        const y0 = lerp(lerp(c(0, 0, 0), c(0, 0, 1), rf), lerp(c(0, 1, 0), c(0, 1, 1), rf), gf);
        const y1 = lerp(lerp(c(1, 0, 0), c(1, 0, 1), rf), lerp(c(1, 1, 0), c(1, 1, 1), rf), gf);
        out[p + ch] = Math.min((lerp(y0, y1, bf) + 128) >> 8, 255);
      }
      out[p + 3] = 255;
    }
    return out;
  }

  /* ---------- PNG (8-bit palette) ---------- */
  const CRC = (() => {
    const t = new Uint32Array(256);
    for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
    return t;
  })();
  function crc32(bytes, crc = 0) {
    crc = ~crc >>> 0;
    for (let i = 0; i < bytes.length; i++) crc = CRC[(crc ^ bytes[i]) & 255] ^ (crc >>> 8);
    return ~crc >>> 0;
  }
  function medianCut(px, k) {          // px: array of [r,g,b] -> palette, index per pixel
    const idx = px.map((_, i) => i);
    const boxes = [idx];
    while (boxes.length < k) {
      let best = -1, bestRange = 0, bestCh = 0;
      boxes.forEach((b, bi) => {
        if (b.length < 2) return;
        for (let c = 0; c < 3; c++) {
          let lo = 255, hi = 0;
          for (const i of b) { lo = Math.min(lo, px[i][c]); hi = Math.max(hi, px[i][c]); }
          if (hi - lo > bestRange) { bestRange = hi - lo; best = bi; bestCh = c; }
        }
      });
      if (best < 0) break;
      const b = boxes[best].sort((x, y) => px[x][bestCh] - px[y][bestCh]);
      const m = b.length >> 1;
      boxes.splice(best, 1, b.slice(0, m), b.slice(m));
    }
    const pal = [], map = new Uint8Array(px.length);
    boxes.forEach((b, bi) => {
      const s = [0, 0, 0];
      for (const i of b) { s[0] += px[i][0]; s[1] += px[i][1]; s[2] += px[i][2]; map[i] = bi; }
      pal.push(s.map(v => Math.round(v / b.length)));
    });
    return { pal, map };
  }
  async function zlib(raw) {
    const cs = new CompressionStream('deflate');           // 'deflate' = zlib wrapper (RFC 1950)
    const out = new Response(new Blob([raw]).stream().pipeThrough(cs));
    return new Uint8Array(await out.arrayBuffer());
  }
  function chunk(type, data) {
    const b = new Uint8Array(12 + data.length), v = new DataView(b.buffer);
    v.setUint32(0, data.length);
    for (let i = 0; i < 4; i++) b[4 + i] = type.charCodeAt(i);
    b.set(data, 8);
    v.setUint32(8 + data.length, crc32(b.subarray(4, 8 + data.length)));
    return b;
  }
  async function palettePng(rgba, w, h) {
    const px = [];
    for (let p = 0; p < w * h * 4; p += 4) px.push([rgba[p], rgba[p + 1], rgba[p + 2]]);
    const { pal, map } = medianCut(px, PALETTE);
    const ihdr = new Uint8Array(13), v = new DataView(ihdr.buffer);
    v.setUint32(0, w); v.setUint32(4, h); ihdr[8] = 8; ihdr[9] = 3;   // 8-bit, palette, no interlace
    const raw = new Uint8Array(h * (w + 1));
    for (let y = 0; y < h; y++) { raw[y * (w + 1)] = 0; raw.set(map.subarray(y * w, y * w + w), y * (w + 1) + 1); }
    const parts = [new Uint8Array([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]), chunk('IHDR', ihdr),
      chunk('PLTE', new Uint8Array(pal.flat())), chunk('IDAT', await zlib(raw)), chunk('IEND', new Uint8Array(0))];
    const png = concat(parts);
    if (png.length > THUMB_MAX) throw new Error('缩略图超过 4096 字节');
    return png;
  }
  function concat(parts) {
    const out = new Uint8Array(parts.reduce((s, p) => s + p.length, 0));
    let o = 0;
    for (const p of parts) { out.set(p, o); o += p.length; }
    return out;
  }

  /* ---------- the card file ---------- */
  async function buildFile(table, zh, en, thumbBase) {   // thumbBase: 72x36 RGBA of the sample picture
    const le = new Uint8Array(NODES * 6);
    for (let i = 0; i < NODES * 3; i++) { le[2 * i] = table[i] & 255; le[2 * i + 1] = table[i] >> 8; }
    const parts = [header(), le, nameBlock(zh, en)];
    if (thumbBase) {
      const png = await palettePng(lutRgb(table, thumbBase, new Uint8ClampedArray(thumbBase.length)), THUMB_W, THUMB_H);
      const h = new Uint8Array(8);
      h.set([0x5A, 0x35, 0x54, 0x48]);  // 'Z5TH'
      new DataView(h.buffer).setUint32(4, png.length, true);
      parts.push(h, png);
    }
    return concat(parts);
  }

  /* ---------- store-only zip ---------- */
  function zip(files) {                // [{name, data}] -> Uint8Array
    const enc = new TextEncoder(), local = [], central = [];
    let off = 0;
    for (const f of files) {
      const name = enc.encode(f.name), crc = crc32(f.data);
      const h = new Uint8Array(30 + name.length), v = new DataView(h.buffer);
      v.setUint32(0, 0x04034b50, true); v.setUint16(4, 20, true); v.setUint16(6, 0x0800, true);
      v.setUint32(14, crc, true); v.setUint32(18, f.data.length, true); v.setUint32(22, f.data.length, true);
      v.setUint16(26, name.length, true); h.set(name, 30);
      const c = new Uint8Array(46 + name.length), w = new DataView(c.buffer);
      w.setUint32(0, 0x02014b50, true); w.setUint16(4, 20, true); w.setUint16(6, 20, true); w.setUint16(8, 0x0800, true);
      w.setUint32(16, crc, true); w.setUint32(20, f.data.length, true); w.setUint32(24, f.data.length, true);
      w.setUint16(28, name.length, true); w.setUint32(42, off, true); c.set(name, 46);
      local.push(h, f.data); central.push(c);
      off += h.length + f.data.length;
    }
    const cd = concat(central), e = new Uint8Array(22), v = new DataView(e.buffer);
    v.setUint32(0, 0x06054b50, true); v.setUint16(8, files.length, true); v.setUint16(10, files.length, true);
    v.setUint32(12, cd.length, true); v.setUint32(16, off, true);
    return concat([...local, cd, e]);
  }

  root.Z5LUT = { N, TABLE_BYTES, NAMED_BYTES, THUMB_W, THUMB_H, parseCube, parse3dl, parseHald, parseWl3,
    checkZh, checkEn, lutRgb, buildFile, zip, resample, rint };
})(typeof window !== 'undefined' ? window : globalThis);
