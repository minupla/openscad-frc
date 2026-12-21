#version 120

uniform vec3 u_world_up_eye;
uniform int u_lighting_preset;   // 0 = three_point, 1 = dramatic, 2 = bright
uniform float u_opacity_scale;
uniform bool show_edges;

// StudioRenderer v2 multi-pass uniforms
uniform int u_render_pass;       // 0 = unified, 1 = opaque only, 2 = glass only, 3 = shadow depth (discard glass)
uniform int u_has_shadow_map;
uniform sampler2D u_shadow_tex;
uniform mat4 u_eye_to_shadow;
uniform int u_has_refract_tex;
uniform sampler2D u_opaque_color_tex;
uniform vec2 u_viewport_size;

varying vec3 vBC;
varying vec3 vEyePos;
varying vec3 vEyeNormal;
varying vec3 vObjPos;
varying vec3 vObjNormal;
varying vec4 vColor;

const float PI = 3.14159265359;

float edgeFactor() {
  const float th = 1.414;
  const float fade = 1.414;
  vec3 d = fwidth(vBC);
  vec3 a3 = smoothstep((th - fade) * d, th * d, vBC);
  return min(min(a3.x, a3.y), a3.z);
}

float chamferFactor() {
  vec3 d = max(fwidth(vBC), vec3(1e-5));
  vec3 a3 = smoothstep(vec3(0.0), d * 1.9, vBC);
  return 1.0 - min(min(a3.x, a3.y), a3.z);
}

// Fast AgX-inspired filmic curve
vec3 agxToneMap(vec3 color) {
  color = max(color, vec3(0.0));
  const mat3 agxIn = mat3(
    0.84247906, 0.04232824, 0.04237565,
    0.07843360, 0.87846864, 0.07843360,
    0.07922375, 0.07916613, 0.87914297
  );
  const mat3 agxOut = mat3(
    1.19687900, -0.05289685, -0.05297164,
    -0.09802088, 1.15190313, -0.09804345,
    -0.09902974, -0.09896118, 1.15107368
  );
  vec3 c = agxIn * color;
  c = clamp((log2(max(c, vec3(1e-6))) + 12.47393) / 16.5, 0.0, 1.0);
  vec3 x2 = c * c;
  vec3 x4 = x2 * x2;
  c = 15.5 * x4 * x2 - 40.14 * x4 * c + 31.96 * x4 - 6.868 * x2 * c + 0.4298 * x2 + 0.1191 * c - 0.00232;
  c = pow(max(c, vec3(0.0)), vec3(2.2));
  c = max(agxOut * c, vec3(0.0));
  // AgX Punchy look in linear space
  c = pow(c, vec3(1.22));
  float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = max(vec3(luma) + (c - vec3(luma)) * 1.22, vec3(0.0));
  return clamp(pow(c, vec3(1.0 / 2.2)), 0.0, 1.0);
}

// GGX normal distribution + Smith geometry approximation
float distributionGGX(float ndoth, float roughness) {
  float a = max(roughness * roughness, 0.0015);
  float a2 = a * a;
  float denom = ndoth * ndoth * (a2 - 1.0) + 1.0;
  return a2 / max(PI * denom * denom, 1e-5);
}

float geometrySmith(float ndotv, float ndotl, float roughness) {
  float r = roughness + 1.0;
  float k = (r * r) * 0.125;
  float gv = ndotv / max(ndotv * (1.0 - k) + k, 1e-4);
  float gl = ndotl / max(ndotl * (1.0 - k) + k, 1e-4);
  return gv * gl;
}

vec3 fresnelSchlick(float cosTheta, vec3 f0) {
  return f0 + (vec3(1.0) - f0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Analytic rectangular studio softbox reflection
float softboxTerm(vec3 R, vec3 boxDir, vec3 boxRight, vec3 boxUp, vec2 halfSize, float softness) {
  float facing = dot(R, boxDir);
  if (facing <= 0.01) return 0.0;
  vec2 uv = vec2(dot(R, boxRight), dot(R, boxUp)) / max(facing, 0.15);
  float ax = 1.0 - smoothstep(halfSize.x, halfSize.x + softness, abs(uv.x));
  float ay = 1.0 - smoothstep(halfSize.y, halfSize.y + softness, abs(uv.y));
  return ax * ay * smoothstep(0.01, 0.30, facing);
}

// 9-tap rotated Vogel-disk PCF shadow lookup
float sampleKeyShadow(vec3 eyePos, float ndotl) {
  if (u_has_shadow_map == 0) return 1.0;
  vec4 sh = u_eye_to_shadow * vec4(eyePos, 1.0);
  if (sh.w <= 0.0) return 1.0;
  vec3 ndc = sh.xyz / sh.w;
  vec3 uvz = ndc * 0.5 + 0.5;
  if (uvz.x < 0.002 || uvz.x > 0.998 || uvz.y < 0.002 || uvz.y > 0.998 || uvz.z > 0.999) {
    return 1.0;
  }
  float bias = max(0.0018 * (1.0 - ndotl), 0.00055);
  float texel = 1.0 / 2048.0;
  float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.283185;
  float ca = cos(angle);
  float sa = sin(angle);
  mat2 rot = mat2(ca, -sa, sa, ca);

  float lit = 0.0;
  for (int i = 0; i < 9; ++i) {
    float r = sqrt((float(i) + 0.5) / 9.0) * 2.1 * texel;
    float th = float(i) * 2.3999632;
    vec2 ofs = rot * (vec2(cos(th), sin(th)) * r);
    float d = texture2D(u_shadow_tex, uvz.xy + ofs).r;
    lit += (uvz.z - bias <= d) ? 1.0 : 0.0;
  }
  return mix(0.32, 1.0, lit / 9.0);
}

void main(void) {
  float alpha = vColor.a;
  bool isGlass = (alpha < 0.96);

  if (u_render_pass == 1 && isGlass) discard;
  if (u_render_pass == 2 && !isGlass) discard;
  if (u_render_pass == 3) {
    if (isGlass) discard;
    gl_FragColor = vec4(1.0);
    return;
  }

  vec3 N = normalize(vEyeNormal);
  if (!gl_FrontFacing) N = -N;
  vec3 V = normalize(-vEyePos);
  vec3 U = normalize(u_world_up_eye);

  // Convert sRGB vertex color to linear space before physically based lighting
  vec3 albedoLin = pow(max(vColor.rgb, vec3(0.0)), vec3(2.2));
  vec3 albedo = vColor.rgb;
  float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
  float cmax = max(albedo.r, max(albedo.g, albedo.b));
  float cmin = min(albedo.r, min(albedo.g, albedo.b));
  float sat = (cmax - cmin) / max(cmax, 0.001);
  bool isClearGlass = isGlass && (sat < 0.16) && (lum > 0.65);

  // Classify micro-material from color & object-space cues
  bool isFabricRed = (!isGlass && albedo.r > 0.45 && albedo.g < 0.18 && albedo.b < 0.18);
  bool isBlackAnod = (!isGlass && lum < 0.18 && sat < 0.25);
  bool isMetalGray = (!isGlass && !isBlackAnod && sat < 0.18 && lum > 0.30);

  // Procedural subtle micro-bump (world/object space)
  vec3 bumpDelta = vec3(0.0);
  if (isFabricRed) {
    float wx = sin(vObjPos.x * 2.4 + vObjPos.z * 0.4);
    float wy = sin(vObjPos.y * 2.4 + vObjPos.z * 0.4);
    float weave = wx * wy;
    albedoLin *= 0.68 * (0.94 + 0.08 * weave);
    bumpDelta = normalize(vec3(cos(vObjPos.x * 2.4), cos(vObjPos.y * 2.4), 0.0)) * 0.025;
  } else if (isMetalGray) {
    float brush = sin(vObjPos.x * 1.45 + vObjPos.y * 0.25) * 0.5 +
                  sin(vObjPos.z * 1.15 - vObjPos.x * 0.35) * 0.5;
    albedoLin *= (0.95 + 0.06 * brush);
    bumpDelta = vec3(brush * 0.015, -brush * 0.010, 0.0);
  } else if (isBlackAnod) {
    float grain = fract(sin(dot(floor(vObjPos.xyz * 1.8), vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    albedoLin *= (0.94 + 0.08 * (grain - 0.5));
  }
  N = normalize(N + bumpDelta * (isGlass ? 0.0 : 1.0));

  // Physically based material response
  float metallic = isGlass ? 0.04 : (isFabricRed ? 0.03 : (isMetalGray ? 0.90 : (isBlackAnod ? 0.65 : (sat > 0.48 ? 0.28 : 0.14))));
  float roughness = isGlass ? 0.04 : (isFabricRed ? 0.72 : (isMetalGray ? 0.22 : (isBlackAnod ? 0.31 : 0.42)));

  // Lighting preset gains
  float keyGain  = (u_lighting_preset == 1) ? 1.55 : (u_lighting_preset == 2 ? 1.25 : 1.25);
  float fillGain = (u_lighting_preset == 1) ? 0.28 : (u_lighting_preset == 2 ? 0.72 : 0.52);
  float rimGain  = (u_lighting_preset == 1) ? 1.05 : (u_lighting_preset == 2 ? 0.62 : 0.80);
  float ambGain  = (u_lighting_preset == 1) ? 0.20 : (u_lighting_preset == 2 ? 0.48 : 0.32);

  vec3 keyDir  = normalize(vec3(0.55, 0.72, 0.44));
  vec3 fillDir = normalize(vec3(-0.76, 0.32, 0.56));
  vec3 rimDir  = normalize(vec3(-0.28, 0.70, -0.65));

  vec3 keyCol  = vec3(1.00, 0.96, 0.90) * keyGain;
  vec3 fillCol = vec3(0.76, 0.86, 1.00) * fillGain;
  vec3 rimCol  = vec3(0.94, 0.97, 1.00) * rimGain;

  float ndotv = max(dot(N, V), 0.001);
  float ndotlKey = max(dot(N, keyDir), 0.0);
  float ndotlFill = max(dot(N, fillDir), 0.0);
  float ndotlRim = max(dot(N, rimDir), 0.0);

  // Soft wrap diffuse for studio look + key-light PCF self-shadow
  float shadowFactor = isGlass ? 1.0 : sampleKeyShadow(vEyePos, ndotlKey);
  float nDotKeyWrap = clamp((dot(N, keyDir) + 0.14) / 1.14, 0.0, 1.0) * shadowFactor;
  float nDotFillWrap = clamp((dot(N, fillDir) + 0.22) / 1.22, 0.0, 1.0);

  // Hemisphere studio ambient
  float hemi = 0.5 + 0.5 * dot(N, U);
  vec3 ambient = mix(vec3(0.24, 0.25, 0.29), vec3(0.84, 0.89, 0.97), hemi) * ambGain;

  // Analytic rectangular studio softbox reflections
  vec3 R = reflect(-V, N);
  vec3 keyRight = normalize(cross(U, keyDir));
  vec3 keyUp = normalize(cross(keyDir, keyRight));
  vec3 fillRight = normalize(cross(U, fillDir));
  vec3 fillUp = normalize(cross(fillDir, fillRight));
  vec3 rimRight = normalize(cross(U, rimDir));
  vec3 rimUp = normalize(cross(rimDir, rimRight));

  float boxSoft = mix(0.08, 0.58, roughness);
  float sbKey = softboxTerm(R, keyDir, keyRight, keyUp, vec2(0.46, 0.30), boxSoft);
  float sbFill = softboxTerm(R, fillDir, fillRight, fillUp, vec2(0.32, 0.52), boxSoft);
  float sbRim = softboxTerm(R, rimDir, rimRight, rimUp, vec2(0.65, 0.16), boxSoft);
  float reflBand = smoothstep(-0.18, 0.45, dot(R, U));
  vec3 envGrad = mix(vec3(0.14, 0.16, 0.20), vec3(0.72, 0.78, 0.88), reflBand);
  vec3 envSoftbox = envGrad * 0.55 + keyCol * sbKey * 0.95 + fillCol * sbFill * 0.72 + rimCol * sbRim * 0.95;

  vec3 glassTint = isClearGlass ? mix(albedoLin, vec3(0.68, 0.85, 0.98), 0.55) : albedoLin;
  float ndotvClamped = clamp(ndotv, 0.0, 1.0);
  float fresnelBase = isGlass ? 0.04 : mix(0.04, 0.72, metallic);
  float fresnel = fresnelBase + (1.0 - fresnelBase) * pow(1.0 - ndotvClamped, 4.0);

  // GGX specular for key, fill, rim (linear space)
  vec3 f0 = mix(vec3(0.04), albedoLin, metallic);
  vec3 hKey = normalize(keyDir + V);
  vec3 hFill = normalize(fillDir + V);
  vec3 hRim = normalize(rimDir + V);
  vec3 ggxKey = keyCol * distributionGGX(max(dot(N, hKey), 0.0), roughness) *
                geometrySmith(ndotv, ndotlKey, roughness) *
                fresnelSchlick(max(dot(hKey, V), 0.0), f0) * ndotlKey * shadowFactor;
  vec3 ggxFill = fillCol * distributionGGX(max(dot(N, hFill), 0.0), min(roughness * 1.15, 0.95)) *
                 geometrySmith(ndotv, ndotlFill, roughness) *
                 fresnelSchlick(max(dot(hFill, V), 0.0), f0) * ndotlFill;
  vec3 ggxRim = rimCol * distributionGGX(max(dot(N, hRim), 0.0), roughness) *
                geometrySmith(ndotv, ndotlRim, roughness) *
                fresnelSchlick(max(dot(hRim, V), 0.0), f0) * ndotlRim;

  vec3 lit;
  float outAlpha;

  if (isClearGlass) {
    float rimPow = pow(1.0 - ndotvClamped, 3.4);
    float cutEdge = chamferFactor();
    vec3 rimColGlass = mix(vec3(0.32, 0.68, 0.98), vec3(0.84, 0.95, 1.00), reflBand);
    vec3 reflRad = envSoftbox * (0.025 + 0.42 * rimPow) * mix(vec3(1.0), rimColGlass, 0.50);
    vec3 specRad = ggxKey * 0.42 + ggxFill * 0.22 + ggxRim * 0.50;
    vec3 pipeRad = vec3(0.45, 0.80, 1.00) * cutEdge * (0.16 + 0.26 * (1.0 - abs(dot(N, U))));

    vec2 scrUv = gl_FragCoord.xy / max(u_viewport_size, vec2(1.0));
    vec4 bgCenter = (u_has_refract_tex != 0) ? texture2D(u_opaque_color_tex, scrUv) : vec4(0.0);

    if (u_has_refract_tex != 0 && bgCenter.a > 0.50) {
      // Screen-space Snell refraction (IOR = 1.586) with subtle RGB dispersion (linear backdrop)
      vec2 refractDir = N.xy * (0.0085 * (1.0 - 0.35 * ndotvClamped));
      vec2 uvR = clamp(scrUv - refractDir * 1.045, vec2(0.002), vec2(0.998));
      vec2 uvG = clamp(scrUv - refractDir * 1.000, vec2(0.002), vec2(0.998));
      vec2 uvB = clamp(scrUv - refractDir * 0.955, vec2(0.002), vec2(0.998));
      vec3 refrColSrgb = vec3(
        texture2D(u_opaque_color_tex, uvR).r,
        texture2D(u_opaque_color_tex, uvG).g,
        texture2D(u_opaque_color_tex, uvB).b
      );
      vec3 refrCol = pow(max(refrColSrgb, vec3(0.0)), vec3(2.2)) * vec3(0.95, 0.985, 1.00);
      vec3 specReflLin = reflRad * 0.72 + specRad * 1.15 + pipeRad * 1.10;
      float reflMix = clamp(0.015 + 0.12 * rimPow + 0.18 * cutEdge + 0.28 * clamp(max(specRad.r, max(specRad.g, specRad.b)), 0.0, 1.0), 0.0, 0.48);
      vec3 combinedLin = mix(refrCol, specReflLin, reflMix) + pipeRad * 0.14;
      vec3 combinedSrgb = pow(clamp(combinedLin, 0.0, 1.0), vec3(1.0 / 2.2));
      lit = mix(bgCenter.rgb, combinedSrgb, gl_FrontFacing ? 0.80 : 0.24);
      outAlpha = 1.0;
    } else {
      // Un-premultiplied dielectric reflection over transparent / white print backdrops
      vec3 sheenRad = glassTint * (0.012 + 0.010 * nDotKeyWrap);
      vec3 rimRad = rimColGlass * (0.010 + 0.36 * rimPow);
      vec3 totalRad = sheenRad + rimRad + reflRad * 0.25 + specRad * 0.95 + pipeRad * 0.85;
      float baseA = min(alpha * 0.14, 0.022);
      float specPeak = max(specRad.r, max(specRad.g, specRad.b));
      float rawAlpha = baseA + 0.30 * rimPow + 0.20 * cutEdge + 0.68 * clamp(specPeak, 0.0, 1.0);
      float faceWeight = gl_FrontFacing ? 1.0 : 0.24;
      outAlpha = clamp(rawAlpha * faceWeight, 0.012, 0.72) * u_opacity_scale;
      vec3 unpremult = totalRad / max(rawAlpha, 0.012);
      lit = clamp(agxToneMap(unpremult * 0.92), 0.0, 1.0);
    }
  } else {
    float diffuseScale = isGlass ? 0.20 : (1.0 - metallic * 0.84);
    float nDotKeyDiff = isFabricRed ? (ndotlKey * shadowFactor) : nDotKeyWrap;
    float nDotFillDiff = isFabricRed ? (ndotlFill * 0.55) : nDotFillWrap;
    vec3 effAmbient = isFabricRed ? (ambient * 0.62) : ambient;
    vec3 diffuse = (isGlass ? glassTint : albedoLin) * diffuseScale *
                   (effAmbient + keyCol * nDotKeyDiff + fillCol * nDotFillDiff + rimCol * ndotlRim * 0.18);
    if (isFabricRed) {
      // Subtle Cordura microfiber edge sheen (linear space)
      diffuse += vec3(0.35, 0.02, 0.03) * pow(1.0 - ndotvClamped, 3.5) * 0.035;
    }
    vec3 envSpec = envSoftbox * fresnel * (isGlass ? 0.85 : mix(0.06, 0.55, metallic));
    vec3 edgeCatch = vec3(0.0);
    if (!isGlass && (isMetalGray || isBlackAnod)) {
      edgeCatch = mix(albedoLin, vec3(0.85, 0.90, 1.0), 0.55) * chamferFactor() * (isBlackAnod ? 0.22 : 0.14) * (0.35 + 0.65 * nDotKeyWrap);
    }
    lit = clamp(agxToneMap((diffuse + ggxKey + ggxFill + ggxRim + envSpec + edgeCatch) * 1.10), 0.0, 1.0);
    if (isGlass) {
      float faceWeight = gl_FrontFacing ? 1.0 : 0.28;
      float specPeak = max(ggxKey.r, max(ggxKey.g, ggxKey.b));
      outAlpha = clamp((alpha * 0.44 + fresnel * 0.34 + specPeak * 0.38) * faceWeight, 0.015, 0.65) * u_opacity_scale;
    } else {
      outAlpha = alpha * u_opacity_scale;
    }
  }

  if (show_edges) {
    vec3 edgeCol = mix(lit, vec3(0.95), 0.35);
    lit = mix(edgeCol, lit, edgeFactor());
  }

  gl_FragColor = vec4(lit, outAlpha);
}
