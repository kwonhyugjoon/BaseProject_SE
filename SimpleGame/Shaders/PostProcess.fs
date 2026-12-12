#version 330
in vec2 v_UV;
uniform sampler2D u_Scene;
uniform vec2 u_Texel;
uniform bool u_Enabled;
uniform vec3 u_Weather;
layout(location = 0) out vec4 FragColor;

float luminance(vec3 c)
{
	return dot(c, vec3(0.299, 0.587, 0.114));
}

vec2 weatherRandom(vec2 p)
{
	vec3 q = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
	q += dot(q, q.yzx + 33.33);
	return fract((q.xx + q.yz) * q.zy);
}

float weatherNoise(vec2 p)
{
	vec2 cell = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(weatherRandom(cell).x, weatherRandom(cell + vec2(1, 0)).x, f.x),
	           mix(weatherRandom(cell + vec2(0, 1)).x, weatherRandom(cell + 1.0).x, f.x),
	           f.y);
}

vec3 applyWeather(vec3 color)
{
	float rain = u_Weather.x;
	float fog = u_Weather.y;
	float time = u_Weather.z;

	vec2 screen = v_UV * vec2(u_Texel.y / u_Texel.x, 1.0);
	float distance = smoothstep(0.05, 0.96, v_UV.y);
	if (rain > 0.0)
	{
		float warmLight =
		    smoothstep(0.48, 1.0, luminance(color)) * smoothstep(0.07, 0.38, color.r - color.b);
		color = mix(color, color * vec3(0.81, 0.86, 0.92), rain * (1.0 - warmLight * 0.55));
		color = mix(color, vec3(0.33, 0.42, 0.46), rain * (0.035 + distance * 0.13));
	}
	if (fog > 0.0)
	{
		float bank = weatherNoise(screen * vec2(2.6, 5.0) + vec2(time * 0.037, -time * 0.014));
		float wisps = weatherNoise(screen * vec2(6.5, 10.0) - vec2(time * 0.064, 0.4));
		float haze = (0.14 + distance * 0.33) * mix(0.58, 1.35, bank * 0.78 + wisps * 0.22);
		color = mix(color, vec3(0.43, 0.53, 0.53), haze * fog);
	}
	return color;
}

void main()
{
	vec3 center = texture(u_Scene, v_UV).rgb;

	if (!u_Enabled)
	{
		FragColor = vec4(applyWeather(center), 1);
		return;
	}

	// Local contrast-aware edge smoothing.
	vec3 n = texture(u_Scene, v_UV + vec2(0, u_Texel.y)).rgb;
	vec3 s = texture(u_Scene, v_UV - vec2(0, u_Texel.y)).rgb;
	vec3 e = texture(u_Scene, v_UV + vec2(u_Texel.x, 0)).rgb;
	vec3 w = texture(u_Scene, v_UV - vec2(u_Texel.x, 0)).rgb;
	float hi = max(luminance(center),
	               max(max(luminance(n), luminance(s)), max(luminance(e), luminance(w))));
	float lo = min(luminance(center),
	               min(min(luminance(n), luminance(s)), min(luminance(e), luminance(w))));
	vec3 c =
	    mix(center, (n + s + e + w + center * 4.0) / 8.0, smoothstep(0.09, 0.35, hi - lo) * 0.6);

	// Sparse, soft bloom from HDR lights. Fixed footprint in pixels.
	vec3 glow = max(center - vec3(0.82), vec3(0)) * 4.0;

	for (int y = -1; y <= 1; ++y)
		for (int x = -1; x <= 1; ++x)
		{
			if (x == 0 && y == 0)
				continue;
			float k = x == 0 || y == 0 ? 2.0 : 1.0;
			vec3 sampleColor = texture(u_Scene, v_UV + vec2(x, y) * u_Texel * 4.5).rgb;
			glow += max(sampleColor - vec3(0.82), vec3(0)) * k;
		}
	c += glow / 16.0 * 0.42;
	c = (c - 0.22) * 1.06 + 0.22;
	c *= vec3(1.045, 1.018, 0.968);
	float vignette = 1.0 - 0.16 * smoothstep(0.2, 0.72, length(v_UV - 0.5));
	FragColor = vec4(clamp(applyWeather(c * vignette), 0.0, 1.0), 1);
}
