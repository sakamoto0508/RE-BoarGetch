// M_UI_GadgetPreview の Custom ノード（UI、Opaque相当）。出力: float3（Emissive）。
// コマを左上から横へ並べた1枚の画像（Sheet）を、時間に合わせて1コマずつ映します。
// 紹介画像は「1コマだけの映像」として渡され、縦横比（FrameAspect）を保って中央に収まります。
// 入力: UV, Time, Sheet(TextureObject), Columns, Rows, FrameCount, FramesPerSecond, FrameAspect, StartTime,
//       DisplayAspect（表示欄の横÷縦）, Brightness, StillScale（紹介画像の大きさ）, BackColor(float3),
//       NoSignal（1で砂嵐だけ）, NoiseRows（砂嵐の粒の縦の数）, NoiseFps, NoiseLevel（明るさ）, PlateHalfHeight（文字の後ろの帯）, NoiseColor(float3)
if (NoSignal > 0.5)
{
    // まぶしくちらつかないよう、更新は控えめな回数にし、画面全体の明るさは変えない。
    float tick = floor(fmod(Time, 60.0) * NoiseFps);
    float2 grain = floor(UV * float2(NoiseRows * DisplayAspect, NoiseRows));
    float3 h = frac(float3(grain.xyx + tick * float3(17.0, 59.0, 17.0)) * 0.1031);
    h += dot(h, h.yzx + 33.33);
    float noise = frac((h.x + h.y) * h.z);
    // ゆっくり下りる帯で、受信できていない画面らしさを足す。
    float roll = frac(UV.y - fmod(Time, 60.0) * 0.1);
    float band = smoothstep(0.0, 0.08, roll) * (1.0 - smoothstep(0.08, 0.24, roll));
    float plate = 1.0 - smoothstep(PlateHalfHeight, PlateHalfHeight + 0.015, abs(UV.y - 0.5));
    float level = noise * noise * NoiseLevel * (1.0 + 0.6 * band);
    return BackColor.rgb + NoiseColor.rgb * level * (1.0 - 0.9 * plate);
}
float fit = FrameAspect / max(DisplayAspect, 0.01);
float still = FrameCount < 1.5 ? 1.0 / max(StillScale, 0.01) : 1.0;
float2 p = (UV - 0.5) * float2(max(1.0 / max(fit, 0.01), 1.0), max(fit, 1.0)) * still + 0.5;
float inside = all(p >= 0.0) && all(p <= 1.0) ? 1.0 : 0.0;

float frame = floor(fmod(max(Time - StartTime, 0.0) * FramesPerSecond, max(FrameCount, 1.0)));
float2 grid = float2(max(Columns, 1.0), max(Rows, 1.0));
float2 cell = float2(fmod(frame, grid.x), floor(frame / grid.x));

// 隣のコマが端ににじまないよう、コマの内側の半画素分で止める。
float2 size;
Sheet.GetDimensions(size.x, size.y);
float2 halfTexel = 0.5 * grid / max(size, 1.0);
float2 uv = (cell + clamp(p, halfTexel, 1.0 - halfTexel)) / grid;
float4 tex = Texture2DSampleLevel(Sheet, SheetSampler, uv, 0);
return lerp(BackColor.rgb, tex.rgb * Brightness, tex.a * inside);
