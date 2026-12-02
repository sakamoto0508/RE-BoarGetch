// M_UI_CRT_Glow の Custom ノード（加算合成）。出力: float3（Emissive）。
// 選択・成功・警告の瞬間だけ、Mask（発光用Texture）の形を光らせ、斜めに光の走査を通します。
// UBoarCRTImageが Pulse（強さ、減衰）と PulseProgress（0→1の進行）を実時間で書き込みます。Pulseが0なら何も足しません。
// 入力: UV, Mask(TextureObject), Pulse, PulseProgress, GlowColor(float3), GlowIntensity, SweepWidth, BaseGlow, EffectOpacity
float m = Texture2DSample(Mask, MaskSampler, UV).a;
float p = saturate(PulseProgress);
float position = lerp(-0.35, 1.35, p);
float coord = (UV.x + UV.y) * 0.5;
float sweep = 1.0 - smoothstep(0.0, max(SweepWidth, 0.01), abs(coord - position));
float k = m * max(Pulse, 0.0) * GlowIntensity * EffectOpacity * (BaseGlow + sweep * 1.6);
return GlowColor * k;
