#version 120

uniform vec3 u_world_up_eye;
uniform int u_lighting_preset;  // 0 = three_point, 1 = dramatic, 2 = bright
uniform float u_opacity_scale;
uniform bool show_edges;

varying vec3 vBC;
varying vec3 vEyePos;
varying vec3 vEyeNormal;
varying vec4 vColor;

float edgeFactor() {
  const float th = 1.414;
  const float fade = 1.414;
  vec3 d = fwidth(vBC);
  vec3 a3 = smoothstep((th - fade) * d, th * d, vBC);
  return min(min(a3.x, a3.y), a3.z);
}

vec3 acesToneMap(vec3 x) {
  return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main(void) {
  vec3 N = normalize(vEyeNormal);
  if (!gl_FrontFacing) N = -N;
  vec3 V = normalize(-vEyePos);
  vec3 U = normalize(u_world_up_eye);

  float alpha = vColor.a;
  bool isGlass = (alpha < 0.96);
  vec3 albedo = vColor.rgb;

  // Classify material from CAD color/opacity
  float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
  float cmax = max(albedo.r, max(albedo.g, albedo.b));
  float cmin = min(albedo.r, min(albedo.g, albedo.b));
  float sat = (cmax - cmin) / max(cmax, 0.001);
  bool isClearGlass = isGlass && (sat < 0.16) && (lum > 0.65);
  float metallic = isGlass ? 0.05 : clamp((lum > 0.42 || sat > 0.45) ? 0.65 : 0.12, 0.0, 0.85);
  float shininess = isGlass ? 180.0 : mix(22.0, 64.0, metallic);

  // Lighting preset gains
  float keyGain  = (u_lighting_preset == 1) ? 1.30 : (u_lighting_preset == 2 ? 1.15 : 1.05);
  float fillGain = (u_lighting_preset == 1) ? 0.24 : (u_lighting_preset == 2 ? 0.65 : 0.45);
  float rimGain  = (u_lighting_preset == 1) ? 0.85 : (u_lighting_preset == 2 ? 0.55 : 0.65);
  float ambGain  = (u_lighting_preset == 1) ? 0.22 : (u_lighting_preset == 2 ? 0.52 : 0.36);

  vec3 keyDir  = normalize(vec3(0.55, 0.72, 0.44));
  vec3 fillDir = normalize(vec3(-0.76, 0.32, 0.56));
  vec3 rimDir  = normalize(vec3(-0.28, 0.70, -0.65));

  vec3 keyCol  = vec3(1.00, 0.96, 0.91) * keyGain;
  vec3 fillCol = vec3(0.78, 0.86, 1.00) * fillGain;
  vec3 rimCol  = vec3(0.95, 0.97, 1.00) * rimGain;

  // Soft wrap diffuse + Blinn-Phong specular
  float nDotKey  = clamp((dot(N, keyDir) + 0.15) / 1.15, 0.0, 1.0);
  float nDotFill = clamp((dot(N, fillDir) + 0.20) / 1.20, 0.0, 1.0);
  float nDotRim  = clamp(dot(N, rimDir), 0.0, 1.0);

  vec3 Hkey  = normalize(keyDir + V);
  vec3 Hfill = normalize(fillDir + V);
  vec3 Hrim  = normalize(rimDir + V);

  float specKey  = pow(max(dot(N, Hkey), 0.0), shininess);
  float specFill = pow(max(dot(N, Hfill), 0.0), shininess * 0.6);
  float specRim  = pow(max(dot(N, Hrim), 0.0), shininess * 0.8);

  // World-up hemisphere studio ambient + horizon metallic band
  float hemi = 0.5 + 0.5 * dot(N, U);
  vec3 skyCol = vec3(0.86, 0.90, 0.96);
  vec3 groundCol = vec3(0.30, 0.31, 0.34);
  vec3 ambient = mix(groundCol, skyCol, hemi) * ambGain;

  vec3 R = reflect(-V, N);
  float reflBand = smoothstep(-0.15, 0.45, dot(R, U));
  vec3 envSpec = mix(vec3(0.18, 0.20, 0.23), vec3(0.75, 0.80, 0.88), reflBand);

  float ndotv = max(dot(N, V), 0.0);
  float fresnelBase = isGlass ? 0.05 : mix(0.04, 0.45, metallic);
  float fresnel = fresnelBase + (1.0 - fresnelBase) * pow(1.0 - ndotv, 4.0);
  float edgeRim = pow(1.0 - ndotv, 3.0);
  vec3 glassTint = isClearGlass ? mix(albedo, vec3(0.84, 0.93, 0.99), 0.55) : albedo;

  vec3 lit;
  float outAlpha;
  if (isClearGlass) {
    float rimPow = pow(1.0 - ndotv, 3.2);
    vec3 sheenRad = glassTint * (0.012 + 0.010 * nDotKey);
    vec3 rimColGlass = mix(vec3(0.48, 0.74, 0.96), vec3(0.86, 0.95, 1.00), reflBand);
    vec3 rimRad = rimColGlass * (0.010 + 0.34 * rimPow);
    vec3 specRad = keyCol * specKey * 1.25 + fillCol * specFill * 0.45 + rimCol * specRim * 1.00;
    vec3 totalRad = sheenRad + rimRad + specRad;

    float baseA = min(alpha * 0.14, 0.022);
    float specPeak = max(specRad.r, max(specRad.g, specRad.b));
    float rawAlpha = baseA + 0.30 * rimPow + 0.75 * clamp(specPeak, 0.0, 1.0);
    float faceWeight = gl_FrontFacing ? 1.0 : 0.25;
    outAlpha = clamp(rawAlpha * faceWeight, 0.012, 0.65) * u_opacity_scale;

    vec3 unpremult = totalRad / max(rawAlpha, 0.012);
    lit = clamp(acesToneMap(unpremult * 1.05), 0.0, 1.0);
  } else {
    float diffuseGain = isGlass ? 0.22 : 1.0;
    vec3 diffuse = (isGlass ? glassTint : albedo) * diffuseGain *
                   (ambient + keyCol * nDotKey + fillCol * nDotFill + rimCol * nDotRim * 0.25);
    vec3 specTint = mix(vec3(1.0), albedo, metallic * 0.65);
    vec3 spec = specTint * (keyCol * specKey * (isGlass ? 1.15 : 0.70) +
                            fillCol * specFill * (isGlass ? 0.45 : 0.28) +
                            rimCol * specRim * (isGlass ? 0.95 : 0.65));
    spec += envSpec * fresnel * (isGlass ? 0.90 : mix(0.08, 0.35, metallic));

    lit = acesToneMap((diffuse + spec) * 1.04);
    float faceWeight = gl_FrontFacing ? 1.0 : 0.28;
    float glassAlpha = clamp((alpha * 0.45 + fresnel * 0.34 + specKey * 0.45 + specRim * 0.20) * faceWeight,
                             0.015, 0.62);
    outAlpha = (isGlass ? glassAlpha : alpha) * u_opacity_scale;
  }

  if (show_edges) {
    vec3 edgeCol = mix(lit, vec3(0.95), 0.35);
    lit = mix(edgeCol, lit, edgeFactor());
  }

  gl_FragColor = vec4(lit, outAlpha);
}
