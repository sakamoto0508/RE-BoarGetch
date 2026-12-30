// Custom-node body embedded by Scripts/SetupRetroUIAssets.py into M_RetroUI (User Interface domain, AlphaComposite).
// Tex is the retainer's render target: gamma space, premultiplied alpha. The result keeps that format.
// Scalars have the same names as FRetroUIParameters. Lengths are design pixels: DpiScale converts them to texels.
uint tw, th;
Tex.GetDimensions(tw, th);
float2 size = max(float2(tw, th), 1.0);
float2 texel = 1.0 / size;
float px = max(DpiScale, 0.01);

#define RETRO_UI_TAP(p) Texture2DSampleLevel(Tex, TexSampler, clamp(p, texel * 0.5, 1.0 - texel * 0.5), 0)

float4 original = RETRO_UI_TAP(UV);
float2 centered = UV * 2.0 - 1.0;
float2 uv = centered * (1.0 + Curvature * dot(centered, centered)) * 0.5 + 0.5;
float inside = all(uv >= 0.0) && all(uv <= 1.0) ? 1.0 : 0.0;

// Virtual pixels: whole texels, so every block has the same size.
float block = max(round(PixelSize * px), 1.0);
float2 cell = floor(uv * size / block);
float2 snapped = (cell + 0.5) * block * texel;
float2 at = lerp(uv, snapped, Pixelation > 0.5 ? 1.0 : 0.0);
float4 color = RETRO_UI_TAP(at);
if (Pixelation > 0.001 && block > 1.0)
{
	// Average of the block (4 bilinear taps) keeps thin strokes of small text visible.
	float2 q = 0.25 * block * texel;
	float4 box = (RETRO_UI_TAP(snapped - q) + RETRO_UI_TAP(snapped + q)
	            + RETRO_UI_TAP(snapped + float2(q.x, -q.y)) + RETRO_UI_TAP(snapped + float2(-q.x, q.y))) * 0.25;
	color = lerp(RETRO_UI_TAP(uv), box, Pixelation);
}

const float3 LumaWeight = float3(0.299, 0.587, 0.114);
if (ColorBleed > 0.001)
{
	float2 o = float2(ColorBleed * px * texel.x, 0);
	float3 avg = (RETRO_UI_TAP(at - o).rgb + color.rgb * 2.0 + RETRO_UI_TAP(at + o).rgb) * 0.25;
	color.rgb = max(dot(color.rgb, LumaWeight) + (avg - dot(avg, LumaWeight)), 0.0);
}
if (ChromaticAberration > 0.001)
{
	float2 o = float2(ChromaticAberration * px * texel.x, 0);
	color.r = RETRO_UI_TAP(at + o).r;
	color.b = RETRO_UI_TAP(at - o).b;
}

// Colour work needs straight colour. Light outside the coverage (aberration) counts as its own coverage.
float cover = max(color.a, max(color.r, max(color.g, color.b)));
float3 rgb = color.rgb / max(cover, 1e-4);
rgb = lerp(dot(rgb, LumaWeight).xxx, rgb, Saturation);
// Pure blue or red text has a low luma; mixing in the brightest channel keeps it readable in one colour.
float mono = lerp(dot(rgb, LumaWeight), max(rgb.r, max(rgb.g, rgb.b)), 0.3);
rgb = lerp(rgb, mono.xxx, Monochrome);
rgb = saturate((rgb - 0.5) * Contrast + 0.5) * Brightness;
if (ColorQuantization > 0.001)
{
	int2 q = int2(Pixelation > 0.5 ? cell : floor(uv * size / max(round(px), 1.0)));
	int z = q.x ^ q.y;
	int m = ((z & 1) << 3) | ((q.y & 1) << 2) | (z & 2) | ((q.y & 2) >> 1);
	float steps = max(ColorLevels, 2.0) - 1.0;
	float3 quantized = floor(saturate(rgb) * steps + 0.5 + ((m + 0.5) / 16.0 - 0.5) * DitheringStrength) / steps;
	rgb = lerp(rgb, saturate(quantized), ColorQuantization);
}
rgb = saturate(rgb) * cover;

// Phosphor glow is added light: it brightens what is behind the UI and does not cover it.
if (Glow > 0.001)
{
	float2 g = 1.5 * px * texel;
	float3 halo = RETRO_UI_TAP(at + float2(g.x, 0)).rgb + RETRO_UI_TAP(at - float2(g.x, 0)).rgb + RETRO_UI_TAP(at + float2(0, g.y)).rgb + RETRO_UI_TAP(at - float2(0, g.y)).rgb
	            + RETRO_UI_TAP(at + g * 2.0).rgb + RETRO_UI_TAP(at - g * 2.0).rgb + RETRO_UI_TAP(at + float2(g.x, -g.y) * 2.0).rgb + RETRO_UI_TAP(at + float2(-g.x, g.y) * 2.0).rgb;
	halo *= 0.125;
	halo = lerp(halo, max(halo.r, max(halo.g, halo.b)).xxx, Monochrome) * Glow;
	rgb = 1.0 - (1.0 - saturate(rgb)) * (1.0 - saturate(halo));
}
rgb *= TintColor;

float scan = 0.5 + 0.5 * cos(uv.y * size.y / max(ScanlineSpacing * px, 2.0) * 6.2831853);
rgb *= 1.0 - ScanlineStrength * scan;
int stripe = int(floor(UV.x * size.x / max(round(px), 1.0))) % 3;
float3 mask = stripe == 0 ? float3(1, 0.6, 0.6) : (stripe == 1 ? float3(0.6, 1, 0.6) : float3(0.6, 0.6, 1));
rgb *= lerp(float3(1, 1, 1), mask * 1.2, PhosphorMask);
if (Noise > 0.001)
{
	float2 n = floor(uv * size / max(round(px), 1.0)) + floor(frac(Time * 0.37) * 640.0) * float2(3.1, 7.7);
	float r = frac(sin(dot(n, float2(12.9898, 78.233))) * 43758.5453);
	rgb = max(rgb + (r - 0.5) * Noise * cover * TintColor, 0.0);
}
rgb *= 1.0 - Flicker * (0.5 + 0.5 * sin(Time * 12.0));
rgb *= 1.0 - Vignette * saturate(dot(centered, centered) * 0.5);

float4 result = lerp(original, float4(rgb, color.a) * inside, EffectStrength);
#undef RETRO_UI_TAP
return saturate(result);
