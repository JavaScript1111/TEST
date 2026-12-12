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
    /* Nine bilinear taps retain a clearly blurred backdrop without the old
     * thirteen-sample cost on every glass pixel. */
    vec4 blur = texture(u_tex, uv) * 0.20;
    blur += texture(u_tex, uv + px * vec2( 4.0,  0.0)) * 0.12;
    blur += texture(u_tex, uv + px * vec2(-4.0,  0.0)) * 0.12;
    blur += texture(u_tex, uv + px * vec2( 0.0,  4.0)) * 0.12;
    blur += texture(u_tex, uv + px * vec2( 0.0, -4.0)) * 0.12;
    blur += texture(u_tex, uv + px * vec2( 4.0,  4.0)) * 0.08;
    blur += texture(u_tex, uv + px * vec2(-4.0,  4.0)) * 0.08;
    blur += texture(u_tex, uv + px * vec2( 4.0, -4.0)) * 0.08;
    blur += texture(u_tex, uv + px * vec2(-4.0, -4.0)) * 0.08;

    /* A tiny opposite-channel offset gives the pane a subtle refractive edge
     * without turning the interface into a chromatic-aberration effect. */
    vec2 refract_px = px * vec2(1.25, -1.0);
    float refracted_r = texture(u_tex, uv + refract_px).r;
    float refracted_b = texture(u_tex, uv - refract_px).b;
    blur.r = mix(blur.r, refracted_r, 0.05);
    blur.b = mix(blur.b, refracted_b, 0.05);

    /* Liquid glass should read as an intentional purple-pink material, not as
     * a nearly colourless grey pane. Retain some per-button colour for status
     * cues, then apply the vivid accent over the real blurred backdrop. */
    vec3 purple_pink = vec3(0.86, 0.18, 0.72);
    vec3 glass_tint = mix(v_col.rgb, purple_pink, 0.70);
    float tint_strength = 0.50 + 0.10 * v_col.a;
    vec3 glass = mix(blur.rgb, glass_tint, tint_strength);
    out_color = vec4(glass, 0.86 * v_col.a);
}
