// Short broken lightning stroke with a pinched waist and a detached tip.
float2 d=UV*2.-1.;
float t=saturate(Age);
float x=d.x + .68*d.y - (d.y>0. ? .24 : -.24);
float dist=abs(x)*2.4+abs(d.y)*.95;
float stroke=saturate((.99-dist)*7.);
float fleck=saturate((.16-abs(d.x-.51)-abs(d.y+.61)*.52)*14.);
float3 rgb=lerp(C.rgb,float3(.68,.98,1.),saturate((.73-dist)*6. - t));
return float4(rgb*Boost,max(stroke,fleck)*A);
