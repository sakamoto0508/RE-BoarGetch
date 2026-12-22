// M_UI_CRT_SignalEffect の Custom ノード（Retainer BoxのEffect Material）。出力: float4(rgb, opacity)。
// UBoarCRTScreenが演出中だけ有効にし、描画済みのUI（Texture）へ水平Glitch・RGB分離・ノイズ・明るさの揺らぎを掛けます。
// px指定の値はWidgetSize（Slate単位、1080p基準）でUVへ換算します。
// 通常時の横ノイズに合わせた小さな横ずれと、表示開始・警告の信号演出は、どちらもこのMaterialの値だけを変えて描きます。
// 入力: UV, Texture(TextureObject), WidgetSize(float2), RGBSplitIntensity, BaseSplitRatio, GlitchIntensity, GlitchAmount, GlitchLineHeight,
//       NoiseIntensity, FlickerIntensity, Seed
float2 size = max(WidgetSize, float2(1.0, 1.0));
float2 uv = UV;

// GlitchLineHeight（px）の帯ごとに乱数を引き、GlitchAmountの割合の帯だけを水平にずらす。
float bandIndex = floor(uv.y * size.y / max(GlitchLineHeight, 1.0));
float h1 = frac(sin(bandIndex * 12.9898 + Seed * 78.233) * 43758.5453);
float h2 = frac(sin(bandIndex * 39.346 + Seed * 11.135) * 24634.6345);
float active = step(1.0 - GlitchAmount, h1) * step(0.001, GlitchAmount);
uv.x += (h2 - 0.5) * 2.0 * GlitchIntensity * active / size.x;

// RGBのチャンネルを実際に別のUVから読む。乱れた帯ほど強くずらす。BaseSplitRatioが0なら乱れた帯の外は動かさない。
float split = RGBSplitIntensity * (BaseSplitRatio + active) / size.x;
float4 c = Texture2DSample(Texture, TextureSampler, uv);
float4 cr = Texture2DSample(Texture, TextureSampler, uv + float2(split, 0.0));
float4 cb = Texture2DSample(Texture, TextureSampler, uv - float2(split, 0.0));
float inside = step(0.0, uv.x) * step(uv.x, 1.0);

// Retainerの描画結果は乗算済みAlphaなので、チャンネルごとに戻してから合成する（戻さないと半透明部分が暗くなる）。
float3 rgb = float3(cr.r / max(cr.a, 0.004), c.g / max(c.a, 0.004), cb.b / max(cb.a, 0.004));
float a = max(c.a, max(cr.a, cb.a)) * inside;

float2 cell = floor(UV * size / 2.0);
float n = frac(sin(dot(cell + Seed, float2(12.9898, 78.233))) * 43758.5453);
rgb += (n - 0.5) * NoiseIntensity * 0.3;
rgb *= 1.0 + (frac(Seed * 0.618) - 0.5) * FlickerIntensity;
return float4(saturate(rgb), a);
