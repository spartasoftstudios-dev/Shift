"""River Valley terrain paint, shared with the blended edges of the dirt road."""


def linear(srgb):
    value = srgb / 255
    return value / 12.92 if value <= .04045 else ((value + .055) / 1.055) ** 2.4


def color(rgb):
    return "float3(" + ", ".join(f"{linear(channel):.6f}" for channel in rgb) + ")"


ground = f"""
float3 at = LWCToFloat(WSToLWC(World));
float x = at.x * .01;
float y = -at.y * .01;
float bank = -74.5 + 2.4 * sin(.071*y) + .7 * sin(.183*y+1);
float shore = x - bank;
float broad = .52 + .18*sin(x*.12+y*.09) + .17*cos(y*.15-x*.076) + .13*sin(x*.28-y*.21);
float sweep = .5 + .5*sin(.47*x + .29*y + 1.5*sin(y*.21));
float canopy = saturate(.59*broad + .31*sweep + .19*Detail);
float3 meadow = lerp({color((101,139,75))}, {color((176,193,105))}, canopy);
float slowBend = sin(y*.47) + .42*sin(y*.83 + .8);
float beachWidth = 2.1 + 1.35*smoothstep(-.37,.88,slowBend);
float sandLine = smoothstep(.02, 1.26, shore + (Detail-.5)*1.25);
float3 silt = lerp({color((113,112,91))}, {color((204,174,122))}, sandLine);
float gravel = smoothstep(.55,.81,Detail)*smoothstep(.04,.73,shore);
silt = lerp(silt,{color((161,146,124))},gravel*.55);
float moss = smoothstep(beachWidth-.61,beachWidth+.72,shore + .34*sin(y*1.13) + (Detail-.5)*1.32);
float paleGrass = smoothstep(.63,.88,broad)*smoothstep(4.0,12.0,shore) * .23;
float3 terrain = lerp(silt, lerp(meadow,{color((195,179,117))},paleGrass),moss);
"""
