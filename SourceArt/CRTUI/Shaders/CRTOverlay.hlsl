// M_UI_CRT_Overlay の Custom ノード（apply_crt_polish.py が貼り付けます）。出力: float4(rgb, opacity)。
// Panelの上に重ねる常時の走査線・微細ノイズ・走査帯・横ノイズ。Maskの形（Panel TextureのAlpha）の中だけに描きます。
// 走査線は画面の物理ピクセルに揃えた整数周期で描き、DPI・解像度が変わってもにじみやモアレを出しません。
// 入力: UV, Mask(TextureObject), Time, ViewSize(float2),
//       ScanlineIntensity, ScanlinePeriod, ScanlineWidth, ScanlineGlow, ScanlineSpeed,
//       NoiseIntensity, NoiseScale, NoiseSpeed,
//       RollIntensity, RollDarkness, RollWidth, RollSpeed, FlickerIntensity,
//       LineNoiseIntensity, LineNoiseInterval, LineNoiseDuration, LineNoiseLength, LineNoiseThickness, LineNoiseCount, LineNoiseScale,
//       Signal, EffectOpacity, NoiseColor(float3), LineNoiseColor(float3), LineNoiseDarkColor(float3), RetainAnchor(float3)

// 整数の乱数。C++（BoarCRTScreen.cppのPcg3d）と同じ式で、横ノイズの時刻を両方で一致させる。
struct FCRTRandom
{
	float3 Get(uint a, uint b, uint c)
	{
		uint3 v = uint3(a, b, c) * 1664525u + 1013904223u;
		v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
		v ^= v >> 16u;
		v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
		return float3(v >> 8u) / 16777216.0;
	}
};
FCRTRandom rng;

// RetainAnchor：Retainer Boxへ描いている間だけUBoarCRTScreenが渡す、画面上の位置（xy, 物理px）と解像度の倍率（z）。
// Render Targetの中ではViewSizeと座標の原点が変わるため、これが無いと演出のたびに走査線の太さと位置が変わってしまう。
bool retained = RetainAnchor.z > 0.0;
float2 px = floor(Parameters.SvPosition.xy) + (retained ? RetainAnchor.xy : float2(0.0, 0.0));
float res = retained ? RetainAnchor.z : max(ViewSize.y / 1080.0, 0.5);
float sig = saturate(Signal);

// 走査線（暗い行と、わずかに明るい行）。周期は1080p基準の値を解像度で拡縮し、整数pxへ丸める。
// 暗いPanelの上では暗い線だけだと見えないため、線の間をScanlineGlowでわずかに光らせて画面全体を暗くせずに見せる。
float period = max(2.0, round(ScanlinePeriod * res));
float lineWidth = clamp(round(period * ScanlineWidth), 1.0, period - 1.0);
float scroll = floor(Time * ScanlineSpeed * res);
float row = fmod(px.y + scroll, period);
float scan = row < lineWidth ? 1.0 : 0.0;

// 微細ノイズ。毎フレームではなくNoiseSpeedの間隔で模様を切り替え、砂嵐に見えないようにする。
float cellSize = max(1.0, round(NoiseScale * res));
float2 cell = floor(px / cellSize);
float frame = floor(Time * NoiseSpeed);
float n = frac(sin(dot(cell + frame * float2(7.13, 3.71), float2(12.9898, 78.233))) * 43758.5453);

// 走査帯：Panelの上から下へ流れる、明るい部分と暗い部分が続く幅の広い帯。画面の外から外まで動かし、ループの継ぎ目を見せない。
float bandHalf = max(RollWidth, 0.02);
float bandCenter = frac(Time * RollSpeed) * (1.0 + 2.0 * bandHalf) - bandHalf;
float b = (UV.y - bandCenter) / bandHalf;
float bandLight = 1.0 - smoothstep(0.0, 0.6, abs(b - 0.4));
float bandDark = 1.0 - smoothstep(0.0, 0.6, abs(b + 0.4));
// 部品ごとの倍率（LineNoiseScale）は走査帯にも掛け、HUD・警告・解放演出では帯も目立たせない。
float rollAmount = RollIntensity * min(LineNoiseScale, 1.0);
float flicker = (frac(sin(frame * 91.7) * 43758.5453) - 0.5) * FlickerIntensity;

float dark = scan * ScanlineIntensity * (1.0 + sig * 1.2) + bandDark * rollAmount * RollDarkness;
float light = (n - 0.5) * 2.0 * NoiseIntensity * (1.0 + sig * 1.4) + (1.0 - scan) * ScanlineGlow * (1.0 + sig * 1.5)
	+ bandLight * rollAmount + flicker * (1.0 + sig);
float d = light - dark;
float3 rgb = d > 0.0 ? NoiseColor : float3(0.0, 0.0, 0.0);
float a = saturate(abs(d));

// 横ノイズ：平均LineNoiseInterval秒ごとに1回、最大LineNoiseDuration秒だけ出る。信号演出（Signal）の間は常に出す。
float interval = max(LineNoiseInterval, LineNoiseDuration + 0.05);
float eventIndex = floor(Time / interval);
float3 eventRandom = rng.Get(uint(eventIndex), 17u, 3u);
float duration = LineNoiseDuration * lerp(0.6, 1.0, eventRandom.y);
float t = Time - eventIndex * interval - eventRandom.x * 0.5 * (interval - LineNoiseDuration);
float event = (t >= 0.0 && t < duration) ? saturate(t / 0.03) * saturate((duration - t) / 0.06) : 0.0;
float sigLines = saturate((sig - 0.15) / 0.25);
float lineAmount = max(event * LineNoiseScale, sigLines);
if (lineAmount > 0.0)
{
	// Panelの物理px数。線の太さと位置をpxに揃え、拡大縮小しても細い線を保つ。
	float2 panel = 1.0 / max(abs(float2(ddx(UV.x), ddy(UV.y))), 0.00001);
	float y = floor(UV.y * panel.y);
	// 通常時は低いPanelほど本数を減らし、小さいHUDを線で埋めない。
	float count = lerp(1.0 + (LineNoiseCount - 1.0) * saturate(panel.y / res / 500.0), LineNoiseCount * 1.8, sigLines);
	uint pattern = uint(floor(Time * 12.0));
	for (uint i = 0u; i < 18u; ++i)
	{
		if (float(i) >= count)
			break;
		float3 r1 = rng.Get(pattern, i, 101u);
		float3 r2 = rng.Get(pattern, i, 211u);
		float top = floor(r1.x * panel.y);
		float thickness = max(1.0, round(lerp(1.0, LineNoiseThickness, r1.y) * res));
		float len = max(LineNoiseLength * lerp(0.15, 1.0, r1.z), 0.02);
		float left = r2.x * (1.0 + len) - len;
		float across = (UV.x - left) / len;
		if (y < top || y >= top + thickness || across < 0.0 || across > 1.0)
			continue;
		// 線の中も途切れさせ、罫線ではなく受信の乱れに見せる。両端は細く消す。
		float broken = lerp(0.35, 1.0, step(0.3, rng.Get(uint(across * 24.0), i + pattern * 16u, 307u).x));
		float ends = saturate(across * 8.0) * saturate((1.0 - across) * 8.0);
		float3 color = r2.y < 0.45 ? LineNoiseColor : (r2.y < 0.75 ? float3(1.0, 1.0, 1.0) : LineNoiseDarkColor);
		float la = saturate(LineNoiseIntensity * lerp(0.5, 1.0, r2.z) * broken * ends * lineAmount);
		float outA = la + a * (1.0 - la);
		rgb = (color * la + rgb * a * (1.0 - la)) / max(outA, 0.0001);
		a = outA;
	}
}

float mask = Texture2DSample(Mask, MaskSampler, UV).a * EffectOpacity;
return float4(rgb, saturate(a * mask));
