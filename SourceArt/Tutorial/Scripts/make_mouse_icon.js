// Tutorialの「クリックで閉じる」に使うマウスの絵（左ボタンを塗った白い絵、UMGで色を付けます）をPNGで書き出します。
//   node SourceArt/Tutorial/Scripts/make_mouse_icon.js
// 出力: SourceArt/Tutorial/Textures/T_Tutorial_MouseLeft.png（ue_setup_tutorial.pyが /Game/REBoarGetch/UI/Tutorial/Textures へImport）
// 外部ライブラリを使わず、角丸の距離関数を4x4で標本化してアンチエイリアスします。
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const W = 64, H = 92;
const CX = W / 2, CY = H / 2, HX = 29, HY = 43, R = 28;   // 本体の中心・半分の大きさ・角の半径
const LINE = 5;                                             // 輪郭の太さ
const SPLIT_Y = 40;                                         // 左右ボタンと本体の境目
const GAP = 3;                                              // 塗った左ボタンと輪郭・仕切りの間隔

function roundBox(x, y) {
	const qx = Math.abs(x - CX) - (HX - R), qy = Math.abs(y - CY) - (HY - R);
	const ox = Math.max(qx, 0), oy = Math.max(qy, 0);
	return Math.hypot(ox, oy) + Math.min(Math.max(qx, qy), 0) - R;
}

function inside(x, y) {
	const d = roundBox(x, y);
	if (d > 0) return false;
	if (d >= -LINE) return true;                                 // 輪郭
	if (y <= SPLIT_Y && Math.abs(x - CX) <= 1.5) return true;    // 左右ボタンの仕切り
	if (Math.abs(y - SPLIT_Y) <= 1.5) return true;               // ボタンと本体の境目
	// 左ボタン（輪郭・仕切りから少し離して塗る）。
	return x < CX - GAP && y < SPLIT_Y - GAP && d <= -(LINE + GAP);
}

const raw = Buffer.alloc((W * 4 + 1) * H);
const S = 4;
for (let y = 0; y < H; ++y) {
	raw[y * (W * 4 + 1)] = 0;
	for (let x = 0; x < W; ++x) {
		let hit = 0;
		for (let sy = 0; sy < S; ++sy)
			for (let sx = 0; sx < S; ++sx)
				if (inside(x + (sx + 0.5) / S, y + (sy + 0.5) / S)) ++hit;
		const o = y * (W * 4 + 1) + 1 + x * 4;
		raw[o] = raw[o + 1] = raw[o + 2] = 255;
		raw[o + 3] = Math.round(255 * hit / (S * S));
	}
}

function chunk(type, data) {
	const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
	const td = Buffer.concat([Buffer.from(type, 'ascii'), data]);
	const crc = Buffer.alloc(4); crc.writeUInt32BE(zlib.crc32(td) >>> 0);
	return Buffer.concat([len, td, crc]);
}
const ihdr = Buffer.alloc(13);
ihdr.writeUInt32BE(W, 0); ihdr.writeUInt32BE(H, 4);
ihdr[8] = 8; ihdr[9] = 6; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
	chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);

const out = path.join(__dirname, '..', 'Textures', 'T_Tutorial_MouseLeft.png');
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, png);
console.log(out);
