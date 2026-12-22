// U runs in animation time. V grows from the hilt to the tip.
float age = Frame - lerp(FirstFrame, LastFrame, SweepUV.x);
float u = saturate(age/max(1.0, Persistence));
float visibility = smoothstep(0,0.18,age)*(1.0-smoothstep(.16,1.0,u));
float v = SweepUV.y;
float contour = smoothstep(.09 + .66*u, .58 + .35*u, v) * (1-smoothstep(.94,1.0,v));
float ridge = 1-smoothstep(.014,.072,abs(v-.901+.017*u));
float filament = (1-smoothstep(.007,.032,abs(v-.64-.22*u)))*(1-smoothstep(.28,.68,u));
float head = 1-smoothstep(.12,.58,age);
float taper = smoothstep(0,.12,SweepUV.x)*(1-smoothstep(.82,1.,SweepUV.x));
float3 plasma = float3(.015,.43,1.0)*(.47*contour + .36*filament);
float3 core = float3(.49,1.,1.)*(.99*ridge + .54*contour*head + .16*filament);
return (plasma+core)*visibility*taper*clamp(Brightness,0.,2.);
