/*
 *  OpenSCAD (www.openscad.org)
 *  Copyright (C) 2026      The OpenSCAD Developers
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  As a special exception, you have permission to link this program
 *  with the CGAL library and distribute executables, as long as you
 *  follow the requirements of the GNU GPL in regard to all of the
 *  software in the executable aside from CGAL itself.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#include "glview/StudioRenderer.h"

#include <algorithm>
#include <array>
#include <boost/algorithm/string.hpp>
#include <cmath>
#include <memory>
#include <vector>

#include "geometry/linalg.h"
#include "glview/RenderSettings.h"
#include "io/imageutils.h"
#include "utils/printutils.h"
#include "utils/scope_guard.hpp"

#ifndef NULLGL
#include "glview/CsgInfo.h"
#include "glview/LeafVBOCache.h"
#include "glview/OffscreenView.h"
#include "glview/ShaderUtils.h"
#include "glview/fbo.h"
#include "glview/system-gl.h"
#ifdef ENABLE_OPENCSG
#include <opencsg.h>
#include "glview/preview/OpenCSGRenderer.h"
#endif
#include "glview/preview/ThrownTogetherRenderer.h"
#endif

bool StudioRenderOptions::isValidBackdrop(const std::string& b)
{
  const std::string low = boost::algorithm::to_lower_copy(b);
  return low == "studio_dark" || low == "studio_light" || low == "studio_crimson" ||
         low == "rebels_red" || low == "transparent";
}

bool StudioRenderOptions::isValidLighting(const std::string& l)
{
  const std::string low = boost::algorithm::to_lower_copy(l);
  return low == "three_point" || low == "dramatic" || low == "bright";
}

#ifdef NULLGL

bool renderStudioPng(Tree&, Camera, const StudioRenderOptions&, std::ostream&, std::string& outError,
                     OffscreenView *)
{
  outError = "Studio rendering requires OpenGL (unavailable in NULLGL build)";
  return false;
}

#else

namespace {

const char *kFallbackStudioVert = R"glsl(
#version 120
attribute vec3 barycentric;
varying vec3 vBC;
varying vec3 vEyePos;
varying vec3 vEyeNormal;
varying vec4 vColor;
void main(void) {
  vec4 eyePos = gl_ModelViewMatrix * gl_Vertex;
  vEyePos = eyePos.xyz;
  vEyeNormal = normalize(gl_NormalMatrix * gl_Normal);
  vColor = gl_Color;
  vBC = barycentric;
  gl_ClipVertex = eyePos;
  gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;
}
)glsl";

const char *kFallbackStudioFrag = R"glsl(
#version 120
uniform vec3 u_world_up_eye;
uniform int u_lighting_preset;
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
  float lum = dot(albedo, vec3(0.299, 0.587, 0.114));
  float cmax = max(albedo.r, max(albedo.g, albedo.b));
  float cmin = min(albedo.r, min(albedo.g, albedo.b));
  float sat = (cmax - cmin) / max(cmax, 0.001);
  bool isClearGlass = isGlass && (sat < 0.16) && (lum > 0.65);
  float metallic = isGlass ? 0.05 : clamp((lum > 0.42 || sat > 0.45) ? 0.65 : 0.12, 0.0, 0.85);
  float shininess = isGlass ? 180.0 : mix(22.0, 64.0, metallic);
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
  float nDotKey  = clamp((dot(N, keyDir) + 0.15) / 1.15, 0.0, 1.0);
  float nDotFill = clamp((dot(N, fillDir) + 0.20) / 1.20, 0.0, 1.0);
  float nDotRim  = clamp(dot(N, rimDir), 0.0, 1.0);
  vec3 Hkey  = normalize(keyDir + V);
  vec3 Hfill = normalize(fillDir + V);
  vec3 Hrim  = normalize(rimDir + V);
  float specKey  = pow(max(dot(N, Hkey), 0.0), shininess);
  float specFill = pow(max(dot(N, Hfill), 0.0), shininess * 0.6);
  float specRim  = pow(max(dot(N, Hrim), 0.0), shininess * 0.8);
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
)glsl";

void drawStudioBackdropQuad(const std::string& preset)
{
  // Inner glow color (center) & outer vignette color (corners)
  std::array<float, 3> cCenter = {0.14f, 0.16f, 0.20f};
  std::array<float, 3> cEdge = {0.03f, 0.035f, 0.05f};
  if (preset == "studio_light") {
    cCenter = {0.97f, 0.975f, 0.985f};
    cEdge = {0.79f, 0.81f, 0.85f};
  } else if (preset == "studio_crimson" || preset == "rebels_red") {
    cCenter = {0.20f, 0.06f, 0.07f};
    cEdge = {0.04f, 0.015f, 0.02f};
  }

  glUseProgram(0);
  glDisable(GL_LIGHTING);
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);

  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();

  constexpr int kSegs = 40;
  constexpr double kPi = 3.14159265358979323846;
  glBegin(GL_TRIANGLE_FAN);
  glColor4f(cCenter[0], cCenter[1], cCenter[2], 1.0f);
  glVertex2f(0.0f, -0.05f);
  glColor4f(cEdge[0], cEdge[1], cEdge[2], 1.0f);
  for (int i = 0; i <= kSegs; ++i) {
    const double a = (2.0 * kPi * i) / kSegs;
    glVertex2f(static_cast<float>(1.85 * std::cos(a)), static_cast<float>(-0.05 + 1.85 * std::sin(a)));
  }
  glEnd();

  glDepthMask(GL_TRUE);
  glEnable(GL_DEPTH_TEST);
}

void setupCameraMatrices(const Camera& cam, uint32_t w, uint32_t h, Eigen::Vector3d& outWorldUpEye)
{
  const double aspect = static_cast<double>(w) / static_cast<double>(std::max(1u, h));
  const double dist = std::max(1.0, cam.zoomValue());
  const double farClip = std::max(100.0 * dist, 100000.0);

  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  if (cam.projection == Camera::ProjectionType::PERSPECTIVE) {
    const double nearClip = std::max(0.1 * dist, 0.5);
    const double top = nearClip * std::tan(cam.fov * 0.5 * 3.14159265358979323846 / 180.0);
    const double right = top * aspect;
    glFrustum(-right, right, -top, top, nearClip, farClip);
  } else {
    const double height = dist * std::tan(cam.fov * 0.5 * 3.14159265358979323846 / 180.0);
    glOrtho(-height * aspect, height * aspect, -height, height, -farClip, farClip);
  }

  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  // Match GLView::setupCamera lookAt(0, -dist, 0 -> 0,0,0 up 0,0,1) followed by object_rot &
  // object_trans lookAt(0,-dist,0 -> 0,0,0, up=0,0,1): +X -> +X, +Y_world -> -Z_eye, +Z_world -> +Y_eye
  glRotated(-90.0, 1.0, 0.0, 0.0);
  glTranslated(0.0, dist, 0.0);
  glRotated(cam.object_rot.x(), 1.0, 0.0, 0.0);
  glRotated(cam.object_rot.y(), 0.0, 1.0, 0.0);
  glRotated(cam.object_rot.z(), 0.0, 0.0, 1.0);
  glTranslated(cam.object_trans[0], cam.object_trans[1], cam.object_trans[2]);

  GLdouble mv[16] = {};
  glGetDoublev(GL_MODELVIEW_MATRIX, mv);
  // Column 2 (elements 8, 9, 10) is M * (0, 0, 1)^T in column-major OpenGL matrix
  outWorldUpEye = Eigen::Vector3d(mv[8], mv[9], mv[10]);
  if (outWorldUpEye.norm() > 1e-6) {
    outWorldUpEye.normalize();
  } else {
    outWorldUpEye = Eigen::Vector3d(0.0, 1.0, 0.0);
  }
}

void blurShadowAlpha(std::vector<float>& buf, int w, int h, int passes)
{
  std::vector<float> tmp(buf.size(), 0.0f);
  for (int p = 0; p < passes; ++p) {
    // Horizontal 5-tap
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        float acc = 0.0f;
        for (int k = -2; k <= 2; ++k) {
          const int sx = std::clamp(x + k, 0, w - 1);
          acc += buf[y * w + sx];
        }
        tmp[y * w + x] = acc * 0.2f;
      }
    }
    // Vertical 5-tap
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        float acc = 0.0f;
        for (int k = -2; k <= 2; ++k) {
          const int sy = std::clamp(y + k, 0, h - 1);
          acc += tmp[sy * w + x];
        }
        buf[y * w + x] = acc * 0.2f;
      }
    }
  }
}

}  // namespace

bool renderStudioPng(Tree& tree, Camera cam, const StudioRenderOptions& opts, std::ostream& output,
                     std::string& outError, OffscreenView *reuseView)
{
  const std::string backdrop = boost::algorithm::to_lower_copy(opts.backdrop);
  const std::string lighting = boost::algorithm::to_lower_copy(opts.lighting);
  if (!StudioRenderOptions::isValidBackdrop(backdrop)) {
    outError = "Unknown studio backdrop '" + opts.backdrop +
               "' (expected studio_dark, studio_light, studio_crimson, rebels_red, or transparent)";
    return false;
  }
  if (!StudioRenderOptions::isValidLighting(lighting)) {
    outError =
      "Unknown studio lighting '" + opts.lighting + "' (expected three_point, dramatic, or bright)";
    return false;
  }
  const uint32_t outW = std::max(16u, opts.width);
  const uint32_t outH = std::max(16u, opts.height);
  const bool isTransparent = (backdrop == "transparent");
  const int presetId = (lighting == "dramatic") ? 1 : (lighting == "bright" ? 2 : 0);

  std::unique_ptr<OffscreenView> tempView;
  OffscreenView *ctxView = reuseView;
  try {
    if (!ctxView) {
      tempView = std::make_unique<OffscreenView>(64, 64);
      ctxView = tempView.get();
    }
    if (!ctxView || !ctxView->ctx || !ctxView->ctx->makeCurrent()) {
      outError = "Failed to acquire active OpenGL context for studio rendering";
      return false;
    }
  } catch (const std::exception& ex) {
    outError = std::string("Studio OpenGL context error: ") + ex.what();
    return false;
  }

  // Compile studio shader program inside active GL context
  std::string vsSrc = ShaderUtils::loadShaderSource("Studio.vert");
  std::string fsSrc = ShaderUtils::loadShaderSource("Studio.frag");
  if (vsSrc.empty()) vsSrc = kFallbackStudioVert;
  if (fsSrc.empty()) fsSrc = kFallbackStudioFrag;
  const ShaderUtils::ShaderResource progRes = ShaderUtils::compileShaderProgram(vsSrc, fsSrc);
  if (!progRes.shader_program) {
    outError = "Failed to compile Studio GLSL shader program";
    return false;
  }
  const auto cleanupShader = sg::make_scope_guard([&]() {
    if (progRes.shader_program) glDeleteProgram(progRes.shader_program);
    if (progRes.vertex_shader) glDeleteShader(progRes.vertex_shader);
    if (progRes.fragment_shader) glDeleteShader(progRes.fragment_shader);
  });

  const ShaderUtils::ShaderInfo studioShader{
    .resource = progRes,
    .type = ShaderUtils::ShaderType::STUDIO_RENDERING,
    .uniforms =
      {
        {"u_world_up_eye", glGetUniformLocation(progRes.shader_program, "u_world_up_eye")},
        {"u_lighting_preset", glGetUniformLocation(progRes.shader_program, "u_lighting_preset")},
        {"u_opacity_scale", glGetUniformLocation(progRes.shader_program, "u_opacity_scale")},
        {"show_edges", glGetUniformLocation(progRes.shader_program, "show_edges")},
      },
    .attributes =
      {
        {"barycentric", glGetAttribLocation(progRes.shader_program, "barycentric")},
      },
  };

  CsgInfo csgInfo;
  csgInfo.compile_products(tree);
  std::shared_ptr<Renderer> renderer;
#ifdef ENABLE_OPENCSG
  renderer = std::make_shared<OpenCSGRenderer>(csgInfo.root_products, csgInfo.highlights_products,
                                               csgInfo.background_products);
#else
  renderer = std::make_shared<ThrownTogetherRenderer>(csgInfo.root_products, csgInfo.highlights_products,
                                                      csgInfo.background_products);
#endif
  const auto restoreReuseView = sg::make_scope_guard([reuseView]() {
    if (reuseView && reuseView->ctx) {
      reuseView->ctx->makeCurrent();
      if (reuseView->fbo) reuseView->fbo->bind();
      glViewport(0, 0, static_cast<GLsizei>(reuseView->ctx->width()),
                 static_cast<GLsizei>(reuseView->ctx->height()));
    }
  });
  renderer->setColorScheme(*ctxView->colorscheme);
  const BoundingBox bbox = renderer->getBoundingBox();
  if (cam.viewall) {
    cam.viewAll(bbox);
    if (opts.floor_reflection && !bbox.isEmpty() && !isTransparent) {
      cam.setVpd(cam.zoomValue() * 1.12);
      cam.object_trans[2] += 0.04 * bbox.sizes().z();
    }
  }
  cam.pixel_width = outW;
  cam.pixel_height = outH;

#ifdef ENABLE_OPENCSG
  OpenCSG::setContext(ctxView->opencsg_id);
  OpenCSG::setOption(OpenCSG::OffscreenSetting, OpenCSG::FrameBufferObject);
#endif

  GLint maxRb = 2048;
  GLint maxVp[2] = {2048, 2048};
  glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxRb);
  glGetIntegerv(GL_MAX_VIEWPORT_DIMS, maxVp);
  const uint32_t maxDim =
    static_cast<uint32_t>(std::max<GLint>(256, std::min<GLint>(maxRb, std::min(maxVp[0], maxVp[1]))));
  int effSsaa = std::clamp(opts.ssaa, 1, 4);
  while (effSsaa > 1 && (outW * static_cast<uint32_t>(effSsaa) > maxDim ||
                         outH * static_cast<uint32_t>(effSsaa) > maxDim)) {
    --effSsaa;
  }
  const uint32_t hiW = outW * static_cast<uint32_t>(effSsaa);
  const uint32_t hiH = outH * static_cast<uint32_t>(effSsaa);

  std::unique_ptr<FBO> hiFbo = createFBO(static_cast<int>(hiW), static_cast<int>(hiH));
  if (!hiFbo) {
    hiFbo = createFBO(static_cast<int>(outW), static_cast<int>(outH));
    if (!hiFbo) {
      outError = "Failed to allocate OpenGL framebuffer for studio rendering";
      return false;
    }
    effSsaa = 1;
  }

  // Bind hiFbo while preparing VBOs / OpenCSG buffers so OpenCSG matches current FBO context
  hiFbo->bind();
  const auto unbindFbo = sg::make_scope_guard([&]() {
    if (hiFbo) hiFbo->unbind();
  });
  {
    LeafVBOCache::ScopedBinding vboCacheScope(ctxView->leafVBOCache());
    renderer->prepare(&studioShader);
  }

  // Pass 1: Top-down blurred soft floor contact shadow texture (256x256)
  GLuint shadowTex = 0;
  const auto cleanupTex = sg::make_scope_guard([&]() {
    if (shadowTex) glDeleteTextures(1, &shadowTex);
  });
  double zFloor = 0.0;
  double shMinX = 0.0, shMaxX = 0.0, shMinY = 0.0, shMaxY = 0.0;
  bool hasShadowQuad = false;

  if (opts.floor_shadow && !bbox.isEmpty()) {
    constexpr int kShRes = 256;
    zFloor = bbox.min().z();
    const double span = std::max(1.0, std::max(bbox.sizes().x(), bbox.sizes().y()));
    const double pad = 0.45 * span + 30.0;
    const double halfExt = 0.5 * span + pad;
    const double shift = 0.05 * bbox.sizes().z();
    const double cx = bbox.center().x() - shift;
    const double cy = bbox.center().y() - shift;
    shMinX = cx - halfExt;
    shMaxX = cx + halfExt;
    shMinY = cy - halfExt;
    shMaxY = cy + halfExt;

    std::unique_ptr<FBO> shFbo = createFBO(kShRes, kShRes);
    if (shFbo) {
      shFbo->bind();
      glViewport(0, 0, kShRes, kShRes);
      glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
      glEnable(GL_DEPTH_TEST);
      glDisable(GL_LIGHTING);
      glUseProgram(0);
      glMatrixMode(GL_PROJECTION);
      glLoadIdentity();
      glOrtho(shMinX, shMaxX, shMinY, shMaxY, -(bbox.max().z() + 500.0), -(bbox.min().z() - 500.0));
      glMatrixMode(GL_MODELVIEW);
      glLoadIdentity();
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

      renderer->draw(false, nullptr);

      std::vector<uint8_t> rawSh(static_cast<size_t>(kShRes) * kShRes * 4, 0);
      glReadPixels(0, 0, kShRes, kShRes, GL_RGBA, GL_UNSIGNED_BYTE, rawSh.data());
      shFbo->unbind();

      std::vector<float> shAlpha(static_cast<size_t>(kShRes) * kShRes, 0.0f);
      for (size_t i = 0; i < shAlpha.size(); ++i) {
        shAlpha[i] = static_cast<float>(rawSh[i * 4 + 3]) / 255.0f;
      }
      blurShadowAlpha(shAlpha, kShRes, kShRes, 6);

      const float maxShadowOp = (backdrop == "studio_light") ? 0.42f : (isTransparent ? 0.45f : 0.65f);
      for (int y = 0; y < kShRes; ++y) {
        for (int x = 0; x < kShRes; ++x) {
          const float u = (static_cast<float>(x) + 0.5f) / kShRes * 2.0f - 1.0f;
          const float v = (static_cast<float>(y) + 0.5f) / kShRes * 2.0f - 1.0f;
          const float radFade = std::clamp(1.0f - (u * u + v * v), 0.0f, 1.0f);
          const float a = std::clamp(shAlpha[y * kShRes + x] * radFade * maxShadowOp, 0.0f, 1.0f);
          const size_t idx = (static_cast<size_t>(y) * kShRes + x) * 4;
          rawSh[idx + 0] = 0;
          rawSh[idx + 1] = 0;
          rawSh[idx + 2] = 0;
          rawSh[idx + 3] = static_cast<uint8_t>(std::lround(a * 255.0f));
        }
      }

      glGenTextures(1, &shadowTex);
      glBindTexture(GL_TEXTURE_2D, shadowTex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kShRes, kShRes, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                   rawSh.data());
      glBindTexture(GL_TEXTURE_2D, 0);
      hasShadowQuad = true;
    }
  }

  // Pass 2: Main SSAA Studio Scene
  hiFbo->bind();
  const uint32_t renderW = static_cast<uint32_t>(hiFbo->width());
  const uint32_t renderH = static_cast<uint32_t>(hiFbo->height());
  glViewport(0, 0, static_cast<GLsizei>(renderW), static_cast<GLsizei>(renderH));

  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  if (isTransparent) {
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  } else {
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    drawStudioBackdropQuad(backdrop);
  }

  Eigen::Vector3d worldUpEye(0.0, 1.0, 0.0);
  setupCameraMatrices(cam, renderW, renderH, worldUpEye);

  auto setStudioUniforms = [&](float opScale) {
    glUseProgram(progRes.shader_program);
    if (const int loc = studioShader.uniforms.at("u_world_up_eye"); loc >= 0) {
      glUniform3f(loc, static_cast<GLfloat>(worldUpEye.x()), static_cast<GLfloat>(worldUpEye.y()),
                  static_cast<GLfloat>(worldUpEye.z()));
    }
    if (const int loc = studioShader.uniforms.at("u_lighting_preset"); loc >= 0) {
      glUniform1i(loc, presetId);
    }
    if (const int loc = studioShader.uniforms.at("u_opacity_scale"); loc >= 0) {
      glUniform1f(loc, opScale);
    }
    glUseProgram(0);
  };

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glDisable(GL_CULL_FACE);

  // Optional subtle clipped floor reflection rendered opaque into an offscreen FBO and
  // composited once over the backdrop so internal parts never X-ray stack.
  if (opts.floor_reflection && !bbox.isEmpty() && !isTransparent) {
    std::unique_ptr<FBO> reflFbo = createFBO(static_cast<int>(outW), static_cast<int>(outH));
    if (reflFbo) {
      reflFbo->bind();
      glViewport(0, 0, static_cast<GLsizei>(outW), static_cast<GLsizei>(outH));
      glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
      glEnable(GL_BLEND);
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

      Eigen::Vector3d reflWorldUp(0.0, 1.0, 0.0);
      setupCameraMatrices(cam, outW, outH, reflWorldUp);

      const double planeEq[4] = {0.0, 0.0, -1.0, bbox.min().z()};
      glEnable(GL_CLIP_PLANE0);
      glClipPlane(GL_CLIP_PLANE0, planeEq);
      glPushMatrix();
      glTranslated(0.0, 0.0, 2.0 * bbox.min().z());
      glScaled(1.0, 1.0, -1.0);
      glFrontFace(GL_CW);

      GLdouble reflMv[16] = {};
      glGetDoublev(GL_MODELVIEW_MATRIX, reflMv);
      Eigen::Vector3d rUp(reflMv[8], reflMv[9], reflMv[10]);
      if (rUp.norm() > 1e-6) rUp.normalize();
      else rUp = -reflWorldUp;

      glDepthMask(GL_TRUE);
      glUseProgram(progRes.shader_program);
      if (const int loc = studioShader.uniforms.at("u_world_up_eye"); loc >= 0) {
        glUniform3f(loc, static_cast<GLfloat>(rUp.x()), static_cast<GLfloat>(rUp.y()),
                    static_cast<GLfloat>(rUp.z()));
      }
      if (const int loc = studioShader.uniforms.at("u_lighting_preset"); loc >= 0) {
        glUniform1i(loc, presetId);
      }
      if (const int loc = studioShader.uniforms.at("u_opacity_scale"); loc >= 0) {
        glUniform1f(loc, 1.0f);
      }
      glUseProgram(0);
      renderer->draw(false, &studioShader);

      glFrontFace(GL_CCW);
      glPopMatrix();
      glDisable(GL_CLIP_PLANE0);

      std::vector<uint8_t> reflPixels(static_cast<size_t>(outW) * outH * 4, 0);
      glReadPixels(0, 0, static_cast<GLsizei>(outW), static_cast<GLsizei>(outH), GL_RGBA,
                   GL_UNSIGNED_BYTE, reflPixels.data());
      // Destroy reflFbo BEFORE re-binding hiFbo, so ~FBO::unbind() doesn't unbind hiFbo later.
      reflFbo.reset();

      // Re-bind hiFbo and composite the reflection quad over the backdrop
      hiFbo->bind();
      glViewport(0, 0, static_cast<GLsizei>(renderW), static_cast<GLsizei>(renderH));

      GLuint reflTex = 0;
      const auto cleanupReflTex = sg::make_scope_guard([&]() {
        if (reflTex) glDeleteTextures(1, &reflTex);
      });
      glGenTextures(1, &reflTex);
      glBindTexture(GL_TEXTURE_2D, reflTex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(outW), static_cast<GLsizei>(outH), 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, reflPixels.data());

      glUseProgram(0);
      glDisable(GL_LIGHTING);
      glDisable(GL_DEPTH_TEST);
      glDepthMask(GL_FALSE);
      glEnable(GL_TEXTURE_2D);
      glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);

      glMatrixMode(GL_PROJECTION);
      glPushMatrix();
      glLoadIdentity();
      glMatrixMode(GL_MODELVIEW);
      glPushMatrix();
      glLoadIdentity();

      glBegin(GL_QUADS);
      // reflTex stores premultiplied RGB from clear(0,0,0,0), so scale RGBA uniformly for smooth fade
      glColor4f(0.16f, 0.16f, 0.16f, 0.16f);
      glTexCoord2f(0.0f, 0.0f);
      glVertex2f(-1.0f, -1.0f);
      glTexCoord2f(1.0f, 0.0f);
      glVertex2f(1.0f, -1.0f);
      glColor4f(0.05f, 0.05f, 0.05f, 0.05f);
      glTexCoord2f(1.0f, 1.0f);
      glVertex2f(1.0f, 1.0f);
      glTexCoord2f(0.0f, 1.0f);
      glVertex2f(-1.0f, 1.0f);
      glEnd();

      glMatrixMode(GL_PROJECTION);
      glPopMatrix();
      glMatrixMode(GL_MODELVIEW);
      glPopMatrix();

      glBindTexture(GL_TEXTURE_2D, 0);
      glDisable(GL_TEXTURE_2D);
      glDepthMask(GL_TRUE);
      glEnable(GL_DEPTH_TEST);
      glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      setupCameraMatrices(cam, renderW, renderH, worldUpEye);
    }
  }

  // Soft floor contact drop shadow quad
  if (hasShadowQuad) {
    const double zQ = zFloor - 0.08;
    glDepthMask(GL_FALSE);
    glUseProgram(0);
    glDisable(GL_LIGHTING);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f);
    glVertex3d(shMinX, shMinY, zQ);
    glTexCoord2f(1.0f, 0.0f);
    glVertex3d(shMaxX, shMinY, zQ);
    glTexCoord2f(1.0f, 1.0f);
    glVertex3d(shMaxX, shMaxY, zQ);
    glTexCoord2f(0.0f, 1.0f);
    glVertex3d(shMinX, shMaxY, zQ);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_TRUE);
  }

  // Main robot render with studio lighting
  setStudioUniforms(1.0f);
  renderer->draw(opts.show_edges, &studioShader);

  // Read back hi-res framebuffer and downsample SSAA block -> final PNG
  std::vector<uint8_t> hiPixels(static_cast<size_t>(renderW) * renderH * 4, 0);
  glReadPixels(0, 0, static_cast<GLsizei>(renderW), static_cast<GLsizei>(renderH), GL_RGBA,
               GL_UNSIGNED_BYTE, hiPixels.data());
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  const int scale = std::max(1, static_cast<int>(renderW / outW));
  const double invSamples = 1.0 / static_cast<double>(scale * scale);
  std::vector<uint8_t> finalPixels(static_cast<size_t>(outW) * outH * 4, 0);

  for (uint32_t dy = 0; dy < outH; ++dy) {
    // Flip Y from OpenGL bottom-up to PNG top-down
    const uint32_t srcYBase = (outH - 1 - dy) * static_cast<uint32_t>(scale);
    for (uint32_t dx = 0; dx < outW; ++dx) {
      const uint32_t srcXBase = dx * static_cast<uint32_t>(scale);
      double sumR = 0.0, sumG = 0.0, sumB = 0.0, sumA = 0.0;
      for (int sy = 0; sy < scale; ++sy) {
        const size_t rowIdx = (srcYBase + static_cast<uint32_t>(scale - 1 - sy)) * renderW;
        for (int sx = 0; sx < scale; ++sx) {
          const size_t pIdx = (rowIdx + srcXBase + static_cast<uint32_t>(sx)) * 4;
          const double r = hiPixels[pIdx + 0];
          const double g = hiPixels[pIdx + 1];
          const double b = hiPixels[pIdx + 2];
          const double a = hiPixels[pIdx + 3] / 255.0;
          if (isTransparent) {
            // Framebuffer is already premultiplied over (0,0,0,0); do not multiply by alpha again.
            sumR += r;
            sumG += g;
            sumB += b;
            sumA += a;
          } else {
            sumR += r;
            sumG += g;
            sumB += b;
          }
        }
      }

      const size_t outIdx = (static_cast<size_t>(dy) * outW + dx) * 4;
      if (isTransparent) {
        const double avgA = sumA * invSamples;
        if (avgA > 1e-4) {
          const double denom = sumA;
          finalPixels[outIdx + 0] =
            static_cast<uint8_t>(std::clamp(std::lround(sumR / denom), 0l, 255l));
          finalPixels[outIdx + 1] =
            static_cast<uint8_t>(std::clamp(std::lround(sumG / denom), 0l, 255l));
          finalPixels[outIdx + 2] =
            static_cast<uint8_t>(std::clamp(std::lround(sumB / denom), 0l, 255l));
          finalPixels[outIdx + 3] =
            static_cast<uint8_t>(std::clamp(std::lround(avgA * 255.0), 0l, 255l));
        } else {
          finalPixels[outIdx + 0] = 0;
          finalPixels[outIdx + 1] = 0;
          finalPixels[outIdx + 2] = 0;
          finalPixels[outIdx + 3] = 0;
        }
      } else {
        finalPixels[outIdx + 0] =
          static_cast<uint8_t>(std::clamp(std::lround(sumR * invSamples), 0l, 255l));
        finalPixels[outIdx + 1] =
          static_cast<uint8_t>(std::clamp(std::lround(sumG * invSamples), 0l, 255l));
        finalPixels[outIdx + 2] =
          static_cast<uint8_t>(std::clamp(std::lround(sumB * invSamples), 0l, 255l));
        finalPixels[outIdx + 3] = 255;
      }
    }
  }

  const bool wrotePng =
    isTransparent
      ? write_png_rgba(output, finalPixels.data(), static_cast<int>(outW), static_cast<int>(outH))
      : write_png(output, finalPixels.data(), static_cast<int>(outW), static_cast<int>(outH));
  if (!wrotePng) {
    outError = "Failed writing studio PNG image stream";
    return false;
  }
  return true;
}

#endif  // NULLGL
