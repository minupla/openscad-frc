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
varying vec3 vObjPos;
varying vec3 vObjNormal;
varying vec4 vColor;
void main(void) {
  vec4 eyePos = gl_ModelViewMatrix * gl_Vertex;
  vEyePos = eyePos.xyz;
  vEyeNormal = normalize(gl_NormalMatrix * gl_Normal);
  vObjPos = gl_Vertex.xyz;
  vObjNormal = gl_Normal;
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
uniform int u_render_pass;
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
  vec3 keyDir = normalize(vec3(0.55, 0.72, 0.44));
  float ndl = max(dot(N, keyDir), 0.0);
  vec3 lit = vColor.rgb * (0.28 + 0.72 * ndl);
  gl_FragColor = vec4(lit, alpha * u_opacity_scale);
}
)glsl";

const char *kSsaoVert = R"glsl(
#version 120
varying vec2 vUv;
void main(void) {
  vUv = gl_Vertex.xy * 0.5 + 0.5;
  gl_Position = vec4(gl_Vertex.xy, 0.0, 1.0);
}
)glsl";

const char *kSsaoFrag = R"glsl(
#version 120
uniform sampler2D u_depth_tex;
uniform vec2 u_viewport_size;
uniform float u_is_ortho;
uniform float u_near;
uniform float u_far;
varying vec2 vUv;

float linearizeDepth(float d) {
  if (u_is_ortho > 0.5) {
    return d * (u_far - u_near);
  }
  float z = d * 2.0 - 1.0;
  return (2.0 * u_near * u_far) / max(u_far + u_near - z * (u_far - u_near), 1e-4);
}

void main(void) {
  float d0 = texture2D(u_depth_tex, vUv).r;
  if (d0 >= 0.9999) {
    gl_FragColor = vec4(1.0);
    return;
  }
  float z0 = linearizeDepth(d0);
  vec2 texel = 1.0 / max(u_viewport_size, vec2(1.0));
  float radiusPx = clamp(24.0 * (u_viewport_size.y / 1200.0), 8.0, 32.0);
  float bias = max(z0 * 0.004, (u_far - u_near) * 0.00025);
  float angle = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.283185;
  float ca = cos(angle);
  float sa = sin(angle);
  mat2 rot = mat2(ca, -sa, sa, ca);

  float occ = 0.0;
  float samples = 0.0;
  for (int i = 0; i < 12; ++i) {
    float r = sqrt((float(i) + 0.5) / 12.0) * radiusPx;
    float th = float(i) * 2.3999632;
    vec2 ofs = rot * (vec2(cos(th), sin(th)) * r) * texel;
    vec2 suv = clamp(vUv + ofs, vec2(0.001), vec2(0.999));
    float ds = texture2D(u_depth_tex, suv).r;
    if (ds >= 0.9999) continue;
    float zs = linearizeDepth(ds);
    float diff = z0 - zs;
    if (diff > bias) {
      float rangeCheck = smoothstep(0.0, 1.0, (radiusPx * 0.015 * max(z0, 1.0)) / max(abs(diff), 1e-4));
      occ += rangeCheck * clamp(diff / max(bias * 8.0, 1e-4), 0.0, 1.0);
    }
    samples += 1.0;
  }
  float ao = (samples > 0.0) ? (1.0 - (occ / samples) * 0.52) : 1.0;
  ao = clamp(ao, 0.58, 1.0);
  gl_FragColor = vec4(ao, ao, ao, 1.0);
}
)glsl";

void drawStudioBackdropQuad(const std::string& preset)
{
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

void setupCameraMatrices(const Camera& cam, uint32_t w, uint32_t h, Eigen::Vector3d& outWorldUpEye,
                         double& outNear, double& outFar, Eigen::Matrix4d& outMv,
                         Eigen::Matrix4d& outProj)
{
  const double aspect = static_cast<double>(w) / static_cast<double>(std::max(1u, h));
  const double dist = std::max(1.0, cam.zoomValue());
  outFar = std::max(100.0 * dist, 100000.0);

  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  if (cam.projection == Camera::ProjectionType::PERSPECTIVE) {
    outNear = std::max(0.1 * dist, 0.5);
    const double top = outNear * std::tan(cam.fov * 0.5 * 3.14159265358979323846 / 180.0);
    const double right = top * aspect;
    glFrustum(-right, right, -top, top, outNear, outFar);
  } else {
    outNear = -outFar;
    const double height = dist * std::tan(cam.fov * 0.5 * 3.14159265358979323846 / 180.0);
    glOrtho(-height * aspect, height * aspect, -height, height, outNear, outFar);
  }

  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glRotated(-90.0, 1.0, 0.0, 0.0);
  glTranslated(0.0, dist, 0.0);
  glRotated(cam.object_rot.x(), 1.0, 0.0, 0.0);
  glRotated(cam.object_rot.y(), 0.0, 1.0, 0.0);
  glRotated(cam.object_rot.z(), 0.0, 0.0, 1.0);
  glTranslated(cam.object_trans[0], cam.object_trans[1], cam.object_trans[2]);

  GLdouble mv[16] = {};
  GLdouble pr[16] = {};
  glGetDoublev(GL_MODELVIEW_MATRIX, mv);
  glGetDoublev(GL_PROJECTION_MATRIX, pr);
  outMv = Eigen::Map<const Eigen::Matrix4d>(mv);
  outProj = Eigen::Map<const Eigen::Matrix4d>(pr);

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

void applySubtleBloom(std::vector<uint8_t>& pixels, uint32_t w, uint32_t h, bool isTransparent)
{
  if (isTransparent || w < 16 || h < 16) return;
  const size_t n = static_cast<size_t>(w) * h;
  std::vector<float> brR(n, 0.0f), brG(n, 0.0f), brB(n, 0.0f);
  for (size_t i = 0; i < n; ++i) {
    const float r = pixels[i * 4 + 0] / 255.0f;
    const float g = pixels[i * 4 + 1] / 255.0f;
    const float b = pixels[i * 4 + 2] / 255.0f;
    const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
    if (lum > 0.89f) {
      const float k = (lum - 0.89f) / 0.11f;
      brR[i] = r * k;
      brG[i] = g * k;
      brB[i] = b * k;
    }
  }
  blurShadowAlpha(brR, static_cast<int>(w), static_cast<int>(h), 4);
  blurShadowAlpha(brG, static_cast<int>(w), static_cast<int>(h), 4);
  blurShadowAlpha(brB, static_cast<int>(w), static_cast<int>(h), 4);

  constexpr float kStrength = 0.09f;
  for (size_t i = 0; i < n; ++i) {
    const float r = pixels[i * 4 + 0] / 255.0f + brR[i] * kStrength;
    const float g = pixels[i * 4 + 1] / 255.0f + brG[i] * kStrength;
    const float b = pixels[i * 4 + 2] / 255.0f + brB[i] * kStrength;
    pixels[i * 4 + 0] = static_cast<uint8_t>(std::clamp(std::lround(r * 255.0f), 0l, 255l));
    pixels[i * 4 + 1] = static_cast<uint8_t>(std::clamp(std::lround(g * 255.0f), 0l, 255l));
    pixels[i * 4 + 2] = static_cast<uint8_t>(std::clamp(std::lround(b * 255.0f), 0l, 255l));
  }
}

void drawFullscreenQuad()
{
  glBegin(GL_QUADS);
  glVertex2f(-1.0f, -1.0f);
  glVertex2f(1.0f, -1.0f);
  glVertex2f(1.0f, 1.0f);
  glVertex2f(-1.0f, 1.0f);
  glEnd();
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

  // Compile main Studio v2 shader program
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

  // Compile lightweight depth-buffer SSAO shader
  const ShaderUtils::ShaderResource ssaoRes = ShaderUtils::compileShaderProgram(kSsaoVert, kSsaoFrag);
  const auto cleanupSsaoShader = sg::make_scope_guard([&]() {
    if (ssaoRes.shader_program) glDeleteProgram(ssaoRes.shader_program);
    if (ssaoRes.vertex_shader) glDeleteShader(ssaoRes.vertex_shader);
    if (ssaoRes.fragment_shader) glDeleteShader(ssaoRes.fragment_shader);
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
        {"u_render_pass", glGetUniformLocation(progRes.shader_program, "u_render_pass")},
        {"u_has_shadow_map", glGetUniformLocation(progRes.shader_program, "u_has_shadow_map")},
        {"u_shadow_tex", glGetUniformLocation(progRes.shader_program, "u_shadow_tex")},
        {"u_eye_to_shadow", glGetUniformLocation(progRes.shader_program, "u_eye_to_shadow")},
        {"u_has_refract_tex", glGetUniformLocation(progRes.shader_program, "u_has_refract_tex")},
        {"u_opaque_color_tex", glGetUniformLocation(progRes.shader_program, "u_opaque_color_tex")},
        {"u_viewport_size", glGetUniformLocation(progRes.shader_program, "u_viewport_size")},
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

  hiFbo->bind();
  const auto unbindFbo = sg::make_scope_guard([&]() {
    if (hiFbo) hiFbo->unbind();
  });
  {
    LeafVBOCache::ScopedBinding vboCacheScope(ctxView->leafVBOCache());
    renderer->prepare(&studioShader);
  }

  // Compute main camera matrices once to derive eye-space key-light shadow transform
  Eigen::Vector3d worldUpEye(0.0, 1.0, 0.0);
  double camNear = 1.0, camFar = 100000.0;
  Eigen::Matrix4d camMv = Eigen::Matrix4d::Identity();
  Eigen::Matrix4d camProj = Eigen::Matrix4d::Identity();
  setupCameraMatrices(cam, hiW, hiH, worldUpEye, camNear, camFar, camMv, camProj);

  // Pass 0: 2048x2048 Key-Light Orthographic Depth Shadow Map (opaque geometry only)
  GLuint shadowMapTex = 0;
  GLuint shadowMapFbo = 0;
  bool hasShadowMap = false;
  Eigen::Matrix4d eyeToShadow = Eigen::Matrix4d::Identity();
  const auto cleanupShadowMap = sg::make_scope_guard([&]() {
    if (shadowMapFbo) glDeleteFramebuffers(1, &shadowMapFbo);
    if (shadowMapTex) glDeleteTextures(1, &shadowMapTex);
  });

  if (!bbox.isEmpty() && !isTransparent) {
    constexpr int kSmRes = 2048;
    const Eigen::Vector3d keyEyeDir = Eigen::Vector3d(0.55, 0.72, 0.44).normalized();
    const Eigen::Matrix3d mvRot = camMv.block<3, 3>(0, 0);
    Eigen::Vector3d keyWorldDir = mvRot.transpose() * keyEyeDir;
    if (keyWorldDir.norm() < 1e-6) keyWorldDir = Eigen::Vector3d(0.5, -0.5, 0.7).normalized();
    keyWorldDir.normalize();

    Eigen::Vector3d upRef(0.0, 0.0, 1.0);
    if (std::abs(keyWorldDir.dot(upRef)) > 0.92) upRef = Eigen::Vector3d(0.0, 1.0, 0.0);
    const Eigen::Vector3d lRight = upRef.cross(keyWorldDir).normalized();
    const Eigen::Vector3d lUp = keyWorldDir.cross(lRight).normalized();

    const Eigen::Vector3d centerW = bbox.center();
    const double radius = std::max(10.0, 0.55 * bbox.diagonal().norm());
    const Eigen::Vector3d lEye = centerW + keyWorldDir * (radius * 2.2);

    Eigen::Matrix4d lightView = Eigen::Matrix4d::Identity();
    lightView.block<1, 3>(0, 0) = lRight.transpose();
    lightView.block<1, 3>(1, 0) = lUp.transpose();
    lightView.block<1, 3>(2, 0) = keyWorldDir.transpose();
    lightView(0, 3) = -lRight.dot(lEye);
    lightView(1, 3) = -lUp.dot(lEye);
    lightView(2, 3) = -keyWorldDir.dot(lEye);

    const double orthoNear = 0.2 * radius;
    const double orthoFar = 4.6 * radius;
    Eigen::Matrix4d lightProj = Eigen::Matrix4d::Zero();
    lightProj(0, 0) = 1.0 / radius;
    lightProj(1, 1) = 1.0 / radius;
    lightProj(2, 2) = -2.0 / (orthoFar - orthoNear);
    lightProj(2, 3) = -(orthoFar + orthoNear) / (orthoFar - orthoNear);
    lightProj(3, 3) = 1.0;

    glGenTextures(1, &shadowMapTex);
    glBindTexture(GL_TEXTURE_2D, shadowMapTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kSmRes, kSmRes, 0, GL_DEPTH_COMPONENT,
                 GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &shadowMapFbo);
    GLint prevFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowMapFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowMapTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
      glViewport(0, 0, kSmRes, kSmRes);
      glClearDepth(1.0);
      glClear(GL_DEPTH_BUFFER_BIT);
      glEnable(GL_DEPTH_TEST);
      glDepthMask(GL_TRUE);
      glDisable(GL_BLEND);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(2.2f, 4.0f);

      glMatrixMode(GL_PROJECTION);
      glLoadMatrixd(lightProj.data());
      glMatrixMode(GL_MODELVIEW);
      glLoadMatrixd(lightView.data());

      glUseProgram(progRes.shader_program);
      if (const int loc = studioShader.uniforms.at("u_render_pass"); loc >= 0) {
        glUniform1i(loc, 3);
      }
      if (const int loc = studioShader.uniforms.at("u_has_shadow_map"); loc >= 0) {
        glUniform1i(loc, 0);
      }
      if (const int loc = studioShader.uniforms.at("u_has_refract_tex"); loc >= 0) {
        glUniform1i(loc, 0);
      }
      glUseProgram(0);

      renderer->draw(false, &studioShader);

      glDisable(GL_POLYGON_OFFSET_FILL);
      eyeToShadow = lightProj * lightView * camMv.inverse();
      hasShadowMap = true;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
  }

  // Pass 1: Top-down blurred soft floor contact shadow texture (512x512)
  GLuint shadowTex = 0;
  const auto cleanupTex = sg::make_scope_guard([&]() {
    if (shadowTex) glDeleteTextures(1, &shadowTex);
  });
  double zFloor = 0.0;
  double shMinX = 0.0, shMaxX = 0.0, shMinY = 0.0, shMaxY = 0.0;
  bool hasShadowQuad = false;

  if (opts.floor_shadow && !bbox.isEmpty()) {
    constexpr int kShRes = 512;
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
      blurShadowAlpha(shAlpha, kShRes, kShRes, 8);

      const float maxShadowOp = (backdrop == "studio_light") ? 0.44f : (isTransparent ? 0.46f : 0.68f);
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

  setupCameraMatrices(cam, renderW, renderH, worldUpEye, camNear, camFar, camMv, camProj);

  Eigen::Matrix4f eyeToShadowF = eyeToShadow.cast<float>();
  auto bindStudioUniforms = [&](int renderPass, bool bindRefract, GLuint opaqueColorTex) {
    glUseProgram(progRes.shader_program);
    if (const int loc = studioShader.uniforms.at("u_world_up_eye"); loc >= 0) {
      glUniform3f(loc, static_cast<GLfloat>(worldUpEye.x()), static_cast<GLfloat>(worldUpEye.y()),
                  static_cast<GLfloat>(worldUpEye.z()));
    }
    if (const int loc = studioShader.uniforms.at("u_lighting_preset"); loc >= 0) {
      glUniform1i(loc, presetId);
    }
    if (const int loc = studioShader.uniforms.at("u_opacity_scale"); loc >= 0) {
      glUniform1f(loc, 1.0f);
    }
    if (const int loc = studioShader.uniforms.at("u_render_pass"); loc >= 0) {
      glUniform1i(loc, renderPass);
    }
    if (const int loc = studioShader.uniforms.at("u_viewport_size"); loc >= 0) {
      glUniform2f(loc, static_cast<GLfloat>(renderW), static_cast<GLfloat>(renderH));
    }
    if (const int loc = studioShader.uniforms.at("u_has_shadow_map"); loc >= 0) {
      glUniform1i(loc, (hasShadowMap && renderPass == 1) ? 1 : 0);
    }
    if (hasShadowMap && renderPass == 1) {
      glActiveTexture(GL_TEXTURE1);
      glBindTexture(GL_TEXTURE_2D, shadowMapTex);
      if (const int loc = studioShader.uniforms.at("u_shadow_tex"); loc >= 0) {
        glUniform1i(loc, 1);
      }
      if (const int loc = studioShader.uniforms.at("u_eye_to_shadow"); loc >= 0) {
        glUniformMatrix4fv(loc, 1, GL_FALSE, eyeToShadowF.data());
      }
      glActiveTexture(GL_TEXTURE0);
    }
    if (const int loc = studioShader.uniforms.at("u_has_refract_tex"); loc >= 0) {
      glUniform1i(loc, bindRefract ? 1 : 0);
    }
    if (bindRefract && opaqueColorTex) {
      glActiveTexture(GL_TEXTURE2);
      glBindTexture(GL_TEXTURE_2D, opaqueColorTex);
      if (const int loc = studioShader.uniforms.at("u_opaque_color_tex"); loc >= 0) {
        glUniform1i(loc, 2);
      }
      glActiveTexture(GL_TEXTURE0);
    }
    glUseProgram(0);
  };

  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glDisable(GL_CULL_FACE);

  // Optional clipped floor reflection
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
      double rn = 1.0, rf = 100000.0;
      Eigen::Matrix4d rmv, rpr;
      setupCameraMatrices(cam, outW, outH, reflWorldUp, rn, rf, rmv, rpr);

      const double planeEq[4] = {0.0, 0.0, -1.0, bbox.min().z()};
      glEnable(GL_CLIP_PLANE0);
      glClipPlane(GL_CLIP_PLANE0, planeEq);
      glPushMatrix();
      glTranslated(0.0, 0.0, 2.0 * bbox.min().z());
      glScaled(1.0, 1.0, -1.0);
      glFrontFace(GL_CW);

      glDepthMask(GL_TRUE);
      bindStudioUniforms(0, false, 0);
      renderer->draw(false, &studioShader);

      glFrontFace(GL_CCW);
      glPopMatrix();
      glDisable(GL_CLIP_PLANE0);

      std::vector<uint8_t> reflPixels(static_cast<size_t>(outW) * outH * 4, 0);
      glReadPixels(0, 0, static_cast<GLsizei>(outW), static_cast<GLsizei>(outH), GL_RGBA,
                   GL_UNSIGNED_BYTE, reflPixels.data());
      reflFbo.reset();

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
      glColor4f(0.18f, 0.18f, 0.18f, 0.18f);
      glTexCoord2f(0.0f, 0.0f);
      glVertex2f(-1.0f, -1.0f);
      glTexCoord2f(1.0f, 0.0f);
      glVertex2f(1.0f, -1.0f);
      glColor4f(0.04f, 0.04f, 0.04f, 0.04f);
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
      setupCameraMatrices(cam, renderW, renderH, worldUpEye, camNear, camFar, camMv, camProj);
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

  // Pass 2A: Opaque geometry with PCF self-shadows, GGX softboxes, and AgX
  glDepthMask(GL_TRUE);
  bindStudioUniforms(1, false, 0);
  renderer->draw(opts.show_edges, &studioShader);

  // Pass 2B: Depth-Buffer SSAO multiply + opaque color snapshot for glass refraction
  GLuint opaqueColorTex = 0;
  GLuint opaqueDepthTex = 0;
  GLuint ssaoDepthFbo = 0;
  bool hasRefractTex = false;
  const auto cleanupRefract = sg::make_scope_guard([&]() {
    if (ssaoDepthFbo) glDeleteFramebuffers(1, &ssaoDepthFbo);
    if (opaqueDepthTex) glDeleteTextures(1, &opaqueDepthTex);
    if (opaqueColorTex) glDeleteTextures(1, &opaqueColorTex);
  });

  if (ssaoRes.shader_program) {
    glGenTextures(1, &opaqueDepthTex);
    glBindTexture(GL_TEXTURE_2D, opaqueDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(renderW),
                 static_cast<GLsizei>(renderH), 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    GLint hiFboId = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &hiFboId);

    glGenFramebuffers(1, &ssaoDepthFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, ssaoDepthFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, opaqueDepthTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const bool depthFboOk = (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

    if (depthFboOk) {
      glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(hiFboId));
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, ssaoDepthFbo);
      glBlitFramebuffer(0, 0, static_cast<GLint>(renderW), static_cast<GLint>(renderH), 0, 0,
                        static_cast<GLint>(renderW), static_cast<GLint>(renderH), GL_DEPTH_BUFFER_BIT,
                        GL_NEAREST);
      glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(hiFboId));

      if (!isTransparent) {
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_DST_COLOR, GL_ZERO);
        glUseProgram(ssaoRes.shader_program);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, opaqueDepthTex);
        if (const int loc = glGetUniformLocation(ssaoRes.shader_program, "u_depth_tex"); loc >= 0) {
          glUniform1i(loc, 0);
        }
        if (const int loc = glGetUniformLocation(ssaoRes.shader_program, "u_viewport_size"); loc >= 0) {
          glUniform2f(loc, static_cast<GLfloat>(renderW), static_cast<GLfloat>(renderH));
        }
        if (const int loc = glGetUniformLocation(ssaoRes.shader_program, "u_is_ortho"); loc >= 0) {
          glUniform1f(loc, (cam.projection == Camera::ProjectionType::ORTHOGONAL) ? 1.0f : 0.0f);
        }
        if (const int loc = glGetUniformLocation(ssaoRes.shader_program, "u_near"); loc >= 0) {
          glUniform1f(loc, static_cast<GLfloat>(camNear));
        }
        if (const int loc = glGetUniformLocation(ssaoRes.shader_program, "u_far"); loc >= 0) {
          glUniform1f(loc, static_cast<GLfloat>(camFar));
        }
        drawFullscreenQuad();
        glUseProgram(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      }
    } else {
      glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(hiFboId));
    }
  }

  // Snapshot opaque color buffer (with PCF shadows + SSAO baked in) for refractive glass pass
  glGenTextures(1, &opaqueColorTex);
  glBindTexture(GL_TEXTURE_2D, opaqueColorTex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(renderW), static_cast<GLsizei>(renderH),
               0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, static_cast<GLsizei>(renderW),
                      static_cast<GLsizei>(renderH));
  glBindTexture(GL_TEXTURE_2D, 0);
  hasRefractTex = true;

  // Pass 2C: Refractive polycarbonate/glass pass (IOR 1.586 + dispersion + cut-edge light-piping)
  glDepthMask(GL_FALSE);
  bindStudioUniforms(2, hasRefractTex, opaqueColorTex);
  renderer->draw(opts.show_edges, &studioShader);
  glDepthMask(GL_TRUE);

  // Unbind texture units cleanly
  glActiveTexture(GL_TEXTURE2);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE1);
  glBindTexture(GL_TEXTURE_2D, 0);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, 0);

  // Read back hi-res framebuffer and downsample SSAA block -> final PNG
  std::vector<uint8_t> hiPixels(static_cast<size_t>(renderW) * renderH * 4, 0);
  glReadPixels(0, 0, static_cast<GLsizei>(renderW), static_cast<GLsizei>(renderH), GL_RGBA,
               GL_UNSIGNED_BYTE, hiPixels.data());
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  const int scale = std::max(1, static_cast<int>(renderW / outW));
  const double invSamples = 1.0 / static_cast<double>(scale * scale);
  std::vector<uint8_t> finalPixels(static_cast<size_t>(outW) * outH * 4, 0);

  for (uint32_t dy = 0; dy < outH; ++dy) {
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
          sumR += r;
          sumG += g;
          sumB += b;
          if (isTransparent) {
            sumA += a;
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

  // Pass 3: Subtle highlight bloom for specular glints & light-piped CNC edges
  applySubtleBloom(finalPixels, outW, outH, isTransparent);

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
