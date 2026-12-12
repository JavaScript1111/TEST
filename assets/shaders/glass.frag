#version 450

/* Real frosted glass: sample the pre-UI scene around each fragment, then add
 * a restrained coloured tint. Rounded clipping comes from the button mesh. */
layout(binding = 0) uniform sampler2D u_tex;
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_col;
layout(location = 0) out vec4 out_color;

void main() {
    vec2 px = 1.0 / vec2(textureSize(u_tex, 0));
    vec2 uv = gl_FragCoord.xy * px;
    vec4 blur = texture(u_tex, uv) * 0.16;
    blur += texture(u_tex, uv + px * vec2( 3.0,  0.0)) * 0.10;
    blur += texture(u_tex, uv + px * vec2(-3.0,  0.0)) * 0.10;
    blur += texture(u_tex, uv + px * vec2( 0.0,  3.0)) * 0.10;
    blur += texture(u_tex, uv + px * vec2( 0.0, -3.0)) * 0.10;
    blur += texture(u_tex, uv + px * vec2( 3.0,  3.0)) * 0.065;
    blur += texture(u_tex, uv + px * vec2(-3.0,  3.0)) * 0.065;
    blur += texture(u_tex, uv + px * vec2( 3.0, -3.0)) * 0.065;
    blur += texture(u_tex, uv + px * vec2(-3.0, -3.0)) * 0.065;
    blur += texture(u_tex, uv + px * vec2( 7.0,  0.0)) * 0.045;
    blur += texture(u_tex, uv + px * vec2(-7.0,  0.0)) * 0.045;
    blur += texture(u_tex, uv + px * vec2( 0.0,  7.0)) * 0.045;
    blur += texture(u_tex, uv + px * vec2( 0.0, -7.0)) * 0.045;

    /* A tiny opposite-channel offset gives the pane a subtle refractive edge
     * without turning the interface into a chromatic-aberration effect. */
    vec2 refract_px = px * vec2(1.25, -1.0);
    float refracted_r = texture(u_tex, uv + refract_px).r;
    float refracted_b = texture(u_tex, uv - refract_px).b;
    blur.r = mix(blur.r, refracted_r, 0.05);
    blur.b = mix(blur.b, refracted_b, 0.05);

    float tint_strength = 0.14 + 0.10 * v_col.a;
    vec3 glass = mix(blur.rgb, v_col.rgb, tint_strength);
    out_color = vec4(glass, 0.84 * v_col.a);
}
