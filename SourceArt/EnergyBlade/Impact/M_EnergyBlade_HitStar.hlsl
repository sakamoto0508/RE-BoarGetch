// Two asymmetric four-point cuts; pull the white wedge back before its electric edge.
float2 d=UV*2.-1.;
float2 p=abs(float2(dot(d,float2(.866,-.5)),dot(d,float2(.5,.866))));
float2 q=abs(float2(dot(d,float2(.92,.392)),dot(d,float2(-.392,.92))));
float t=saturate(Age);
float a=p.x*1.04+p.y*1.41+p.x*p.y*(16.+22.*t);
float b=q.x*1.57+q.y*1.81+q.x*q.y*31.;
float cut=min(a,b)+.67*t*t;
float edge=saturate((1.-cut)*12.);
float hot=saturate((.79-cut-.22*t)*13.);
float halo=saturate(1.-length(d)*1.58);
float3 rgb=lerp(C.rgb,float3(.82,1.,1.),hot);
return float4(rgb*Boost,saturate(edge+halo*halo*.67)*A);
