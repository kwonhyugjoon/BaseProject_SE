#version 330
in vec4 v_Color;
in vec2 v_World;
in vec2 v_UV;
flat in int v_Material;
flat in int v_Local;
uniform float u_Time;
uniform float u_Rain;
uniform sampler2D u_Atlas;
uniform sampler2D u_Font;
layout(location = 0) out vec4 FragColor;

float hash(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float noise(vec2 p)
{
	vec2 i = floor(p), f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
	           mix(hash(i + vec2(0, 1)), hash(i + 1.0), f.x),
	           f.y);
}

float rainImpact(vec2 world)
{
	vec2 grid = world * 1.24;
	vec2 cell = floor(grid);
	vec2 seed = vec2(hash(cell + 17.0), hash(cell - 41.0));
	float clock = u_Time * mix(0.65, 1.15, seed.x) + seed.y;
	float fall = floor(clock);
	vec2 impact = vec2(hash(cell + fall * 5.7), hash(cell - fall * 3.2 + 29.0));
	float age = fract(clock);
	float radius = 0.023 + age * mix(0.13, 0.24, impact.x);
	vec2 offset = fract(grid) - mix(vec2(0.27), vec2(0.73), impact);
	float wave = 1.0 - smoothstep(0.011, 0.027, abs(length(offset) - radius));
	float rim = mix(0.40, 1.0, smoothstep(-0.14, 0.11, offset.y - offset.x * 0.35));
	return wave * rim * smoothstep(0.09, 0.73, impact.y) * smoothstep(0.0, 0.13, age) *
	       (1.0 - smoothstep(0.25, 0.87, age));
}

vec4 spriteTexel(ivec2 pixel)
{
	ivec2 size = textureSize(u_Atlas, 0);
	vec4 tex = texelFetch(u_Atlas, clamp(pixel, ivec2(0), size - ivec2(1)), 0);
	vec3 color = tex.r < 0.01 && tex.g < 0.01 ? v_Color.rgb * tex.b : tex.rgb;
	return vec4(color * tex.a, tex.a);
}

void main()
{
	vec3 c = v_Color.rgb;
	float alpha = v_Color.a;
	vec2 p = v_Local == 1 ? v_UV : v_World;

	if (v_Material == 12) // Cached UI glyph coverage, outside world postprocessing.
	{
		FragColor = vec4(c, alpha * texture(u_Font, v_UV).r);
		return;
	}

	if (v_Material == 7)
	{
		// Decode coat colors before interpolation; premultiplication prevents dark fringes.
		vec2 pixel = v_UV * vec2(textureSize(u_Atlas, 0)) - 0.5;
		ivec2 base = ivec2(floor(pixel));
		vec2 weight = fract(pixel);
		vec4 tex =
		    mix(mix(spriteTexel(base), spriteTexel(base + ivec2(1, 0)), weight.x),
		        mix(spriteTexel(base + ivec2(0, 1)), spriteTexel(base + ivec2(1, 1)), weight.x),
		        weight.y);
		FragColor = vec4(tex.rgb / max(tex.a, 0.00001), alpha * tex.a);
		return;
	}

	if (v_Material == 1 || v_Material == 14)
	{
		vec2 ground = v_World;
		float meadow = noise(ground * 0.17), clumps = noise(ground * 1.5);
		float blades = noise(ground * vec2(13.0, 7.0));
		c *= 0.79 + meadow * 0.27 + clumps * 0.14;
		c += vec3(0.10, 0.075, 0.016) * smoothstep(0.60, 0.93, blades) * (0.3 + clumps);
		if (v_Material == 14)
		{
			float cover = smoothstep(0.12, 0.88, v_UV.x + (clumps - 0.5) * 0.2);
			vec3 earth = vec3(0.47, 0.385, 0.255) * (0.88 + clumps * 0.20 + blades * 0.09);
			c = mix(c, earth, cover);
		}
		if (u_Rain > 0.0)
			c *= 1.0 - u_Rain * (0.14 + 0.19 * meadow * clumps);
	}
	else if (v_Material == 2 || v_Material == 13)
	{
		if (v_Material == 13)
			p = v_World;
		float gravel = smoothstep(0.68, 0.78, noise(p * 13.0));
		c *= 0.83 + noise(p * 2.5) * 0.25 + gravel * 0.22;
		if (v_Material == 13)
		{
			float edge = length(v_UV);
			alpha *= 1.0 - smoothstep(0.62 + gravel * 0.08, 1.0, edge);
		}
		else
			c *= 1.0 - 0.10 * pow(abs(sin(p.x * 5.0 + noise(p) * 0.3)), 20.0);
		if (u_Rain > 0.0)
			c *= 1.0 - u_Rain * (0.16 + gravel * 0.07);
	}
	else if (v_Material == 3) // Staggered, uneven fieldstone paving.
	{
		vec2 q = p * vec2(1.8, 2.4);
		q.x += mod(floor(q.y), 2.0) * 0.5;
		vec2 f = fract(q);
		vec2 edge = min(f, 1.0 - f);
		float mortar = smoothstep(0.025, 0.08, min(edge.x, edge.y));
		float stone = 0.72 + hash(floor(q)) * 0.38 + noise(p * 20.0) * 0.10;
		c *= mix(0.44, stone, mortar);
		c += vec3(0.02, 0.038, 0.009) * (1.0 - mortar) * noise(p * 3.0);
		if (u_Rain > 0.0)
		{
			float damp = smoothstep(0.24, 0.81, noise(p * 0.65));
			c *= 1.0 - u_Rain * (0.13 + damp * 0.24);
			c += vec3(0.09, 0.12, 0.14) * u_Rain * damp * mortar * smoothstep(0.32, 0.82, f.y) *
			     0.40;
		}
	}
	else if (v_Material == 4) // Timber grain, plank joints and knots.
	{
		float grain = sin(p.y * 42.0 + noise(p * 2.0) * 7.0);
		float joint = smoothstep(0.02, 0.065, min(fract(p.x * 2.0), 1.0 - fract(p.x * 2.0)));
		c *= mix(0.48, 0.93 + grain * 0.12, joint);
	}
	else if (v_Material == 5) // Hand-laid roof shingles.
	{
		vec2 q = p * vec2(2.5, 3.5);
		q.x += mod(floor(q.y), 2.0) * 0.5;
		vec2 f = fract(q);
		float seam = smoothstep(0.025, 0.085, min(min(f.x, 1 - f.x), f.y));
		c *= mix(0.58, 0.8 + 0.25 * hash(floor(q)) + f.y * 0.13, seam);
	}
	else if (v_Material == 6 || v_Material == 11)
	{
		bool pond = v_Material == 11;
		p = v_World;
		float bank = noise(p * 2.2);
		// Pond vertices carry continuous depth across tile boundaries.
		float depth = pond ? v_UV.x : 1.0 - length(v_UV);
		float exposed = depth + (bank - 0.5) * (pond ? 0.20 : 0.060);
		float shallow = 1.0 - smoothstep(pond ? 0.35 : 0.0, pond ? 0.85 : 0.39, exposed);
		if (pond)
			alpha *= smoothstep(0.22, 0.48, exposed);

		vec2 flow = vec2(u_Time * 0.13, -u_Time * 0.08);
		float swell = noise(p * 0.42 + flow);
		float small = noise(p * 1.86 - flow * 1.6);
		float ripple = sin(dot(p, vec2(1.65, 2.35)) - u_Time * 1.12 + swell * 5.2);
		float surface = swell * 0.53 + small * 0.23 + ripple * 0.14;
		vec3 normal = normalize(vec3(-dFdx(surface) * 12.0, -dFdy(surface) * 12.0, 1.0));
		float glint = pow(max(dot(normal, normalize(vec3(-0.28, -0.36, 1.0))), 0.0), 32.0);

		c = mix(vec3(0.031, 0.116, 0.155), v_Color.rgb * vec3(0.78, 0.81, 0.69), shallow);
		c += vec3(0.045, 0.077, 0.082) * (swell * 0.73 + small * 0.27);
		c += vec3(0.23, 0.31, 0.31) * glint * mix(0.60, 0.23, u_Rain);
		if (!pond)
		{
			float crest = sin(exposed * 76.0 + u_Time * 1.4 + swell * 8.0) * 0.5 + 0.5;
			float foam = (1.0 - smoothstep(0.018, 0.073, exposed)) * smoothstep(0.66, 1.0, crest);
			c = mix(c, vec3(0.53, 0.60, 0.51), foam * smoothstep(0.36, 0.85, bank) * 0.43);
		}
		if (u_Rain > 0.0)
			c += vec3(0.31, 0.43, 0.48) * rainImpact(p) * u_Rain * (pond ? 0.34 : 0.50);
	}
	else if (v_Material == 8) // Lime plaster and weather stains.
	{
		c *= 0.88 + noise(p * 3.0) * 0.14 + noise(p * 35.0) * 0.08;
		c = mix(c, c * vec3(0.68, 0.73, 0.56), exp(-max(p.y, 0.0) * 3.0) * 0.42);
	}
	else if (v_Material == 9) // Small leaf clusters on the shaped canopy.
	{
		float leaves = noise(p * 0.22), detail = noise(p * 0.65);
		c *= 0.76 + leaves * 0.36 + detail * 0.16;
		c += vec3(0.055, 0.055, 0.012) * smoothstep(0.65, 0.86, leaves);
	}
	else if (v_Material == 10) // Fixed quad, animated flame entirely in the shader.
	{
		float y = clamp(p.y, 0.0, 1.0);
		vec2 advected = vec2(p.x * 3.7 + v_World.x * 0.13, y * 5.8 - u_Time * 3.9);
		float turbulence = noise(advected);
		float tongues = noise(advected * vec2(1.7, 0.93) + 13.0);
		float sway = (noise(vec2(v_World.y * 0.17, y * 3.2 - u_Time * 2.2)) - 0.5) * y * 0.76;
		float silhouette = (1.0 - y) * 0.64 - abs(p.x + sway);
		silhouette += (turbulence - 0.48) * 0.40 * smoothstep(0.06, 0.75, y);
		float flame = smoothstep(-0.035, 0.11, silhouette);
		flame *= smoothstep(0.0, 0.07, y) * (1.0 - smoothstep(0.80, 1.0, y));
		float core = clamp(silhouette * 1.4 + tongues * 0.56 - y * 0.35, 0.0, 1.0);
		c = mix(vec3(1.04, 0.22, 0.055), vec3(1.66, 0.71, 0.14), smoothstep(0.10, 0.61, core));
		c = mix(c, vec3(1.99, 1.38, 0.64), smoothstep(0.55, 1.0, core));
		alpha *= flame * mix(0.63, 1.0, tongues);
	}
	else if (v_Material == 15) // Advect the smoke within one continuous volume.
	{
		float y = clamp(p.y, 0.0, 1.0);
		vec2 drift = vec2(p.x * 2.0, y * 5.0 - u_Time * 0.82);
		float curls = noise(drift + v_World.x * 0.08);
		float detail = noise(drift * vec2(2.4, 1.6) + 24.0);
		float sway = y * y * 0.43 + (curls - 0.5) * y * 0.48;
		float plume = 1.0 - smoothstep(0.12 + y * 0.24, 0.30 + y * 0.48, abs(p.x - sway));
		alpha *= plume * smoothstep(0.06, 0.24, y) * (1.0 - smoothstep(0.56, 1.0, y));
		alpha *= smoothstep(0.19, 0.81, curls * 0.68 + detail * 0.32);
		c *= 0.80 + detail * 0.34;
	}
	else if (v_Material == 16) // Recessed doorway, with daylight concentrated at the threshold.
	{
		float threshold = (1.0 - smoothstep(0.02, 0.49, p.y)) * (1.0 - p.x * p.x * 0.68);
		float edge = smoothstep(0.52, 1.0, abs(p.x));
		c *= (0.48 + threshold * 0.54 + edge * 0.16) * (0.83 + noise(p * 9.0) * 0.24);
	}
	else if (v_Material == 17)
	{
		vec2 surface = p * 0.071;
		float layers = noise(vec2(surface.x * 1.8, surface.y * 4.5));
		float grain = noise(surface * 10.0);
		float moss =
		    smoothstep(0.60, 0.84, noise(v_World * 2.7)) * (1.0 - smoothstep(0.2, 1.65, surface.y));
		c *= 0.73 + layers * 0.33 + grain * 0.10;
		c = mix(c, vec3(0.22, 0.30, 0.15), moss * 0.46);
		c *= 1.0 - 0.17 * u_Rain;
	}
	FragColor = vec4(max(c, 0.0), alpha);
}
