#version 300 es

out lowp vec4 o_color;

in lowp vec4 v_color;
in lowp vec2 v_uv;

uniform lowp sampler2D u_texture;
uniform lowp float u_alpha_test;
uniform highp vec2 u_fuzzy;

void main() {
    lowp vec2 uv = v_uv;
    uv.x += cos((uv.y * 5.2) + u_fuzzy.x) * u_fuzzy.y;
    uv.y += sin((uv.x * 5.1) + u_fuzzy.x) * u_fuzzy.y;
	uv.x -= cos((uv.y * 5.2) + u_fuzzy.x) * u_fuzzy.y;
	uv.y -= sin((uv.x * 5.1) + u_fuzzy.x) * u_fuzzy.y;

	lowp vec4 texsample = texture(u_texture, uv);
	if (u_alpha_test > 0.) {
		if (texsample.a < u_alpha_test)
			discard;
		texsample.a = 1.;
	}

    const lowp vec3 k = vec3(0.57735);
    lowp float ca = cos(u_fuzzy.x);
    texsample.rgb = mix(texsample.rgb, vec3(texsample.rgb * ca + cross(k, texsample.rgb) * sin(u_fuzzy.x) + k * dot(k, texsample.rgb) * (1. - ca)) * (1. + (u_fuzzy.y * 1.5)), clamp(u_fuzzy.y * 16., 0., 1.));

	o_color = v_color * texsample;
}
