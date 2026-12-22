// M_UI_GadgetPortrait の Custom ノード（UI、Translucent）。出力: float4（rgb＝Emissive、a＝Opacity）。
// 1枚のガジェット紹介画像（背景透過のカラー画像）から、解放状態に合わせて3つの見え方を作ります。
//   シルエット（未解放・条件未達）：暗い紺の塗りと、外形が分かる薄いシアンの輪郭。色と細部は隠す。
//   ホログラム（未解放・解放可能）：シアンの透過表示。明るさの差で内部の形が分かり、控えめな走査線と黄色の輪郭を足す。
//   カラー（解放済み）            ：元の画像そのまま。
// HologramAmount（0＝シルエット→1＝ホログラム）と ColorAmount（0→1＝カラー）で混ぜます。
// 解放演出用（通常の表示では FormProgress・ColorReveal は1、ScanGlow・SuccessGlow は0のまま）：
//   FormProgress：下から上へ、走査線が通った所までホログラムを描く（0＝何も無い→1＝全体）。
//   ColorReveal ：上から下へ、走査線が通った所をカラーにする（0＝なし→1＝全体）。
//   ScanGlow    ：形成・実体化の先頭に引く走査線の明るさ（幅は ScanBandWidth）。進行が0か1のときは出ない。
//   SuccessGlow ：解放成功の瞬間に輪郭を黄色く光らせる強さ。
//   HologramGlow：ホログラムの発光の強さ。
// 入力: UV, Time, Portrait(TextureObject), HologramAmount, ColorAmount, ColorReveal, FormProgress, OutlineWidth,
//       SilhouetteOpacity, OutlineOpacity, HologramOpacity, EdgeOpacity, ScanlineDensity, ScanlineSpeed, ScanlineStrength,
//       AccentStrength, Brightness, ScanBandWidth, ScanGlow, HologramGlow, SuccessGlow,
//       SilhouetteColor(float3), OutlineColor(float3), HologramColor(float3), AccentColor(float3)
float4 tex = Texture2DSample(Portrait, PortraitSampler, UV);
float a = tex.a;

// 輪郭：周り8方向の不透明度の最大・最小から、外側の縁（outer）と内側の縁（inner）を取る。
float w = max(OutlineWidth, 0.0001);
float hi = a;
float lo = a;
for (int i = 0; i < 8; ++i)
{
    float ang = i * 0.785398;
    float s = Texture2DSample(Portrait, PortraitSampler, UV + float2(cos(ang), sin(ang)) * w).a;
    hi = max(hi, s);
    lo = min(lo, s);
}
float outer = saturate(hi - a);
float inner = saturate(a - lo);
float lum = dot(tex.rgb, float3(0.299, 0.587, 0.114));

// シルエット：中は平らな暗い紺（内部の構造は見せない）。縁だけ薄いシアン。
float3 silRgb = lerp(SilhouetteColor.rgb, OutlineColor.rgb, inner * 0.6);
float silA = max(a * SilhouetteOpacity, max(outer, inner) * OutlineOpacity);
float3 sil = lerp(OutlineColor.rgb, silRgb, a);

// ホログラム：明るさの差を残したシアン。走査線は上へゆっくり流れる薄い縞。輪郭は黄色を混ぜる。
float scan = 1.0 - ScanlineStrength * (0.5 + 0.5 * sin((UV.y * ScanlineDensity - Time * ScanlineSpeed) * 6.283185));
float3 holoBody = HologramColor.rgb * (0.35 + 0.95 * lum) * scan * HologramGlow;
float3 rim = lerp(HologramColor.rgb, AccentColor.rgb, AccentStrength) * 1.25;
float holoEdge = max(outer, inner);
float3 holo = lerp(holoBody, rim, saturate(holoEdge * 1.5));
float holoA = max(a * HologramOpacity * lerp(0.75, 1.0, scan), holoEdge * EdgeOpacity);

// 走査線の位置。端（0と1）では画像の外まで進め、進行が1なら全体・0なら何も無いようにする。
float soft = 0.02;
float formY = lerp(1.0 + soft, -soft, saturate(FormProgress));   // 下から上へ
float revealY = lerp(-soft, 1.0 + soft, saturate(ColorReveal));  // 上から下へ

// カラー：元の画像。ColorRevealで上から（走査線が通った所から）カラーにする。
float reveal = 1.0 - smoothstep(revealY - soft, revealY + soft, UV.y);
float c = saturate(ColorAmount) * reveal;
float h = saturate(HologramAmount);
float3 rgb = lerp(lerp(sil, holo, h), tex.rgb * Brightness, c);
float alpha = lerp(lerp(silA, holoA, h), a, c);

// 解放成功：輪郭を黄色く光らせる。
float edge = max(outer, inner);
rgb += AccentColor.rgb * SuccessGlow * saturate(edge * 1.5 + a * 0.15);
alpha = max(alpha, edge * saturate(SuccessGlow));

// 形成：FormProgressの高さまで、下から描く。
float form = smoothstep(formY - soft, formY + soft, UV.y);
alpha *= form;

// 走査線：形成・実体化の先頭に横一線。画像の上では強く、外では薄く（投影の光として）。
float bw = max(ScanBandWidth, 0.001);
float formActive = saturate(min(FormProgress, 1.0 - FormProgress) * 25.0);
float revealActive = saturate(min(ColorReveal, 1.0 - ColorReveal) * 25.0) * saturate(ColorAmount);
float formBand = exp(-pow((UV.y - formY) / bw, 2.0)) * formActive;
float revealBand = exp(-pow((UV.y - revealY) / bw, 2.0)) * revealActive;
float band = saturate(max(formBand, revealBand) * ScanGlow);
float onShape = lerp(0.35, 1.0, saturate(a + edge));
rgb = lerp(rgb, HologramColor.rgb * 1.6, band * onShape);
alpha = max(alpha, band * onShape);
return float4(rgb, saturate(alpha));
