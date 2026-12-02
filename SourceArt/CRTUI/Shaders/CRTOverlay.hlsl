// M_UI_CRT_Overlay の Custom ノード（setup_crt_ui.py が貼り付けます）。出力: float4(rgb, opacity)。
// Panelの上に重ねる常時の走査線・微細ノイズ・ゆっくりしたロール。Maskの形（Panel TextureのAlpha）の中だけに描きます。
// 走査線は画面の物理ピクセルに揃えた整数周期で描き、DPI・解像度が変わってもにじみやモアレを出しません。
// 入力: UV, Mask(TextureObject), Time, ViewSize(float2), ScanlineIntensity, ScanlinePeriod, ScanlineSpeed,
//       NoiseIntensity, NoiseScale, NoiseSpeed, RollIntensity, RollSpeed, FlickerIntensity, Signal, EffectOpacity, NoiseColor(float3)
float2 px = Parameters.SvPosition.xy;
float res = max(ViewSize.y / 1080.0, 0.5);
float sig = saturate(Signal);

// 走査線（暗い行）。周期は1080p基準の値を解像度で拡縮し、整数pxへ丸める。
float period = max(2.0, round(ScanlinePeriod * res));
float lineWidth = max(1.0, round(period * 0.4));
float scroll = floor(Time * ScanlineSpeed * res);
float row = fmod(floor(px.y) + scroll, period);
float scan = row < lineWidth ? 1.0 : 0.0;

// 微細ノイズ。毎フレームではなくNoiseSpeedの間隔で模様を切り替え、砂嵐に見えないようにする。
float cellSize = max(1.0, round(NoiseScale * res));
float2 cell = floor(px / cellSize);
float frame = floor(Time * NoiseSpeed);
float n = frac(sin(dot(cell + frame * float2(7.13, 3.71), float2(12.9898, 78.233))) * 43758.5453);

// 垂直方向にゆっくり流れる明るい帯（ブラウン管の受信映像の揺らぎ）。
float v = px.y / max(ViewSize.y, 1.0);
float roll = frac(v - Time * RollSpeed);
float band = smoothstep(0.0, 0.05, roll) * (1.0 - smoothstep(0.05, 0.12, roll));
float flicker = (frac(sin(frame * 91.7) * 43758.5453) - 0.5) * FlickerIntensity;

float dark = scan * ScanlineIntensity * (1.0 + sig * 1.2);
float light = (n - 0.5) * 2.0 * NoiseIntensity * (1.0 + sig * 2.5) + band * RollIntensity + flicker * (1.0 + sig);
float d = light - dark;
float mask = Texture2DSample(Mask, MaskSampler, UV).a * EffectOpacity;
float3 rgb = d > 0.0 ? NoiseColor : float3(0.0, 0.0, 0.0);
return float4(rgb, saturate(abs(d)) * mask);
