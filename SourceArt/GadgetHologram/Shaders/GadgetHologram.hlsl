// Gadget hologram (Surface / Translucent / Unlit). Emissive = rgb, Opacity = a.
// pow() is only used on values >= 0 (a negative base gives NaN and the pixel vanishes).
// Inputs: WorldZ (cm), Normal (world), CameraVec (world, toward the camera), PixelDepth, CustomDepth, Time, and the parameters.
// Only the front surface is drawn: the display writes the same model to Custom Depth (hidden copy), and pixels behind it
// (inner parts, back faces) are dropped, so translucency never stacks into a muddle and draw order does not matter.
float3 N = normalize(Normal);
float3 V = normalize(CameraVec);
float ndv = abs(dot(N, V));
float rim = pow(saturate(1.0 - ndv), RimPower);
float front = 1.0 - step(CustomDepth + DepthBias, PixelDepth);

// Inner light and shade so the shape reads: faces turned up and toward the camera are brighter.
float up = saturate(N.z * 0.5 + 0.5);
float shade = lerp(1.0 - ShadeContrast, 1.0, up) * lerp(0.72, 1.0, ndv);

// Horizontal scanlines drifting slowly up, plus a soft band sweeping bottom -> top.
float lines = 0.5 + 0.5 * sin((WorldZ * 0.01 * ScanlineDensity - Time * ScanlineSpeed) * 6.2831853);
float scan = 1.0 - ScanlineStrength * lines;
float span = max(FormTopZ - FormBaseZ, 1.0);
float h = (WorldZ - FormBaseZ) / span;
float sweepPos = frac(Time / max(SweepPeriod, 0.1)) * 1.4 - 0.2;
float sweepD = (h - sweepPos) * span / max(SweepWidth, 0.1);
float sweep = exp(-sweepD * sweepD) * SweepStrength;

// Quiet digital noise: thin slices that flicker a little.
float slice = floor(WorldZ * 0.5);
float n = frac(sin(slice * 12.9898 + floor(Time * 14.0) * 78.233) * 43758.5453);
float noise = 1.0 - NoiseStrength * n;
float flicker = 1.0 - FlickerStrength * (0.5 + 0.5 * sin(Time * 23.0) * sin(Time * 7.3));

// Forming: only the part below FormProgress exists, with a bright band at the edge.
float formed = max(step(h, FormProgress * 1.04 - 0.02), step(0.999, FormProgress));
float forming = step(0.001, FormProgress) * step(FormProgress, 0.999);
float bandD = (h - FormProgress) * span / max(FormBandWidth, 0.1);
float band = exp(-bandD * bandD) * forming;

// Dissolving: slices drop out as Fade goes to 0.
float cut = frac(sin(floor(WorldZ / 3.0) * 91.7) * 4375.85);
float keep = step(cut, Fade * 1.001) * saturate(Fade * 1.5);

// Coverage stays fairly even (light/shade and scanlines mostly change the colour), so the white lab never washes the shape out.
float body = Opacity * lerp(0.85, 1.0, shade) * lerp(1.0, scan, 0.5) * noise;
float alpha = saturate((body + RimOpacity * rim + sweep * 0.35) * flicker) * formed * keep;
alpha = max(alpha, band * FormGlow * 0.5 * keep);
alpha *= front;

float3 color = HologramColor.rgb * Brightness * shade * scan * noise
             + RimColor.rgb * (rim * RimGlow + sweep + band * FormGlow);
return float4(color * flicker, alpha);
