// Tutorial（A操作ガイド・BのCRT通信・CのMenu強調）の枠・装飾の絵をPNGで書き出します。白＋透明度の絵で、色はUMGで付けます。
//   node SourceArt/Tutorial/Scripts/make_tutorial_textures.js
// 出力: SourceArt/Tutorial/Textures/T_Tutorial_*.png（ue_setup_tutorial.pyが /Game/REBoarGetch/UI/Tutorial/Textures へImport）
// 外部ライブラリを使わず、距離関数を4x4で標本化してアンチエイリアスします。
//
// 枠（Frame*）は9-sliceで伸ばすため、角の32px（Margin 0.25）に形と強い発光を入れ、辺の中央は弱い発光にします。
// 左上と右下の角を斜めに切り落とし、左上を一番強く、右下を次に強く光らせます（四辺を均一に光らせない）。
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');

const OUT = path.join(__dirname, '..', 'Textures');

function chunk(type, data) {
	const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
	const td = Buffer.concat([Buffer.from(type, 'ascii'), data]);
	const crc = Buffer.alloc(4); crc.writeUInt32BE(zlib.crc32(td) >>> 0);
	return Buffer.concat([len, td, crc]);
}

/** alpha(x, y) は画素の中心ではなく任意の点で0〜1を返す。白の絵として書き出す。 */
function write(name, W, H, alpha, supersample = 4) {
	const raw = Buffer.alloc((W * 4 + 1) * H);
	const S = supersample;
	for (let y = 0; y < H; ++y) {
		raw[y * (W * 4 + 1)] = 0;
		for (let x = 0; x < W; ++x) {
			let sum = 0;
			for (let sy = 0; sy < S; ++sy)
				for (let sx = 0; sx < S; ++sx)
					sum += Math.min(1, Math.max(0, alpha(x + (sx + 0.5) / S, y + (sy + 0.5) / S)));
			const o = y * (W * 4 + 1) + 1 + x * 4;
			raw[o] = raw[o + 1] = raw[o + 2] = 255;
			raw[o + 3] = Math.round(255 * sum / (S * S));
		}
	}
	const ihdr = Buffer.alloc(13);
	ihdr.writeUInt32BE(W, 0); ihdr.writeUInt32BE(H, 4);
	ihdr[8] = 8; ihdr[9] = 6;
	const png = Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
		chunk('IDAT', zlib.deflateSync(raw, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
	fs.mkdirSync(OUT, { recursive: true });
	fs.writeFileSync(path.join(OUT, name + '.png'), png);
	console.log(name, W + 'x' + H);
}

/** 左上・右下を切り落とした矩形（凸多角形）の符号付き距離。内側が負。 */
function chamfer(W, H, inset, cut) {
	const g = inset;
	const pts = [[g + cut, g], [W - g, g], [W - g, H - g - cut], [W - g - cut, H - g], [g, H - g], [g, g + cut]];
	const edges = pts.map((p, i) => {
		const q = pts[(i + 1) % pts.length];
		const dx = q[0] - p[0], dy = q[1] - p[1], len = Math.hypot(dx, dy);
		// 時計回りの頂点列なので、外向きの法線は (dy, -dx)。
		return { p, nx: dy / len, ny: -dx / len };
	});
	return (x, y) => {
		let d = -Infinity;
		for (const e of edges) d = Math.max(d, (x - e.p[0]) * e.nx + (y - e.p[1]) * e.ny);
		return d;
	};
}

const smooth = (a, b, x) => { const t = Math.min(1, Math.max(0, (x - a) / (b - a))); return t * t * (3 - 2 * t); };

// ---- 枠（128x128、Margin 0.25 = 32px）。形は10px内側に置き、外側を発光の余白にする。 ----
const F = 128, INSET = 10, CUT = 14, LINE = 2;
const frame = chamfer(F, F, INSET, CUT);

// 塗り：背景（濃紺は表示側で着色）。
write('T_Tutorial_FrameFill', F, F, (x, y) => frame(x, y) <= 0 ? 1 : 0);

// 輪郭：細い線＋部分的な発光（左上の角が最も強く、右下が次、辺の中央は弱い）。
write('T_Tutorial_FrameLine', F, F, (x, y) => {
	const d = frame(x, y);
	const line = d <= 0 && d >= -LINE ? 1 : 0;
	const tl = Math.exp(-Math.hypot(x - (INSET + CUT * 0.5), y - (INSET + CUT * 0.5)) / 16);
	const br = Math.exp(-Math.hypot(x - (F - INSET - CUT * 0.5), y - (F - INSET - CUT * 0.5)) / 16);
	const weight = 0.22 + 0.78 * Math.max(tl, 0.65 * br);
	const glow = d > 0 ? weight * 0.85 * Math.exp(-d / 3.5) : d < -LINE ? weight * 0.3 * Math.exp((d + LINE) / 2.5) : 0;
	return Math.max(line, glow);
});

// アンバーのアクセント：切り落とした角に沿う太い線と、そこから辺へ短く伸びる線（左上と右下）。
write('T_Tutorial_FrameAccent', F, F, (x, y) => {
	const d = frame(x, y);
	if (d > 0.5 || d < -3.5) return 0;
	const reach = 2 * INSET + CUT + 12;
	return x + y <= reach || (F - x) + (F - y) <= reach ? 1 : 0;
});

// ---- 入力チップ（48x48、Margin 1/3 = 16px）。角の切り落としを小さくした同じ形。 ----
const C = 48, CHIP_CUT = 6;
const chip = chamfer(C, C, 1, CHIP_CUT);
write('T_Tutorial_ChipFill', C, C, (x, y) => chip(x, y) <= 0 ? 1 : 0);
write('T_Tutorial_ChipLine', C, C, (x, y) => { const d = chip(x, y); return d <= 0 && d >= -2 ? 1 : 0; });

// ---- Cの強調枠の角（64x64、Margin 0.375 = 24px）：四隅のL字。 ----
const K = 64, ARM = 16, THICK = 4;
write('T_Tutorial_FocusCorners', K, K, (x, y) => {
	const cx = Math.min(x, K - x), cy = Math.min(y, K - y);
	return (cx <= THICK && cy <= ARM) || (cy <= THICK && cx <= ARM) ? 1 : 0;
});

// ---- 輪郭を流れる光（96x16）：中心が明るく両端へ消える横長の光。 ----
write('T_Tutorial_Glint', 96, 16, (x, y) => {
	const u = (x - 48) / 48, v = (y - 8) / 8;
	return Math.exp(-u * u * 3) * Math.exp(-v * v * 6);
});

// ---- 出現・終了の細いライン（128x12）：中央の芯と淡い光、両端は消える。 ----
write('T_Tutorial_ScanLine', 128, 12, (x, y) => {
	const v = Math.abs(y - 6);
	const core = v <= 1 ? 1 : 0;
	const glow = 0.55 * Math.exp(-v / 2);
	return Math.max(core, glow) * smooth(0, 24, Math.min(x, 128 - x));
});

// ---- 通信の印（48x48）：中心の点と左右の電波の弧。 ----
write('T_Tutorial_Signal', 48, 48, (x, y) => {
	const dx = x - 24, dy = y - 24, r = Math.hypot(dx, dy);
	if (r <= 4.5) return 1;
	const side = Math.abs(Math.atan2(dy, Math.abs(dx))) <= Math.PI * 0.28;
	if (!side) return 0;
	return Math.abs(r - 12) <= 1.6 || Math.abs(r - 19.5) <= 1.6 ? 1 : 0;
});

// ---- 見出しの斜線（64x12）：45度の斜線を8pxおき。 ----
write('T_Tutorial_Hatch', 64, 12, (x, y) => ((x + y) % 8) < 3 ? 1 : 0);

// ---- Cの三角形のマーカー（32x32、右向き）。 ----
write('T_Tutorial_Marker', 32, 32, (x, y) => {
	// 頂点 (28,16), (6,4), (6,28) の三角形。
	const inside = x >= 6 && Math.abs(y - 16) <= (28 - x) * 12 / 22;
	return inside ? 1 : 0;
});

// ---- 設定の行アイコン（48px）。音量の行（T_CRT_IconMusic など）と同じ大きさ・線の太さで並べる。
// 操作一覧：開いた冊子と本文の線。
write('T_Tutorial_IconManual', 48, 48, (x, y) => {
	const inPage = (x0, x1) => x >= x0 && x <= x1 && y >= 10 && y <= 38;
	const page = inPage(6, 22.5) || inPage(25.5, 42);
	const border = page && (x < 9 || x > 39 || y < 13 || y > 35 || (x > 19.5 && x < 28.5));
	const lines = page && !border && [18, 24, 30].some(l => Math.abs(y - l) < 1.3) && ((x > 11 && x < 19) || (x > 29 && x < 37));
	return border || lines ? 1 : 0;
});
// チュートリアル：吹き出しと「i」。
write('T_Tutorial_IconGuide', 48, 48, (x, y) => {
	const rx = 19, ry = 14, cx = 24, cy = 21;
	const d = Math.hypot((x - cx) / rx, (y - cy) / ry);
	const ring = d <= 1 && d >= 0.8;
	const tail = y > 31 && y < 42 && x > 12 && x < 22 && (x - 12) > (y - 31) * 0.9 && (x - 12) < (y - 31) * 0.9 + 4.5;
	const dot = Math.hypot(x - 24, y - 13.5) < 2.4;
	const stem = x > 22 && x < 26 && y > 18 && y < 29;
	return ring || tail || dot || stem ? 1 : 0;
});
